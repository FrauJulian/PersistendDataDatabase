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
    gint64 pending_id;
    guint tick_id;
    guint idle_id;
};

G_DEFINE_TYPE(TreeWindow, tree_window, GTK_TYPE_APPLICATION_WINDOW)

static void show_tree(TreeWindow* self, gint64 root_id);

static const Person*
find_person(const TreeWindow* self, const gint64 id) {
    const guint count = g_list_model_get_n_items(self->persons);
    for (guint i = 0; i < count; i++) {
        g_autoptr(PersonItem) item = g_list_model_get_item(self->persons, i);
        const auto person = person_item_get_person(item);
        if (person->id == id) {
            return person;
        }
    }
    return nullptr;
}

static char*
full_name(const Person* person) {
    g_autofree char* first = person->first_names ? g_strjoinv(" ", person->first_names) : g_strdup("");
    return g_strdup_printf("%s %s", first, person->last_name ? person->last_name : "");
}

static char*
initials(const Person* person) {
    g_autoptr(GString) text = g_string_new(nullptr);
    const char* const parts[] = {
        person->first_names ? person->first_names[0] : nullptr,
        person->last_name,
    };
    for (int i = 0; i < 2; i++) {
        if (!parts[i] || !*parts[i]) {
            continue;
        }
        g_string_append_unichar(text, g_unichar_toupper(g_utf8_get_char(parts[i])));
    }
    return g_string_free(g_steal_pointer(&text), FALSE);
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
on_show_pending(const gpointer user_data) {
    const auto self = TREE_WINDOW(user_data);
    self->idle_id = 0;
    show_tree(self, self->pending_id);
    return G_SOURCE_REMOVE;
}

static void
on_node_clicked(GtkButton* button, TreeWindow* self) {
    self->pending_id = *(gint64*)g_object_get_data(G_OBJECT(button), "person-id");
    if (!self->idle_id) {
        self->idle_id = g_idle_add(on_show_pending, self);
    }
}

static GtkWidget*
new_node_button(const Person* person, const gboolean is_root) {
    g_autofree char* name = full_name(person);
    g_autofree char* initial_text = initials(person);
    g_autofree char* description = person->id_card_number && *person->id_card_number
                                       ? g_strdup_printf("%s, %s", name, person->id_card_number)
                                       : g_strdup(name);
    g_autofree char* label_text = is_root ? g_strdup_printf("%s (ausgewählt)", description) : g_strdup(description);

    const auto circle = gtk_label_new(initial_text);
    gtk_widget_add_css_class(circle, "tree-node");
    if (is_root) {
        gtk_widget_add_css_class(circle, "tree-root");
    }
    gtk_widget_set_halign(circle, GTK_ALIGN_CENTER);

    const auto label = gtk_label_new(name);
    gtk_widget_add_css_class(label, "tree-name");
    gtk_label_set_wrap(GTK_LABEL(label), TRUE);
    gtk_label_set_justify(GTK_LABEL(label), GTK_JUSTIFY_CENTER);
    gtk_label_set_max_width_chars(GTK_LABEL(label), 16);

    const auto box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_box_append(GTK_BOX(box), circle);
    gtk_box_append(GTK_BOX(box), label);

    const auto button = gtk_button_new();
    gtk_widget_add_css_class(button, "flat");
    gtk_widget_add_css_class(button, "tree-button");
    gtk_widget_set_size_request(button, FAMILY_TREE_CELL_WIDTH, -1);
    gtk_button_set_child(GTK_BUTTON(button), box);
    gtk_widget_set_tooltip_text(button, description);
    gtk_accessible_update_property(GTK_ACCESSIBLE(button), GTK_ACCESSIBLE_PROPERTY_LABEL, label_text, -1);
    return button;
}

static gboolean
scroll_to_root(GtkWidget* scroller, GdkFrameClock* clock, const gpointer user_data) {
    const auto self = TREE_WINDOW(user_data);
    if (!self->tree) {
        self->tick_id = 0;
        return G_SOURCE_REMOVE;
    }
    const auto hadjustment = gtk_scrolled_window_get_hadjustment(self->scroller);
    const auto vadjustment = gtk_scrolled_window_get_vadjustment(self->scroller);
    const double expected_width = MAX(gtk_adjustment_get_page_size(hadjustment), (int)self->tree->width);
    const double expected_height = MAX(gtk_adjustment_get_page_size(vadjustment), (int)self->tree->height);
    if (gtk_adjustment_get_upper(hadjustment) != expected_width
        || gtk_adjustment_get_upper(vadjustment) != expected_height) {
        return G_SOURCE_CONTINUE;
    }
    for (guint i = 0; i < self->tree->nodes->len; i++) {
        const auto node = &g_array_index(self->tree->nodes, TreeNode, i);
        if (node->person_id != self->root_id) {
            continue;
        }
        const double centre_x = node->x + FAMILY_TREE_CELL_WIDTH / 2.0;
        const double centre_y = node->y + FAMILY_TREE_NODE_SIZE / 2.0;
        gtk_adjustment_set_value(hadjustment, centre_x - gtk_adjustment_get_page_size(hadjustment) / 2);
        gtk_adjustment_set_value(vadjustment, centre_y - gtk_adjustment_get_page_size(vadjustment) / 2);
        break;
    }
    self->tick_id = 0;
    return G_SOURCE_REMOVE;
}

static gint
compare_nodes(gconstpointer a, gconstpointer b) {
    const TreeNode* const left = a;
    const TreeNode* const right = b;
    if (left->y != right->y) {
        return left->y < right->y ? -1 : 1;
    }
    return left->x < right->x ? -1 : left->x > right->x;
}

static void
show_tree(TreeWindow* self, const gint64 root_id) {
    const auto root = find_person(self, root_id);
    if (!root) {
        return;
    }

    if (self->tick_id) {
        gtk_widget_remove_tick_callback(GTK_WIDGET(self->scroller), self->tick_id);
        self->tick_id = 0;
    }
    GtkWidget* child;
    while ((child = gtk_widget_get_first_child(GTK_WIDGET(self->nodes)))) {
        gtk_fixed_remove(self->nodes, child);
    }
    g_clear_pointer(&self->tree, family_tree_free);
    self->root_id = root_id;
    self->tree = family_tree_build(self->persons, root_id);
    if (!self->tree) {
        return;
    }

    gtk_widget_set_size_request(GTK_WIDGET(self->lines), (int)self->tree->width, (int)self->tree->height);
    gtk_widget_set_size_request(GTK_WIDGET(self->nodes), (int)self->tree->width, (int)self->tree->height);

    g_array_sort(self->tree->nodes, compare_nodes);
    GtkWidget* root_button = nullptr;
    for (guint i = 0; i < self->tree->nodes->len; i++) {
        const auto node = &g_array_index(self->tree->nodes, TreeNode, i);
        const auto person = find_person(self, node->person_id);
        if (!person) {
            continue;
        }
        const auto button = new_node_button(person, node->person_id == root_id);
        g_object_set_data_full(G_OBJECT(button), "person-id", g_memdup2(&node->person_id, sizeof(gint64)), g_free);
        g_signal_connect(button, "clicked", G_CALLBACK(on_node_clicked), self);
        gtk_fixed_put(self->nodes, button, node->x, node->y);
        if (node->person_id == root_id) {
            root_button = button;
        }
    }
    if (root_button) {
        gtk_widget_grab_focus(root_button);
    }
    gtk_widget_queue_draw(GTK_WIDGET(self->lines));

    g_autofree char* name = full_name(root);
    g_autofree char* title = g_strdup_printf("Stammbaum \xe2\x80\x93 %s", name);
    gtk_window_set_title(GTK_WINDOW(self), title);

    self->tick_id = gtk_widget_add_tick_callback(GTK_WIDGET(self->scroller), scroll_to_root, self, nullptr);
}

static void
tree_window_dispose(GObject* object) {
    const auto self = TREE_WINDOW(object);
    if (self->idle_id) {
        g_source_remove(self->idle_id);
    }
    self->idle_id = 0;
    if (self->tick_id) {
        gtk_widget_remove_tick_callback(GTK_WIDGET(self->scroller), self->tick_id);
    }
    self->tick_id = 0;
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
