#include "person_window.h"
#include "../../models/address_row.h"
#include "../../models/partnership.h"
#include "../../models/partnership_row.h"
#include "../../services/data.h"

struct _PersonWindow {
    GtkApplicationWindow parent;
    GtkLabel* heading;
    GtkLabel* children_label;
    GtkLabel* error_label;
    GtkEntry* first_names_entry;
    GtkEntry* last_name_entry;
    GtkEntry* ssn_entry;
    GtkEntry* id_card_entry;
    GtkDropDown* mother_dropdown;
    GtkDropDown* father_dropdown;
    GtkBox* address_list;
    GtkBox* partnership_list;
    sqlite3* db;
    GListModel* persons;
    PersonItem* item;
    GtkStringList* choices;
    GArray* choice_ids;
    GPtrArray* address_rows;
    GPtrArray* partnership_rows;
};

G_DEFINE_TYPE(PersonWindow, person_window, GTK_TYPE_APPLICATION_WINDOW)

static guint saved_signal;

static const Person*
edited_person(const PersonWindow* self) {
    return self->item ? person_item_get_person(self->item) : nullptr;
}

static gint64
edited_person_id(const PersonWindow* self) {
    const auto person = edited_person(self);
    return person ? person->id : 0;
}

static AddressRow*
address_row_at(const PersonWindow* self, const guint index) {
    return g_ptr_array_index(self->address_rows, index);
}

static GtkWidget*
new_entry(const char* text, const char* placeholder, const int width_chars) {
    const auto entry = gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(entry), text ? text : "");
    if (placeholder) {
        gtk_entry_set_placeholder_text(GTK_ENTRY(entry), placeholder);
    }
    if (width_chars) {
        gtk_editable_set_width_chars(GTK_EDITABLE(entry), width_chars);
    }
    gtk_entry_set_activates_default(GTK_ENTRY(entry), TRUE);
    return entry;
}

static GtkWidget*
labeled(const char* label, GtkWidget* input, const gboolean expand) {
    const auto caption = gtk_label_new(label);
    gtk_label_set_xalign(GTK_LABEL(caption), 0);
    gtk_widget_add_css_class(caption, "field-label");
    gtk_accessible_update_relation(GTK_ACCESSIBLE(input), GTK_ACCESSIBLE_RELATION_LABELLED_BY, caption, nullptr, -1);

    const auto box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_hexpand(box, expand);
    gtk_box_append(GTK_BOX(box), caption);
    gtk_box_append(GTK_BOX(box), input);
    return box;
}

static GtkWidget*
new_remove_button(const char* label, const GCallback on_clicked, const gpointer row, PersonWindow* self) {
    const auto button = gtk_button_new_from_icon_name("user-trash-symbolic");
    gtk_widget_add_css_class(button, "flat");
    gtk_widget_set_valign(button, GTK_ALIGN_START);
    gtk_widget_set_tooltip_text(button, label);
    gtk_accessible_update_property(GTK_ACCESSIBLE(button), GTK_ACCESSIBLE_PROPERTY_LABEL, label, -1);
    g_object_set_data(G_OBJECT(button), "row", row);
    g_signal_connect(button, "clicked", on_clicked, self);
    return button;
}

static GtkWidget*
new_horizontal_box(GtkWidget* first_child) {
    const auto box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_box_append(GTK_BOX(box), first_child);
    return box;
}

static void
build_person_choices(PersonWindow* self) {
    const gint64 no_person = 0;
    self->choices = gtk_string_list_new(nullptr);
    self->choice_ids = g_array_new(FALSE, FALSE, sizeof(gint64));
    gtk_string_list_append(self->choices, "Keine Angabe");
    g_array_append_val(self->choice_ids, no_person);

    for (guint i = 0; i < g_list_model_get_n_items(self->persons); i++) {
        g_autoptr(PersonItem) item = g_list_model_get_item(self->persons, i);
        const auto person = person_item_get_person(item);
        if (person->id == edited_person_id(self)) {
            continue;
        }
        g_autofree char* name = person_full_name(person);
        g_autofree char* text = g_strdup_printf("%s (%s)", name, person->id_card_number);
        gtk_string_list_append(self->choices, text);
        g_array_append_val(self->choice_ids, person->id);
    }
}

