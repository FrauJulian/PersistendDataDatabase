#include "entry_window.h"
#include "../../database/database.h"
#include "../../models/person_item.h"
#include "../../models/address.h"
#include "../../services/data.h"
#include "../person/person_window.h"

struct _EntryWindow {
    GtkApplicationWindow parent;
    GListStore *person_store;
    sqlite3 *db;
};

G_DEFINE_TYPE(EntryWindow, entry_window, GTK_TYPE_APPLICATION_WINDOW)

static void on_new_clicked(GtkButton *button, EntryWindow *self) {
    GtkApplication *app = gtk_window_get_application(GTK_WINDOW(self));
    GtkWindow *win = GTK_WINDOW(person_window_new(app, self->db));
    gtk_window_set_title(win, "Database");
    gtk_window_set_default_size(win, 640, 480);
    gtk_window_set_transient_for(win, GTK_WINDOW(self));
    gtk_window_set_modal(win, TRUE);
    gtk_window_present(win);
}

static void on_setup_cell(GtkSignalListItemFactory *factory, GtkListItem *list_item, EntryWindow *self) {
    GtkWidget *label = gtk_label_new(nullptr);
    gtk_label_set_xalign(GTK_LABEL(label), 0);
    gtk_list_item_set_child(list_item, label);
}

static const Person *cell_person(GtkListItem *list_item) {
    return person_item_get_person(PERSON_ITEM(gtk_list_item_get_item(list_item)));
}

static void set_cell_text(GtkListItem *list_item, const char *text) {
    gtk_label_set_text(GTK_LABEL(gtk_list_item_get_child(list_item)), text ? text : "");
}

static void on_bind_id_card_number(GtkSignalListItemFactory *factory, GtkListItem *list_item, EntryWindow *self) {
    set_cell_text(list_item, cell_person(list_item)->id_card_number);
}

static void on_bind_social_security_number(GtkSignalListItemFactory *factory, GtkListItem *list_item,
                                           EntryWindow *self) {
    g_autofree const char *text = g_strdup_printf("%" G_GINT64_FORMAT, cell_person(list_item)->social_security_number);
    set_cell_text(list_item, text);
}

static void on_bind_first_names(GtkSignalListItemFactory *factory, GtkListItem *list_item, EntryWindow *self) {
    const Person *person = cell_person(list_item);
    g_autofree char *text = person->first_names ? g_strjoinv(" ", person->first_names) : nullptr;
    set_cell_text(list_item, text);
}

static void on_bind_last_name(GtkSignalListItemFactory *factory, GtkListItem *list_item, EntryWindow *self) {
    set_cell_text(list_item, cell_person(list_item)->last_name);
}

static void on_bind_addresses(GtkSignalListItemFactory *factory, GtkListItem *list_item, EntryWindow *self) {
    const GPtrArray *addresses = cell_person(list_item)->addresses;
    g_autoptr(GString) text = g_string_new(nullptr);
    for (guint i = 0; i < addresses->len; i++) {
        const Address *address = g_ptr_array_index(addresses, i);
        if (i > 0) g_string_append_c(text, '\n');
        g_string_append_printf(text, "%s %s", address->street, address->house_number);
        if (address->address_supplement && *address->address_supplement)
            g_string_append_printf(text, "/%s", address->address_supplement);
        g_string_append_printf(text, ", %s %s", address->postal_code, address->city);
    }
    set_cell_text(list_item, text->str);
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
}

EntryWindow *entry_window_new(GtkApplication *app, sqlite3 *db) {
    EntryWindow *self = g_object_new(ENTRY_TYPE_WINDOW, "application", app, nullptr);
    self->db = db;
    load_persons(self);
    return self;
}
