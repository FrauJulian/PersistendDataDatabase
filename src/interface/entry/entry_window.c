#include "entry_window.h"
#include "../../models/address.h"
#include "../../models/person_item.h"
#include "../../services/data.h"
#include "../person/person_window.h"
#include "../tree/tree_window.h"

struct _EntryWindow {
    GtkApplicationWindow parent;
    GListStore* person_store;
    GtkFilterListModel* person_filter_model;
    GtkSearchEntry* search_entry;
    sqlite3* db;
};

G_DEFINE_TYPE(EntryWindow, entry_window, GTK_TYPE_APPLICATION_WINDOW)

static char*
format_address(const Address* address) {
    const auto line = g_string_new(nullptr);
    g_string_append_printf(line, "%s %s", address->street, address->house_number);
    if (address->address_supplement && *address->address_supplement) {
        g_string_append_printf(line, "/%s", address->address_supplement);
    }
    g_string_append_printf(line, ", %s %s", address->postal_code, address->city);
    return g_string_free(line, FALSE);
}

static char*
addresses_markup(const Person* person) {
    const auto markup = g_string_new(nullptr);
    for (guint i = 0; i < person->addresses->len; i++) {
        g_autofree char* line = format_address(g_ptr_array_index(person->addresses, i));
        g_autofree char* escaped = g_markup_escape_text(line, -1);
        if (i > 0) {
            g_string_append_c(markup, '\n');
        }
        if (i == person->main_address_index) {
            g_string_append_printf(markup, "<b>%s</b>", escaped);
        } else {
            g_string_append(markup, escaped);
        }
    }
    return g_string_free(markup, FALSE);
}

static char*
searchable_text(const Person* person) {
    g_autofree char* full_name = person_full_name(person);
    g_autoptr(GString) text = g_string_new(nullptr);
    g_string_append_printf(text, "%s %" G_GINT64_FORMAT " %s", person->id_card_number ? person->id_card_number : "",
                           person->social_security_number, full_name);
    for (guint i = 0; i < person->addresses->len; i++) {
        g_autofree char* address = format_address(g_ptr_array_index(person->addresses, i));
        g_string_append_printf(text, " %s", address);
    }
    return g_utf8_casefold(text->str, -1);
}

static void
load_persons(const EntryWindow* self) {
    g_autoptr(GListModel) persons = data_get_persons(self->db);
    if (!persons) {
        return;
    }

    const auto old_count = g_list_model_get_n_items(G_LIST_MODEL(self->person_store));
    g_autoptr(GPtrArray) items = g_ptr_array_new_with_free_func(g_object_unref);
    for (guint i = 0; i < g_list_model_get_n_items(persons); i++) {
        g_ptr_array_add(items, g_list_model_get_item(persons, i));
    }
    g_list_store_splice(self->person_store, 0, old_count, items->pdata, items->len);
}

static EntryWindow*
window_of(GtkWidget* widget) {
    return ENTRY_WINDOW(gtk_widget_get_root(widget));
}

static PersonItem*
item_of(GtkListItem* list_item) {
    return PERSON_ITEM(gtk_list_item_get_item(list_item));
}

static const Person*
person_of(GtkListItem* list_item) {
    return person_item_get_person(item_of(list_item));
}

static void
on_person_saved(const PersonWindow* window, const EntryWindow* self) {
    load_persons(self);
}

static void
open_person_window(EntryWindow* self, PersonItem* item) {
    const auto app = gtk_window_get_application(GTK_WINDOW(self));
    const auto window = GTK_WINDOW(person_window_new(app, self->db, G_LIST_MODEL(self->person_store), item));
    g_signal_connect(window, "saved", G_CALLBACK(on_person_saved), self);
    gtk_window_set_transient_for(window, GTK_WINDOW(self));
    gtk_window_set_modal(window, TRUE);
    gtk_window_present(window);
}

static void
open_tree_window(const EntryWindow* self, const Person* person) {
    const auto app = gtk_window_get_application(GTK_WINDOW(self));
    const auto window = GTK_WINDOW(tree_window_new(app, G_LIST_MODEL(self->person_store), person->id));
    gtk_window_set_transient_for(window, GTK_WINDOW(self));
    gtk_window_present(window);
}

static void
on_new_clicked(const GtkButton* button, EntryWindow* self) {
    open_person_window(self, nullptr);
}

static void
on_edit_clicked(const GtkButton* button, GtkListItem* list_item) {
    open_person_window(window_of(GTK_WIDGET(button)), item_of(list_item));
}

static void
show_delete_failed(GtkWindow* parent) {
    g_autoptr(GtkAlertDialog) dialog = gtk_alert_dialog_new("Löschen fehlgeschlagen");
    gtk_alert_dialog_set_detail(dialog, "Die Datenbank hat das Löschen abgelehnt, es wurde nichts geändert.");
    gtk_alert_dialog_show(dialog, parent);
}