static guint
choice_index_of(const PersonWindow* self, const gint64 person_id) {
    auto index = 0U;
    for (guint i = 0; i < self->choice_ids->len; i++) {
        if (g_array_index(self->choice_ids, gint64, i) == person_id) {
            index = i;
        }
    }
    return index;
}

static void
setup_person_dropdown(const PersonWindow* self, GtkDropDown* dropdown, const gint64 selected_person_id) {
    g_autoptr(GtkExpression) expression = gtk_property_expression_new(GTK_TYPE_STRING_OBJECT, nullptr, "string");
    gtk_drop_down_set_model(dropdown, G_LIST_MODEL(self->choices));
    gtk_drop_down_set_expression(dropdown, expression);
    gtk_drop_down_set_enable_search(dropdown, TRUE);
    gtk_drop_down_set_search_match_mode(dropdown, GTK_STRING_FILTER_MATCH_MODE_SUBSTRING);
    gtk_drop_down_set_selected(dropdown, choice_index_of(self, selected_person_id));
}

static gint64
selected_person_id(const PersonWindow* self, GtkWidget* dropdown) {
    const auto index = gtk_drop_down_get_selected(GTK_DROP_DOWN(dropdown));
    return index < self->choice_ids->len ? g_array_index(self->choice_ids, gint64, index) : 0;
}

static void
on_remove_address_clicked(const GtkButton* button, const PersonWindow* self) {
    AddressRow* const row = g_object_get_data(G_OBJECT(button), "row");
    const auto was_main = gtk_check_button_get_active(GTK_CHECK_BUTTON(row->main));
    gtk_box_remove(self->address_list, row->row);
    g_ptr_array_remove(self->address_rows, row);
    if (was_main && self->address_rows->len > 0) {
        gtk_check_button_set_active(GTK_CHECK_BUTTON(address_row_at(self, 0)->main), TRUE);
    }
}

static GtkWidget*
new_address_header(PersonWindow* self, AddressRow* row) {
    row->main = gtk_check_button_new_with_label("Hauptadresse");
    gtk_widget_set_hexpand(row->main, TRUE);
    if (self->address_rows->len > 0) {
        gtk_check_button_set_group(GTK_CHECK_BUTTON(row->main), GTK_CHECK_BUTTON(address_row_at(self, 0)->main));
    }

    const auto header = new_horizontal_box(row->main);
    gtk_box_append(GTK_BOX(header),
                   new_remove_button("Adresse entfernen", G_CALLBACK(on_remove_address_clicked), row, self));
    return header;
}

static GtkWidget*
new_street_line(AddressRow* row, const Address* address) {
    row->street = new_entry(address ? address->street : nullptr, nullptr, 0);
    row->house_number = new_entry(address ? address->house_number : nullptr, nullptr, 6);
    row->supplement = new_entry(address ? address->address_supplement : nullptr, "z. B. Top 4", 10);

    const auto line = new_horizontal_box(labeled("Straße", row->street, TRUE));
    gtk_box_append(GTK_BOX(line), labeled("Hausnummer", row->house_number, FALSE));
    gtk_box_append(GTK_BOX(line), labeled("Zusatz", row->supplement, FALSE));
    return line;
}

static GtkWidget*
new_city_line(AddressRow* row, const Address* address) {
    row->postal_code = new_entry(address ? address->postal_code : nullptr, nullptr, 6);
    row->city = new_entry(address ? address->city : nullptr, nullptr, 0);
    row->country = new_entry(address ? address->country_code : "AT", nullptr, 4);
    gtk_entry_set_max_length(GTK_ENTRY(row->country), 2);

    const auto line = new_horizontal_box(labeled("PLZ", row->postal_code, FALSE));
    gtk_box_append(GTK_BOX(line), labeled("Ort", row->city, TRUE));
    gtk_box_append(GTK_BOX(line), labeled("Land", row->country, FALSE));
    return line;
}

static void
add_address_row(PersonWindow* self, const Address* address, const gboolean is_main) {
    const auto row = g_new0(AddressRow, 1);
    row->row = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_add_css_class(row->row, "form-row");
    gtk_box_append(GTK_BOX(row->row), new_address_header(self, row));
    gtk_box_append(GTK_BOX(row->row), new_street_line(row, address));
    gtk_box_append(GTK_BOX(row->row), new_city_line(row, address));

    gtk_box_append(self->address_list, row->row);
    g_ptr_array_add(self->address_rows, row);
    if (is_main || self->address_rows->len == 1) {
        gtk_check_button_set_active(GTK_CHECK_BUTTON(row->main), TRUE);
    }
}

