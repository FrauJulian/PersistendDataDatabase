#include "entry_window.h"
#include "../../database/database.h"
#include "../../models/person_item.h"
#include "../../models/address.h"
#include "../../services/data.h"
#include "../person/person_window.h"
#include "../tree/tree_window.h"

struct _EntryWindow {
    GtkApplicationWindow parent;
    GListStore *person_store;
    sqlite3 *db;
};

G_DEFINE_TYPE(EntryWindow, entry_window, GTK_TYPE_APPLICATION_WINDOW)

static void load_persons(const EntryWindow *self);

static void on_person_saved(const PersonWindow *window, const EntryWindow *self) {
    load_persons(self);
}

static void open_person_window(EntryWindow *self, PersonItem *item) {
    const auto app = gtk_window_get_application(GTK_WINDOW(self));
    const auto win = GTK_WINDOW(person_window_new(app, self->db, G_LIST_MODEL(self->person_store), item));
    g_signal_connect(win, "saved", G_CALLBACK(on_person_saved), self);
    gtk_window_set_transient_for(win, GTK_WINDOW(self));
    gtk_window_set_modal(win, TRUE);
    gtk_window_present(win);
}

static void on_new_clicked(const GtkButton *button, EntryWindow *self) {
    open_person_window(self, nullptr);
}

static void on_edit_clicked(GtkButton *button, GtkListItem *list_item) {
    const auto self = ENTRY_WINDOW(gtk_widget_get_root(GTK_WIDGET(button)));
    open_person_window(self, PERSON_ITEM(gtk_list_item_get_item(list_item)));
}

static void on_tree_clicked(GtkButton *button, GtkListItem *list_item) {
    const auto self = ENTRY_WINDOW(gtk_widget_get_root(GTK_WIDGET(button)));
    const auto person = person_item_get_person(PERSON_ITEM(gtk_list_item_get_item(list_item)));
    const auto app = gtk_window_get_application(GTK_WINDOW(self));
    const auto win = GTK_WINDOW(tree_window_new(app, G_LIST_MODEL(self->person_store), person->id));
    gtk_window_set_transient_for(win, GTK_WINDOW(self));
    gtk_window_present(win);
}

static void on_setup_tree_cell(const GtkSignalListItemFactory *factory, GtkListItem *list_item, const EntryWindow *self) {
    const auto button = gtk_button_new_from_icon_name("view-grid-symbolic");
    gtk_widget_set_halign(button, GTK_ALIGN_CENTER);
    gtk_widget_add_css_class(button, "flat");
    g_signal_connect(button, "clicked", G_CALLBACK(on_tree_clicked), list_item);
    gtk_list_item_set_child(list_item, button);
}

static void on_setup_edit_cell(const GtkSignalListItemFactory *factory, GtkListItem *list_item, const EntryWindow *self) {
    const auto button = gtk_button_new_from_icon_name("document-edit-symbolic");
    gtk_widget_set_halign(button, GTK_ALIGN_CENTER);
    gtk_widget_add_css_class(button, "flat");
    g_signal_connect(button, "clicked", G_CALLBACK(on_edit_clicked), list_item);
    gtk_list_item_set_child(list_item, button);
}

static void on_setup_cell(const GtkSignalListItemFactory *factory, GtkListItem *list_item, const EntryWindow *self) {
    const auto label = gtk_label_new(nullptr);
    gtk_label_set_xalign(GTK_LABEL(label), 0);
    gtk_list_item_set_child(list_item, label);
}

static const Person *cell_person(GtkListItem *list_item) {
    return person_item_get_person(PERSON_ITEM(gtk_list_item_get_item(list_item)));
}

static void set_cell_text(GtkListItem *list_item, const char *text) {
    gtk_label_set_text(GTK_LABEL(gtk_list_item_get_child(list_item)), text ? text : "");
}

static void on_bind_id_card_number(const GtkSignalListItemFactory *factory, GtkListItem *list_item, const EntryWindow *self) {
    set_cell_text(list_item, cell_person(list_item)->id_card_number);
}

static void on_bind_social_security_number(const GtkSignalListItemFactory *factory, GtkListItem *list_item,
                                           const EntryWindow *self) {
    g_autofree const char *text = g_strdup_printf("%" G_GINT64_FORMAT, cell_person(list_item)->social_security_number);
    set_cell_text(list_item, text);
}

static void on_bind_first_names(const GtkSignalListItemFactory *factory, GtkListItem *list_item, const EntryWindow *self) {
    const auto person = cell_person(list_item);
    g_autofree char *text = person->first_names ? g_strjoinv(" ", person->first_names) : nullptr;
    set_cell_text(list_item, text);
}

static void on_bind_last_name(const GtkSignalListItemFactory *factory, GtkListItem *list_item, const EntryWindow *self) {
    set_cell_text(list_item, cell_person(list_item)->last_name);
}

