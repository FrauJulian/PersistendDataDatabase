#include "tree_window.h"
#include "../../models/person_item.h"
#include "../../models/tree_line.h"
#include "../../models/tree_node.h"
#include "../../services/family_tree.h"

struct _TreeWindow {
    GtkApplicationWindow parent;
    GtkScrolledWindow* scroller;
    GtkDrawingArea* lines;
    GtkFixed* nodes;
    GListModel* persons;
    FamilyTree* tree;
    gint64 root_id;
    gint64 pending_root_id;
    guint scroll_tick_id;
    guint rebuild_idle_id;
};

G_DEFINE_TYPE(TreeWindow, tree_window, GTK_TYPE_APPLICATION_WINDOW)

static void show_tree(TreeWindow* self, gint64 root_id);

static char*
initials(const Person* person) {
    const char* const names[] = {
        person->first_names ? person->first_names[0] : nullptr,
        person->last_name,
    };
    const auto text = g_string_new(nullptr);
    for (gsize i = 0; i < G_N_ELEMENTS(names); i++) {
        if (names[i] && *names[i]) {
            g_string_append_unichar(text, g_unichar_toupper(g_utf8_get_char(names[i])));
        }
    }
    return g_string_free(text, FALSE);
}

static char*
node_description(const Person* person) {
    g_autofree char* name = person_full_name(person);
    if (person->id_card_number && *person->id_card_number) {
        return g_strdup_printf("%s, %s", name, person->id_card_number);
    }
    return g_steal_pointer(&name);
}

static void
draw_lines(GtkDrawingArea* area, cairo_t* cr, const int width, const int height, const gpointer user_data) {
    const auto self = TREE_WINDOW(user_data);
    if (!self->tree) {
        return;
    }

    GdkRGBA color;
    gtk_widget_get_color(GTK_WIDGET(area), &color);
    gdk_cairo_set_source_rgba(cr, &color);
    cairo_set_line_width(cr, 2);
    for (guint i = 0; i < self->tree->lines->len; i++) {
        const auto line = &g_array_index(self->tree->lines, TreeLine, i);
        cairo_move_to(cr, line->x1, line->y1);
        cairo_line_to(cr, line->x2, line->y2);
    }
    cairo_stroke(cr);
}

static gboolean
on_rebuild_idle(const gpointer user_data) {
    const auto self = TREE_WINDOW(user_data);
    self->rebuild_idle_id = 0;
    show_tree(self, self->pending_root_id);
    return G_SOURCE_REMOVE;
}

static void
on_node_clicked(const GtkButton* button, TreeWindow* self) {
    self->pending_root_id = *(gint64*)g_object_get_data(G_OBJECT(button), "person-id");
    if (!self->rebuild_idle_id) {
        self->rebuild_idle_id = g_idle_add(on_rebuild_idle, self);
    }
}

static GtkWidget*
new_initials_circle(const Person* person, const gboolean is_root) {
    g_autofree char* text = initials(person);
    const auto circle = gtk_label_new(text);
    gtk_widget_add_css_class(circle, "tree-node");
    if (is_root) {
        gtk_widget_add_css_class(circle, "tree-root");
    }
    gtk_widget_set_halign(circle, GTK_ALIGN_CENTER);
    return circle;
}

static GtkWidget*
new_name_label(const Person* person) {
    g_autofree char* name = person_full_name(person);
    const auto label = gtk_label_new(name);
    gtk_widget_add_css_class(label, "tree-name");
    gtk_label_set_wrap(GTK_LABEL(label), TRUE);
    gtk_label_set_justify(GTK_LABEL(label), GTK_JUSTIFY_CENTER);
    gtk_label_set_max_width_chars(GTK_LABEL(label), 16);
    return label;
}