static void
on_remove_partnership_clicked(const GtkButton* button, const PersonWindow* self) {
    PartnershipRow* const row = g_object_get_data(G_OBJECT(button), "row");
    gtk_box_remove(self->partnership_list, row->row);
    g_ptr_array_remove(self->partnership_rows, row);
}

static void
add_partnership_row(PersonWindow* self, const Partnership* partnership) {
    const auto row = g_new0(PartnershipRow, 1);
    row->partner = gtk_drop_down_new(nullptr, nullptr);
    setup_person_dropdown(self, GTK_DROP_DOWN(row->partner), partnership ? partnership->partner_id : 0);
    row->start_date = new_entry(partnership ? partnership->start_date : nullptr, "JJJJ-MM-TT", 11);
    row->end_date = new_entry(partnership ? partnership->end_date : nullptr, "JJJJ-MM-TT", 11);

    row->row = new_horizontal_box(labeled("Partner/in", row->partner, TRUE));
    gtk_widget_add_css_class(row->row, "form-row");
    gtk_box_append(GTK_BOX(row->row), labeled("Seit", row->start_date, FALSE));
    gtk_box_append(GTK_BOX(row->row), labeled("Bis", row->end_date, FALSE));
    gtk_box_append(GTK_BOX(row->row),
                   new_remove_button("Partnerschaft entfernen", G_CALLBACK(on_remove_partnership_clicked), row, self));

    gtk_box_append(self->partnership_list, row->row);
    g_ptr_array_add(self->partnership_rows, row);
}

static void
on_add_address_clicked(const GtkButton* button, PersonWindow* self) {
    add_address_row(self, nullptr, FALSE);
    gtk_widget_grab_focus(address_row_at(self, self->address_rows->len - 1)->street);
}

static void
on_add_partnership_clicked(const GtkButton* button, PersonWindow* self) {
    add_partnership_row(self, nullptr);
}

static gboolean
fail(const PersonWindow* self, GtkWidget* focus, const char* message) {
    gtk_label_set_text(self->error_label, message);
    gtk_widget_set_visible(GTK_WIDGET(self->error_label), TRUE);
    if (focus) {
        gtk_widget_grab_focus(focus);
    }
    return FALSE;
}

static char*
entry_text(const GtkWidget* entry) {
    return g_strstrip(g_strdup(gtk_editable_get_text(GTK_EDITABLE(entry))));
}

static gboolean
is_iso_date(const char* text) {
    int year, month, day;
    char rest;
    return strlen(text) == 10 && sscanf(text, "%4d-%2d-%2d%c", &year, &month, &day, &rest) == 3
           && g_date_valid_dmy(day, month, year);
}

static gboolean
is_digits_only(const char* text) {
    for (gsize i = 0; text[i]; i++) {
        if (!g_ascii_isdigit(text[i])) {
            return FALSE;
        }
    }
    return TRUE;
}

static gboolean
is_country_code(const char* text) {
    return strlen(text) == 2 && g_ascii_isalpha(text[0]) && g_ascii_isalpha(text[1]);
}

static gboolean
appears_before(char** words, const int index) {
    for (int i = 0; i < index; i++) {
        if (g_strcmp0(words[i], words[index]) == 0) {
            return TRUE;
        }
    }
    return FALSE;
}

static gboolean
read_first_names(const PersonWindow* self, Person* person) {
    g_autofree char* text = entry_text(GTK_WIDGET(self->first_names_entry));
    g_auto(GStrv) words = g_strsplit_set(text, " \t", -1);
    g_autoptr(GStrvBuilder) names = g_strv_builder_new();
    for (int i = 0; words[i]; i++) {
        if (!*words[i]) {
            continue;
        }
        if (appears_before(words, i)) {
            return fail(self, GTK_WIDGET(self->first_names_entry), "Ein Vorname kommt doppelt vor.");
        }
        g_strv_builder_add(names, words[i]);
    }
    person->first_names = g_strv_builder_end(names);
    if (!person->first_names[0]) {
        return fail(self, GTK_WIDGET(self->first_names_entry), "Gib mindestens einen Vornamen ein.");
    }
    return TRUE;
}