static void on_bind_addresses(const GtkSignalListItemFactory *factory, GtkListItem *list_item, const EntryWindow *self) {
    const auto person = cell_person(list_item);
    g_autoptr(GString) markup = g_string_new(nullptr);
    for (guint i = 0; i < person->addresses->len; i++) {
        const Address *const address = g_ptr_array_index(person->addresses, i);
        g_autoptr(GString) line = g_string_new(nullptr);
        g_string_append_printf(line, "%s %s", address->street, address->house_number);
        if (address->address_supplement && *address->address_supplement)
            g_string_append_printf(line, "/%s", address->address_supplement);
        g_string_append_printf(line, ", %s %s", address->postal_code, address->city);

        g_autofree char *escaped = g_markup_escape_text(line->str, -1);
        if (i > 0) g_string_append_c(markup, '\n');
        if (i == person->main_address_index) g_string_append_printf(markup, "<b>%s</b>", escaped);
        else g_string_append(markup, escaped);
    }
    gtk_label_set_markup(GTK_LABEL(gtk_list_item_get_child(list_item)), markup->str);
}

static void on_bind_edit(const GtkSignalListItemFactory *factory, GtkListItem *list_item, const EntryWindow *self) {
    const auto person = cell_person(list_item);
    g_autofree char *first_names = person->first_names ? g_strjoinv(" ", person->first_names) : g_strdup("");
    g_autofree char *label = g_strdup_printf("%s %s bearbeiten", first_names, person->last_name);
    const auto button = gtk_list_item_get_child(list_item);
    gtk_widget_set_tooltip_text(button, label);
    gtk_accessible_update_property(GTK_ACCESSIBLE(button), GTK_ACCESSIBLE_PROPERTY_LABEL, label, -1);
}

static void on_bind_tree(const GtkSignalListItemFactory *factory, GtkListItem *list_item, const EntryWindow *self) {
    const auto person = cell_person(list_item);
    g_autofree char *first_names = person->first_names ? g_strjoinv(" ", person->first_names) : g_strdup("");
    g_autofree char *label = g_strdup_printf("Stammbaum von %s %s", first_names, person->last_name);
    const auto button = gtk_list_item_get_child(list_item);
    gtk_widget_set_tooltip_text(button, label);
    gtk_accessible_update_property(GTK_ACCESSIBLE(button), GTK_ACCESSIBLE_PROPERTY_LABEL, label, -1);
}

static void load_persons(const EntryWindow *self) {
    g_autoptr(GListModel) persons = data_get_persons(self->db);
    if (!persons) return;

    g_autoptr(GPtrArray) items = g_ptr_array_new_with_free_func(g_object_unref);
    for (guint i = 0; i < g_list_model_get_n_items(persons); i++)
        g_ptr_array_add(items, g_list_model_get_item(persons, i));
    g_list_store_splice(self->person_store, 0, g_list_model_get_n_items(G_LIST_MODEL(self->person_store)),
                        items->pdata, items->len);
}


static void entry_window_init(EntryWindow *self) {
    gtk_widget_init_template(GTK_WIDGET(self));
}

static void entry_window_class_init(EntryWindowClass *klass) {
    const auto widget_class = GTK_WIDGET_CLASS(klass);

    g_type_ensure(PERSON_TYPE_ITEM);

    gtk_widget_class_set_template_from_resource(
        widget_class, "/at/julian/persistentdatadatabase/entry/entry_window.ui");
    gtk_widget_class_bind_template_child(widget_class, EntryWindow, person_store);
    gtk_widget_class_bind_template_callback(widget_class, on_new_clicked);
    gtk_widget_class_bind_template_callback(widget_class, on_setup_cell);
    gtk_widget_class_bind_template_callback(widget_class, on_bind_id_card_number);
    gtk_widget_class_bind_template_callback(widget_class, on_bind_social_security_number);
    gtk_widget_class_bind_template_callback(widget_class, on_bind_first_names);
    gtk_widget_class_bind_template_callback(widget_class, on_bind_last_name);
    gtk_widget_class_bind_template_callback(widget_class, on_bind_addresses);
    gtk_widget_class_bind_template_callback(widget_class, on_setup_edit_cell);
    gtk_widget_class_bind_template_callback(widget_class, on_bind_edit);
    gtk_widget_class_bind_template_callback(widget_class, on_setup_tree_cell);
    gtk_widget_class_bind_template_callback(widget_class, on_bind_tree);
}

EntryWindow *entry_window_new(GtkApplication *app, sqlite3 *db) {
    EntryWindow *const self = g_object_new(ENTRY_TYPE_WINDOW, "application", app, nullptr);
    self->db = db;
    load_persons(self);
    return self;
}