static GtkWidget*
new_node_button(TreeWindow* self, const Person* person, const gboolean is_root) {
    const auto content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_box_append(GTK_BOX(content), new_initials_circle(person, is_root));
    gtk_box_append(GTK_BOX(content), new_name_label(person));

    g_autofree char* description = node_description(person);
    g_autofree char* accessible_label = is_root ? g_strdup_printf("%s (ausgewählt)", description)
                                                : g_strdup(description);

    const auto button = gtk_button_new();
    gtk_widget_add_css_class(button, "flat");
    gtk_widget_add_css_class(button, "tree-button");
    gtk_widget_set_size_request(button, FAMILY_TREE_CELL_WIDTH, -1);
    gtk_button_set_child(GTK_BUTTON(button), content);
    gtk_widget_set_tooltip_text(button, description);
    gtk_accessible_update_property(GTK_ACCESSIBLE(button), GTK_ACCESSIBLE_PROPERTY_LABEL, accessible_label, -1);
    g_object_set_data_full(G_OBJECT(button), "person-id", g_memdup2(&person->id, sizeof(gint64)), g_free);
    g_signal_connect(button, "clicked", G_CALLBACK(on_node_clicked), self);
    return button;
}

static const TreeNode*
find_root_node(const TreeWindow* self) {
    for (guint i = 0; i < self->tree->nodes->len; i++) {
        const auto node = &g_array_index(self->tree->nodes, TreeNode, i);
        if (node->person_id == self->root_id) {
            return node;
        }
    }
    return nullptr;
}

static gboolean
scroll_area_has_tree_size(const TreeWindow* self) {
    const auto horizontal = gtk_scrolled_window_get_hadjustment(self->scroller);
    const auto vertical = gtk_scrolled_window_get_vadjustment(self->scroller);
    const double expected_width = MAX(gtk_adjustment_get_page_size(horizontal), (int)self->tree->width);
    const double expected_height = MAX(gtk_adjustment_get_page_size(vertical), (int)self->tree->height);
    return gtk_adjustment_get_upper(horizontal) == expected_width
           && gtk_adjustment_get_upper(vertical) == expected_height;
}

static void
center_view_on(const TreeWindow* self, const TreeNode* node) {
    const auto horizontal = gtk_scrolled_window_get_hadjustment(self->scroller);
    const auto vertical = gtk_scrolled_window_get_vadjustment(self->scroller);
    const auto center_x = node->x + (FAMILY_TREE_CELL_WIDTH / 2.0);
    const auto center_y = node->y + (FAMILY_TREE_NODE_SIZE / 2.0);
    gtk_adjustment_set_value(horizontal, center_x - (gtk_adjustment_get_page_size(horizontal) / 2));
    gtk_adjustment_set_value(vertical, center_y - (gtk_adjustment_get_page_size(vertical) / 2));
}

static gboolean
on_scroll_tick(GtkWidget* scroller, GdkFrameClock* clock, const gpointer user_data) {
    const auto self = TREE_WINDOW(user_data);
    if (self->tree && !scroll_area_has_tree_size(self)) {
        return G_SOURCE_CONTINUE;
    }
    const auto root_node = self->tree ? find_root_node(self) : nullptr;
    if (root_node) {
        center_view_on(self, root_node);
    }
    self->scroll_tick_id = 0;
    return G_SOURCE_REMOVE;
}

static void
cancel_scroll_to_root(TreeWindow* self) {
    if (self->scroll_tick_id) {
        gtk_widget_remove_tick_callback(GTK_WIDGET(self->scroller), self->scroll_tick_id);
        self->scroll_tick_id = 0;
    }
}

static void
schedule_scroll_to_root(TreeWindow* self) {
    self->scroll_tick_id = gtk_widget_add_tick_callback(GTK_WIDGET(self->scroller), on_scroll_tick, self, nullptr);
}

static gint
compare_reading_order(const gconstpointer left_node, const gconstpointer right_node) {
    const TreeNode* const left = left_node;
    const TreeNode* const right = right_node;
    if (left->y != right->y) {
        return left->y < right->y ? -1 : 1;
    }
    if (left->x != right->x) {
        return left->x < right->x ? -1 : 1;
    }
    return 0;
}