static void
on_delete_confirmed(GObject* source, GAsyncResult* result, const gpointer user_data) {
    g_autoptr(EntryWindow) self = user_data;
    constexpr int DELETE_BUTTON = 1;
    if (gtk_alert_dialog_choose_finish(GTK_ALERT_DIALOG(source), result, nullptr) != DELETE_BUTTON) {
        return;
    }
    const auto person_id = *(gint64*)g_object_get_data(source, "person-id");
    if (!data_delete_person(self->db, person_id)) {
        show_delete_failed(GTK_WINDOW(self));
        return;
    }
    load_persons(self);
}

static void
on_delete_clicked(const GtkButton* button, GtkListItem* list_item) {
    const auto self = window_of(GTK_WIDGET(button));
    const auto person = person_of(list_item);
    g_autofree char* name = person_full_name(person);
    g_autoptr(GtkAlertDialog) dialog = gtk_alert_dialog_new("%s löschen?", name);
    gtk_alert_dialog_set_detail(dialog, "Die Person wird dauerhaft gelöscht, mit ihren Eltern-, Kind- und "
                                        "Partnerschafts-Verknüpfungen. Ihre Adressen bleiben erhalten. "
                                        "Das kann nicht rückgängig gemacht werden.");
    const char* const buttons[] = {"Abbrechen", "Löschen", nullptr};
    gtk_alert_dialog_set_buttons(dialog, buttons);
    gtk_alert_dialog_set_cancel_button(dialog, 0);
    gtk_alert_dialog_set_default_button(dialog, 0);
    g_object_set_data_full(G_OBJECT(dialog), "person-id", g_memdup2(&person->id, sizeof(gint64)), g_free);
    gtk_alert_dialog_choose(dialog, GTK_WINDOW(self), nullptr, on_delete_confirmed, g_object_ref(self));
}

static void
on_tree_clicked(const GtkButton* button, GtkListItem* list_item) {
    open_tree_window(window_of(GTK_WIDGET(button)), person_of(list_item));
}

static void
on_setup_cell(const GtkSignalListItemFactory* factory, GtkListItem* list_item, const EntryWindow* self) {
    const auto label = gtk_label_new(nullptr);
    gtk_label_set_xalign(GTK_LABEL(label), 0);
    gtk_list_item_set_child(list_item, label);
}

static GtkWidget*
new_icon_button(GtkListItem* list_item, const char* icon_name, const GCallback on_clicked) {
    const auto button = gtk_button_new_from_icon_name(icon_name);
    gtk_widget_set_halign(button, GTK_ALIGN_CENTER);
    gtk_widget_add_css_class(button, "flat");
    g_signal_connect(button, "clicked", on_clicked, list_item);
    return button;
}

static void
setup_icon_button_cell(GtkListItem* list_item, const char* icon_name, const GCallback on_clicked) {
    gtk_list_item_set_child(list_item, new_icon_button(list_item, icon_name, on_clicked));
}

static void
on_setup_actions_cell(const GtkSignalListItemFactory* factory, GtkListItem* list_item, const EntryWindow* self) {
    const auto box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_widget_set_halign(box, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(box), new_icon_button(list_item, "document-edit-symbolic", G_CALLBACK(on_edit_clicked)));
    const auto delete_button = new_icon_button(list_item, "user-trash-symbolic", G_CALLBACK(on_delete_clicked));
    gtk_widget_add_css_class(delete_button, "destructive-action");
    gtk_box_append(GTK_BOX(box), delete_button);
    gtk_list_item_set_child(list_item, box);
}

static void
on_setup_tree_cell(const GtkSignalListItemFactory* factory, GtkListItem* list_item, const EntryWindow* self) {
    setup_icon_button_cell(list_item, "view-grid-symbolic", G_CALLBACK(on_tree_clicked));
}

static void
set_cell_text(GtkListItem* list_item, const char* text) {
    gtk_label_set_text(GTK_LABEL(gtk_list_item_get_child(list_item)), text ? text : "");
}

static void
set_widget_label(GtkWidget* button, const char* label) {
    gtk_widget_set_tooltip_text(button, label);
    gtk_accessible_update_property(GTK_ACCESSIBLE(button), GTK_ACCESSIBLE_PROPERTY_LABEL, label, -1);
}

static void
on_bind_id_card_number(const GtkSignalListItemFactory* factory, GtkListItem* list_item, const EntryWindow* self) {
    set_cell_text(list_item, person_of(list_item)->id_card_number);
}

static void
on_bind_social_security_number(const GtkSignalListItemFactory* factory, GtkListItem* list_item,
                               const EntryWindow* self) {
    g_autofree char* text = g_strdup_printf("%" G_GINT64_FORMAT, person_of(list_item)->social_security_number);
    set_cell_text(list_item, text);
}