static gboolean
read_last_name(const PersonWindow* self, Person* person) {
    person->last_name = entry_text(GTK_WIDGET(self->last_name_entry));
    if (!*person->last_name) {
        return fail(self, GTK_WIDGET(self->last_name_entry), "Gib einen Nachnamen ein.");
    }
    return TRUE;
}

static gboolean
read_social_security_number(const PersonWindow* self, Person* person) {
    g_autofree char* ssn = entry_text(GTK_WIDGET(self->ssn_entry));
    const auto length = strlen(ssn);
    if (length < 10 || length > 12 || !is_digits_only(ssn)) {
        return fail(self, GTK_WIDGET(self->ssn_entry), "Die Sozialversicherungsnummer hat 10 bis 12 Ziffern.");
    }
    if (ssn[0] == '0') {
        return fail(self, GTK_WIDGET(self->ssn_entry), "Die Sozialversicherungsnummer darf nicht mit 0 beginnen.");
    }
    person->social_security_number = g_ascii_strtoll(ssn, nullptr, 10);
    return TRUE;
}

static gboolean
read_id_card_number(const PersonWindow* self, Person* person) {
    person->id_card_number = entry_text(GTK_WIDGET(self->id_card_entry));
    if (!*person->id_card_number) {
        return fail(self, GTK_WIDGET(self->id_card_entry), "Gib eine Ausweisnummer ein.");
    }
    return TRUE;
}

static gboolean
check_numbers_are_unique(const PersonWindow* self, const Person* person) {
    for (guint i = 0; i < g_list_model_get_n_items(self->persons); i++) {
        g_autoptr(PersonItem) item = g_list_model_get_item(self->persons, i);
        const auto other = person_item_get_person(item);
        if (other->id == person->id) {
            continue;
        }
        if (other->social_security_number == person->social_security_number) {
            return fail(self, GTK_WIDGET(self->ssn_entry),
                        "Diese Sozialversicherungsnummer gehört schon einer anderen Person.");
        }
        if (g_strcmp0(other->id_card_number, person->id_card_number) == 0) {
            return fail(self, GTK_WIDGET(self->id_card_entry),
                        "Diese Ausweisnummer gehört schon einer anderen Person.");
        }
    }
    return TRUE;
}

static gboolean
read_parents(const PersonWindow* self, Person* person) {
    person->mother_id = selected_person_id(self, GTK_WIDGET(self->mother_dropdown));
    person->father_id = selected_person_id(self, GTK_WIDGET(self->father_dropdown));
    if (person->mother_id && person->mother_id == person->father_id) {
        return fail(self, GTK_WIDGET(self->father_dropdown), "Mutter und Vater müssen verschiedene Personen sein.");
    }
    return TRUE;
}

static gboolean
read_address(const PersonWindow* self, const AddressRow* row, Address* address) {
    address->street = entry_text(row->street);
    address->house_number = entry_text(row->house_number);
    address->address_supplement = entry_text(row->supplement);
    address->postal_code = entry_text(row->postal_code);
    address->city = entry_text(row->city);
    address->country_code = g_strstrip(g_ascii_strup(gtk_editable_get_text(GTK_EDITABLE(row->country)), -1));

    if (!*address->street) {
        return fail(self, row->street, "Gib eine Straße ein.");
    }
    if (!*address->house_number) {
        return fail(self, row->house_number, "Gib eine Hausnummer ein.");
    }
    if (!*address->postal_code) {
        return fail(self, row->postal_code, "Gib eine Postleitzahl ein.");
    }
    if (!*address->city) {
        return fail(self, row->city, "Gib einen Ort ein.");
    }
    if (!is_country_code(address->country_code)) {
        return fail(self, row->country, "Das Land ist ein Code aus zwei Buchstaben, z. B. AT.");
    }
    return TRUE;
}

static gboolean
read_addresses(const PersonWindow* self, Person* person) {
    if (self->address_rows->len == 0) {
        return fail(self, nullptr, "Eine Person braucht mindestens eine Adresse.");
    }
    for (guint i = 0; i < self->address_rows->len; i++) {
        const auto row = address_row_at(self, i);
        const auto address = address_new();
        g_ptr_array_add(person->addresses, address);
        if (!read_address(self, row, address)) {
            return FALSE;
        }
        if (gtk_check_button_get_active(GTK_CHECK_BUTTON(row->main))) {
            person->main_address_index = i;
        }
    }
    return TRUE;
}