static void
remove_node_buttons(const TreeWindow* self) {
    GtkWidget* child;
    while ((child = gtk_widget_get_first_child(GTK_WIDGET(self->nodes)))) {
        gtk_fixed_remove(self->nodes, child);
    }
}

static GtkWidget*
add_node_buttons(TreeWindow* self) {
    GtkWidget* root_button = nullptr;
    g_array_sort(self->tree->nodes, compare_reading_order);
    for (guint i = 0; i < self->tree->nodes->len; i++) {
        const auto node = &g_array_index(self->tree->nodes, TreeNode, i);
        const auto person = person_item_find(self->persons, node->person_id);
        if (!person) {
            continue;
        }
        const auto is_root = node->person_id == self->root_id;
        const auto button = new_node_button(self, person, is_root);
        gtk_fixed_put(self->nodes, button, node->x, node->y);
        if (is_root) {
            root_button = button;
        }
    }
    return root_button;
}

static void
set_canvas_size(const TreeWindow* self) {
    const auto width = (int)self->tree->width;
    const auto height = (int)self->tree->height;
    gtk_widget_set_size_request(GTK_WIDGET(self->lines), width, height);
    gtk_widget_set_size_request(GTK_WIDGET(self->nodes), width, height);
}

static void
set_title_for(const TreeWindow* self, const Person* root) {
    g_autofree char* name = person_full_name(root);
    g_autofree char* title = g_strdup_printf("Stammbaum \xe2\x80\x93 %s", name);
    gtk_window_set_title(GTK_WINDOW(self), title);
}

static void
show_tree(TreeWindow* self, const gint64 root_id) {
    const auto root = person_item_find(self->persons, root_id);
    if (!root) {
        return;
    }

    cancel_scroll_to_root(self);
    remove_node_buttons(self);
    g_clear_pointer(&self->tree, family_tree_free);
    self->root_id = root_id;
    self->tree = family_tree_build(self->persons, root_id);
    if (!self->tree) {
        return;
    }

    set_canvas_size(self);
    const auto root_button = add_node_buttons(self);
    if (root_button) {
        gtk_widget_grab_focus(root_button);
    }
    gtk_widget_queue_draw(GTK_WIDGET(self->lines));
    set_title_for(self, root);
    schedule_scroll_to_root(self);
}

static void
tree_window_dispose(GObject* object) {
    const auto self = TREE_WINDOW(object);
    g_clear_handle_id(&self->rebuild_idle_id, g_source_remove);
    cancel_scroll_to_root(self);
    g_clear_object(&self->persons);
    g_clear_pointer(&self->tree, family_tree_free);
    G_OBJECT_CLASS(tree_window_parent_class)->dispose(object);
}

static void
tree_window_init(TreeWindow* self) {
    gtk_widget_init_template(GTK_WIDGET(self));
    gtk_drawing_area_set_draw_func(self->lines, draw_lines, self, nullptr);
}

static void
tree_window_class_init(TreeWindowClass* klass) {
    const auto widget_class = GTK_WIDGET_CLASS(klass);
    G_OBJECT_CLASS(klass)->dispose = tree_window_dispose;

    gtk_widget_class_add_binding_action(widget_class, GDK_KEY_Escape, 0, "window.close", nullptr);
    gtk_widget_class_set_template_from_resource(widget_class, "/at/julian/persistentdatadatabase/tree/tree_window.ui");
    gtk_widget_class_bind_template_child(widget_class, TreeWindow, scroller);
    gtk_widget_class_bind_template_child(widget_class, TreeWindow, lines);
    gtk_widget_class_bind_template_child(widget_class, TreeWindow, nodes);
}

TreeWindow*
tree_window_new(GtkApplication* app, GListModel* persons, const gint64 root_id) {
    TreeWindow* const self = g_object_new(TREE_TYPE_WINDOW, "application", app, nullptr);
    self->persons = g_object_ref(persons);
    show_tree(self, root_id);
    return self;
}