static void
on_bind_first_names(const GtkSignalListItemFactory* factory, GtkListItem* list_item, const EntryWindow* self) {
    g_autofree char* text = person_first_names(person_of(list_item));
    set_cell_text(list_item, text);
}

static void
on_bind_last_name(const GtkSignalListItemFactory* factory, GtkListItem* list_item, const EntryWindow* self) {
    set_cell_text(list_item, person_of(list_item)->last_name);
}

static void
on_bind_addresses(const GtkSignalListItemFactory* factory, GtkListItem* list_item, const EntryWindow* self) {
    g_autofree char* markup = addresses_markup(person_of(list_item));
    gtk_label_set_markup(GTK_LABEL(gtk_list_item_get_child(list_item)), markup);
}

static void
on_bind_actions(const GtkSignalListItemFactory* factory, GtkListItem* list_item, const EntryWindow* self) {
    g_autofree char* name = person_full_name(person_of(list_item));
    g_autofree char* edit_label = g_strdup_printf("%s bearbeiten", name);
    g_autofree char* delete_label = g_strdup_printf("%s löschen", name);
    const auto box = gtk_list_item_get_child(list_item);
    set_widget_label(gtk_widget_get_first_child(box), edit_label);
    set_widget_label(gtk_widget_get_last_child(box), delete_label);
}

static void
on_bind_tree(const GtkSignalListItemFactory* factory, GtkListItem* list_item, const EntryWindow* self) {
    g_autofree char* name = person_full_name(person_of(list_item));
    g_autofree char* label = g_strdup_printf("Stammbaum von %s", name);
    set_widget_label(gtk_list_item_get_child(list_item), label);
}

static gboolean
matches_search(const gpointer item, const gpointer user_data) {
    const EntryWindow* const self = user_data;
    g_autofree char* query = g_utf8_casefold(gtk_editable_get_text(GTK_EDITABLE(self->search_entry)), -1);
    g_auto(GStrv) words = g_strsplit_set(query, " \t", -1);
    g_autofree char* text = searchable_text(person_item_get_person(item));
    for (guint i = 0; words[i]; i++) {
        if (*words[i] && !strstr(text, words[i])) {
            return FALSE;
        }
    }
    return TRUE;
}

static void
on_search_changed(const GtkSearchEntry* entry, const EntryWindow* self) {
    gtk_filter_changed(gtk_filter_list_model_get_filter(self->person_filter_model), GTK_FILTER_CHANGE_DIFFERENT);
}

static void
entry_window_init(EntryWindow* self) {
    gtk_widget_init_template(GTK_WIDGET(self));
    g_autoptr(GtkCustomFilter) filter = gtk_custom_filter_new(matches_search, self, nullptr);
    gtk_filter_list_model_set_filter(self->person_filter_model, GTK_FILTER(filter));
}

static void
entry_window_class_init(EntryWindowClass* klass) {
    const auto widget_class = GTK_WIDGET_CLASS(klass);

    g_type_ensure(PERSON_TYPE_ITEM);

    gtk_widget_class_set_template_from_resource(widget_class, "/at/julian/persistentdatadatabase/entry/"
                                                              "entry_window.ui");
    gtk_widget_class_bind_template_child(widget_class, EntryWindow, person_store);
    gtk_widget_class_bind_template_child(widget_class, EntryWindow, person_filter_model);
    gtk_widget_class_bind_template_child(widget_class, EntryWindow, search_entry);

    gtk_widget_class_bind_template_callback(widget_class, on_search_changed);
    gtk_widget_class_bind_template_callback(widget_class, on_new_clicked);
    gtk_widget_class_bind_template_callback(widget_class, on_setup_cell);
    gtk_widget_class_bind_template_callback(widget_class, on_setup_actions_cell);
    gtk_widget_class_bind_template_callback(widget_class, on_setup_tree_cell);
    gtk_widget_class_bind_template_callback(widget_class, on_bind_id_card_number);
    gtk_widget_class_bind_template_callback(widget_class, on_bind_social_security_number);
    gtk_widget_class_bind_template_callback(widget_class, on_bind_first_names);
    gtk_widget_class_bind_template_callback(widget_class, on_bind_last_name);
    gtk_widget_class_bind_template_callback(widget_class, on_bind_addresses);
    gtk_widget_class_bind_template_callback(widget_class, on_bind_actions);
    gtk_widget_class_bind_template_callback(widget_class, on_bind_tree);
}

EntryWindow*
entry_window_new(GtkApplication* app, sqlite3* db) {
    EntryWindow* const self = g_object_new(ENTRY_TYPE_WINDOW, "application", app, nullptr);
    self->db = db;
    load_persons(self);
    return self;
}