static gboolean
has_partner(const Person* person, const gint64 partner_id) {
    for (guint i = 0; i < person->partnerships->len; i++) {
        if (g_array_index(person->partnerships, Partnership, i).partner_id == partner_id) {
            return TRUE;
        }
    }
    return FALSE;
}

static gboolean
read_partnership(const PersonWindow* self, const PartnershipRow* row, const Person* person, Partnership* partnership) {
    partnership->partner_id = selected_person_id(self, row->partner);
    g_autofree char* start = entry_text(row->start_date);
    g_autofree char* end = entry_text(row->end_date);

    if (!partnership->partner_id) {
        return fail(self, row->partner, "Wähle die Partnerin oder den Partner aus.");
    }
    if (has_partner(person, partnership->partner_id)) {
        return fail(self, row->partner, "Diese Partnerschaft ist schon eingetragen.");
    }
    if (*start && !is_iso_date(start)) {
        return fail(self, row->start_date, "Das Datum hat die Form JJJJ-MM-TT, z. B. 2015-06-30.");
    }
    if (*end && !is_iso_date(end)) {
        return fail(self, row->end_date, "Das Datum hat die Form JJJJ-MM-TT, z. B. 2015-06-30.");
    }
    if (*start && *end && strcmp(end, start) < 0) {
        return fail(self, row->end_date, "Das Ende liegt vor dem Beginn der Partnerschaft.");
    }
    partnership->start_date = *start ? g_steal_pointer(&start) : nullptr;
    partnership->end_date = *end ? g_steal_pointer(&end) : nullptr;
    return TRUE;
}

static gboolean
read_partnerships(const PersonWindow* self, Person* person) {
    for (guint i = 0; i < self->partnership_rows->len; i++) {
        Partnership partnership = {};
        if (!read_partnership(self, g_ptr_array_index(self->partnership_rows, i), person, &partnership)) {
            return FALSE;
        }
        g_array_append_val(person->partnerships, partnership);
    }
    return TRUE;
}

static gboolean
read_form(const PersonWindow* self, Person* person) {
    return read_first_names(self, person) && read_last_name(self, person) && read_social_security_number(self, person)
           && read_id_card_number(self, person) && check_numbers_are_unique(self, person) && read_parents(self, person)
           && read_addresses(self, person) && read_partnerships(self, person);
}

static gboolean
save_person(const PersonWindow* self, const Person* person) {
    if (self->item) {
        return data_update_person(self->db, person);
    }
    return data_create_person(self->db, person) != 0;
}

static void
on_save_clicked(const GtkButton* button, PersonWindow* self) {
    gtk_widget_set_visible(GTK_WIDGET(self->error_label), FALSE);
    g_autoptr(Person) person = person_new();
    person->id = edited_person_id(self);
    if (!read_form(self, person)) {
        return;
    }
    if (!save_person(self, person)) {
        fail(self, nullptr,
             "Speichern fehlgeschlagen. Die Datenbank hat die Änderung abgelehnt, es wurde nichts geändert.");
        return;
    }
    g_signal_emit(self, saved_signal, 0);
    gtk_window_destroy(GTK_WINDOW(self));
}

static char*
children_text(const PersonWindow* self, const Person* person) {
    const auto text = g_string_new(nullptr);
    for (guint i = 0; i < person->child_ids->len; i++) {
        const auto child = person_item_find(self->persons, g_array_index(person->child_ids, gint64, i));
        if (!child) {
            continue;
        }
        g_autofree char* name = person_full_name(child);
        if (text->len) {
            g_string_append(text, ", ");
        }
        g_string_append(text, name);
    }
    if (!text->len) {
        g_string_append(text, "Keine");
    }
    return g_string_free(text, FALSE);
}

static void
fill_identity(const PersonWindow* self, const Person* person) {
    g_autofree char* first_names = person_first_names(person);
    g_autofree char* ssn = g_strdup_printf("%" G_GINT64_FORMAT, person->social_security_number);
    gtk_editable_set_text(GTK_EDITABLE(self->first_names_entry), first_names);
    gtk_editable_set_text(GTK_EDITABLE(self->last_name_entry), person->last_name);
    gtk_editable_set_text(GTK_EDITABLE(self->ssn_entry), ssn);
    gtk_editable_set_text(GTK_EDITABLE(self->id_card_entry), person->id_card_number);
}

static void
fill_relations(PersonWindow* self, const Person* person) {
    for (guint i = 0; i < person->addresses->len; i++) {
        add_address_row(self, g_ptr_array_index(person->addresses, i), i == person->main_address_index);
    }
    for (guint i = 0; i < person->partnerships->len; i++) {
        add_partnership_row(self, &g_array_index(person->partnerships, Partnership, i));
    }
    g_autofree char* children = children_text(self, person);
    gtk_label_set_text(self->children_label, children);
}

static void
fill_form(PersonWindow* self) {
    const auto person = edited_person(self);
    g_autofree char* heading = person ? person_full_name(person) : g_strdup("Neue Person");
    gtk_label_set_text(self->heading, heading);
    gtk_window_set_title(GTK_WINDOW(self), person ? "Person bearbeiten" : "Neue Person");

    setup_person_dropdown(self, self->mother_dropdown, person ? person->mother_id : 0);
    setup_person_dropdown(self, self->father_dropdown, person ? person->father_id : 0);
    if (!person) {
        add_address_row(self, nullptr, TRUE);
        gtk_label_set_text(self->children_label, "Keine");
        return;
    }
    fill_identity(self, person);
    fill_relations(self, person);
}

static void
person_window_dispose(GObject* object) {
    const auto self = PERSON_WINDOW(object);
    g_clear_object(&self->item);
    g_clear_object(&self->persons);
    g_clear_object(&self->choices);
    g_clear_pointer(&self->choice_ids, g_array_unref);
    g_clear_pointer(&self->address_rows, g_ptr_array_unref);
    g_clear_pointer(&self->partnership_rows, g_ptr_array_unref);
    G_OBJECT_CLASS(person_window_parent_class)->dispose(object);
}

static void
person_window_init(PersonWindow* self) {
    gtk_widget_init_template(GTK_WIDGET(self));
    self->address_rows = g_ptr_array_new_with_free_func(g_free);
    self->partnership_rows = g_ptr_array_new_with_free_func(g_free);
}

static void
person_window_class_init(PersonWindowClass* klass) {
    const auto widget_class = GTK_WIDGET_CLASS(klass);
    G_OBJECT_CLASS(klass)->dispose = person_window_dispose;

    saved_signal = g_signal_new("saved", G_TYPE_FROM_CLASS(klass), G_SIGNAL_RUN_LAST, 0, nullptr, nullptr, nullptr,
                                G_TYPE_NONE, 0);
    gtk_widget_class_add_binding_action(widget_class, GDK_KEY_Escape, 0, "window.close", nullptr);

    gtk_widget_class_set_template_from_resource(widget_class, "/at/julian/persistentdatadatabase/person/"
                                                              "person_window.ui");
    gtk_widget_class_bind_template_child(widget_class, PersonWindow, heading);
    gtk_widget_class_bind_template_child(widget_class, PersonWindow, children_label);
    gtk_widget_class_bind_template_child(widget_class, PersonWindow, error_label);
    gtk_widget_class_bind_template_child(widget_class, PersonWindow, first_names_entry);
    gtk_widget_class_bind_template_child(widget_class, PersonWindow, last_name_entry);
    gtk_widget_class_bind_template_child(widget_class, PersonWindow, ssn_entry);
    gtk_widget_class_bind_template_child(widget_class, PersonWindow, id_card_entry);
    gtk_widget_class_bind_template_child(widget_class, PersonWindow, mother_dropdown);
    gtk_widget_class_bind_template_child(widget_class, PersonWindow, father_dropdown);
    gtk_widget_class_bind_template_child(widget_class, PersonWindow, address_list);
    gtk_widget_class_bind_template_child(widget_class, PersonWindow, partnership_list);

    gtk_widget_class_bind_template_callback(widget_class, on_add_address_clicked);
    gtk_widget_class_bind_template_callback(widget_class, on_add_partnership_clicked);
    gtk_widget_class_bind_template_callback(widget_class, on_save_clicked);
}

PersonWindow*
person_window_new(GtkApplication* app, sqlite3* db, GListModel* persons, PersonItem* item) {
    PersonWindow* const self = g_object_new(PERSON_TYPE_WINDOW, "application", app, nullptr);
    self->db = db;
    self->persons = g_object_ref(persons);
    self->item = item ? g_object_ref(item) : nullptr;
    build_person_choices(self);
    fill_form(self);
    gtk_widget_grab_focus(GTK_WIDGET(self->first_names_entry));
    return self;
}
