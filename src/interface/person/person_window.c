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

static char*
full_name(const Person* person) {
    g_autofree char* first_names = person->first_names ? g_strjoinv(" ", person->first_names) : g_strdup("");
    return g_strdup_printf("%s %s", first_names, person->last_name);
}

static gint64
own_id(const PersonWindow* self) {
    return self->item ? person_item_get_person(self->item)->id : 0;
}

static const Person*
find_person(const PersonWindow* self, const gint64 id) {
    for (guint i = 0; i < g_list_model_get_n_items(self->persons); i++) {
        g_autoptr(PersonItem) item = g_list_model_get_item(self->persons, i);
        if (person_item_get_person(item)->id == id) {
            return person_item_get_person(item);
        }
    }
    return nullptr;
}

static void
build_choices(PersonWindow* self) {
    self->choices = gtk_string_list_new(nullptr);
    self->choice_ids = g_array_new(FALSE, FALSE, sizeof(gint64));
    const gint64 none = 0;
    gtk_string_list_append(self->choices, "Keine Angabe");
    g_array_append_val(self->choice_ids, none);

    for (guint i = 0; i < g_list_model_get_n_items(self->persons); i++) {
        g_autoptr(PersonItem) item = g_list_model_get_item(self->persons, i);
        const auto person = person_item_get_person(item);
        if (person->id == own_id(self)) {
            continue;
        }
        g_autofree char* name = full_name(person);
        g_autofree char* text = g_strdup_printf("%s (%s)", name, person->id_card_number);
        gtk_string_list_append(self->choices, text);
        g_array_append_val(self->choice_ids, person->id);
    }
}

static void
setup_dropdown(const PersonWindow* self, GtkDropDown* dropdown, const gint64 selected_id) {
    g_autoptr(GtkExpression) expression = gtk_property_expression_new(GTK_TYPE_STRING_OBJECT, nullptr, "string");
    gtk_drop_down_set_model(dropdown, G_LIST_MODEL(self->choices));
    gtk_drop_down_set_expression(dropdown, expression);
    gtk_drop_down_set_enable_search(dropdown, TRUE);
    gtk_drop_down_set_search_match_mode(dropdown, GTK_STRING_FILTER_MATCH_MODE_SUBSTRING);

    guint index = 0;
    for (guint i = 0; i < self->choice_ids->len; i++) {
        if (g_array_index(self->choice_ids, gint64, i) == selected_id) {
            index = i;
        }
    }
    gtk_drop_down_set_selected(dropdown, index);
}

static gint64
selected_id(const PersonWindow* self, GtkWidget* dropdown) {
    const auto index = gtk_drop_down_get_selected(GTK_DROP_DOWN(dropdown));
    return index < self->choice_ids->len ? g_array_index(self->choice_ids, gint64, index) : 0;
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
    const auto box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    const auto caption = gtk_label_new(label);
    gtk_label_set_xalign(GTK_LABEL(caption), 0);
    gtk_widget_add_css_class(caption, "field-label");
    gtk_accessible_update_relation(GTK_ACCESSIBLE(input), GTK_ACCESSIBLE_RELATION_LABELLED_BY, caption, nullptr, -1);
    gtk_widget_set_hexpand(box, expand);
    gtk_box_append(GTK_BOX(box), caption);
    gtk_box_append(GTK_BOX(box), input);
    return box;
}

static GtkWidget*
remove_button(const char* label) {
    const auto button = gtk_button_new_from_icon_name("user-trash-symbolic");
    gtk_widget_add_css_class(button, "flat");
    gtk_widget_set_valign(button, GTK_ALIGN_START);
    gtk_widget_set_tooltip_text(button, label);
    gtk_accessible_update_property(GTK_ACCESSIBLE(button), GTK_ACCESSIBLE_PROPERTY_LABEL, label, -1);
    return button;
}

static GtkWidget*
row_of(GtkWidget* child, const int spacing) {
    const auto box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, spacing);
    if (child) {
        gtk_box_append(GTK_BOX(box), child);
    }
    return box;
}

static void
on_remove_address_clicked(GtkButton* button, const PersonWindow* self) {
    AddressRow* const row = g_object_get_data(G_OBJECT(button), "row");
    const auto was_main = gtk_check_button_get_active(GTK_CHECK_BUTTON(row->main));
    gtk_box_remove(self->address_list, row->row);
    g_ptr_array_remove(self->address_rows, row);
    if (was_main && self->address_rows->len > 0) {
        gtk_check_button_set_active(GTK_CHECK_BUTTON(((AddressRow*)g_ptr_array_index(self->address_rows, 0))->main),
                                    TRUE);
    }
}

static void
add_address_row(PersonWindow* self, const Address* address, const gboolean main) {
    const auto row = g_new0(AddressRow, 1);
    row->row = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_add_css_class(row->row, "form-row");

    row->main = gtk_check_button_new_with_label("Hauptadresse");
    if (self->address_rows->len > 0) {
        gtk_check_button_set_group(GTK_CHECK_BUTTON(row->main),
                                   GTK_CHECK_BUTTON(((AddressRow*)g_ptr_array_index(self->address_rows, 0))->main));
    }
    gtk_widget_set_hexpand(row->main, TRUE);
    const auto remove = remove_button("Adresse entfernen");
    g_object_set_data(G_OBJECT(remove), "row", row);
    g_signal_connect(remove, "clicked", G_CALLBACK(on_remove_address_clicked), self);
    const auto header = row_of(row->main, 12);
    gtk_box_append(GTK_BOX(header), remove);

    row->street = new_entry(address ? address->street : nullptr, nullptr, 0);
    row->house_number = new_entry(address ? address->house_number : nullptr, nullptr, 6);
    row->supplement = new_entry(address ? address->address_supplement : nullptr, "z. B. Top 4", 10);
    const auto first = row_of(labeled("Straße", row->street, TRUE), 12);
    gtk_box_append(GTK_BOX(first), labeled("Hausnummer", row->house_number, FALSE));
    gtk_box_append(GTK_BOX(first), labeled("Zusatz", row->supplement, FALSE));

    row->postal_code = new_entry(address ? address->postal_code : nullptr, nullptr, 6);
    row->city = new_entry(address ? address->city : nullptr, nullptr, 0);
    row->country = new_entry(address ? address->country_code : "AT", nullptr, 4);
    gtk_entry_set_max_length(GTK_ENTRY(row->country), 2);
    const auto second = row_of(labeled("PLZ", row->postal_code, FALSE), 12);
    gtk_box_append(GTK_BOX(second), labeled("Ort", row->city, TRUE));
    gtk_box_append(GTK_BOX(second), labeled("Land", row->country, FALSE));

    gtk_box_append(GTK_BOX(row->row), header);
    gtk_box_append(GTK_BOX(row->row), first);
    gtk_box_append(GTK_BOX(row->row), second);
    gtk_box_append(self->address_list, row->row);
    g_ptr_array_add(self->address_rows, row);
    if (main || self->address_rows->len == 1) {
        gtk_check_button_set_active(GTK_CHECK_BUTTON(row->main), TRUE);
    }
}

static void
on_remove_partnership_clicked(GtkButton* button, const PersonWindow* self) {
    PartnershipRow* const row = g_object_get_data(G_OBJECT(button), "row");
    gtk_box_remove(self->partnership_list, row->row);
    g_ptr_array_remove(self->partnership_rows, row);
}

static void
add_partnership_row(PersonWindow* self, const Partnership* partnership) {
    const auto row = g_new0(PartnershipRow, 1);
    row->row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_add_css_class(row->row, "form-row");

    row->partner = gtk_drop_down_new(nullptr, nullptr);
    setup_dropdown(self, GTK_DROP_DOWN(row->partner), partnership ? partnership->partner_id : 0);
    row->start_date = new_entry(partnership ? partnership->start_date : nullptr, "JJJJ-MM-TT", 11);
    row->end_date = new_entry(partnership ? partnership->end_date : nullptr, "JJJJ-MM-TT", 11);
    const auto remove = remove_button("Partnerschaft entfernen");
    g_object_set_data(G_OBJECT(remove), "row", row);
    g_signal_connect(remove, "clicked", G_CALLBACK(on_remove_partnership_clicked), self);

    gtk_box_append(GTK_BOX(row->row), labeled("Partner/in", row->partner, TRUE));
    gtk_box_append(GTK_BOX(row->row), labeled("Seit", row->start_date, FALSE));
    gtk_box_append(GTK_BOX(row->row), labeled("Bis", row->end_date, FALSE));
    gtk_box_append(GTK_BOX(row->row), remove);
    gtk_box_append(self->partnership_list, row->row);
    g_ptr_array_add(self->partnership_rows, row);
}

static void
on_add_address_clicked(const GtkButton* button, PersonWindow* self) {
    add_address_row(self, nullptr, FALSE);
    gtk_widget_grab_focus(((AddressRow*)g_ptr_array_index(self->address_rows, self->address_rows->len - 1))->street);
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
text_of(GtkWidget* entry) {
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
read_identity(const PersonWindow* self, Person* person) {
    g_autofree char* first_names = text_of(GTK_WIDGET(self->first_names_entry));
    g_auto(GStrv) parts = g_strsplit_set(first_names, " \t", -1);
    g_autoptr(GStrvBuilder) names = g_strv_builder_new();
    for (int i = 0; parts[i]; i++) {
        if (!*parts[i]) {
            continue;
        }
        for (int j = 0; j < i; j++) {
            if (g_strcmp0(parts[i], parts[j]) == 0) {
                return fail(self, GTK_WIDGET(self->first_names_entry), "Ein Vorname kommt doppelt vor.");
            }
        }
        g_strv_builder_add(names, parts[i]);
    }
    person->first_names = g_strv_builder_end(names);
    if (!person->first_names[0]) {
        return fail(self, GTK_WIDGET(self->first_names_entry), "Gib mindestens einen Vornamen ein.");
    }

    person->last_name = text_of(GTK_WIDGET(self->last_name_entry));
    if (!*person->last_name) {
        return fail(self, GTK_WIDGET(self->last_name_entry), "Gib einen Nachnamen ein.");
    }

    g_autofree char* ssn = text_of(GTK_WIDGET(self->ssn_entry));
    const auto length = strlen(ssn);
    auto digits = length >= 10 && length <= 12;
    for (gsize i = 0; digits && i < length; i++) {
        digits = g_ascii_isdigit(ssn[i]);
    }
    if (!digits) {
        return fail(self, GTK_WIDGET(self->ssn_entry), "Die Sozialversicherungsnummer hat 10 bis 12 Ziffern.");
    }
    if (ssn[0] == '0') {
        return fail(self, GTK_WIDGET(self->ssn_entry), "Die Sozialversicherungsnummer darf nicht mit 0 beginnen.");
    }
    person->social_security_number = g_ascii_strtoll(ssn, nullptr, 10);

    person->id_card_number = text_of(GTK_WIDGET(self->id_card_entry));
    if (!*person->id_card_number) {
        return fail(self, GTK_WIDGET(self->id_card_entry), "Gib eine Ausweisnummer ein.");
    }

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

    person->mother_id = selected_id(self, GTK_WIDGET(self->mother_dropdown));
    person->father_id = selected_id(self, GTK_WIDGET(self->father_dropdown));
    if (person->mother_id && person->mother_id == person->father_id) {
        return fail(self, GTK_WIDGET(self->father_dropdown), "Mutter und Vater müssen verschiedene Personen sein.");
    }
    return TRUE;
}

static gboolean
read_addresses(const PersonWindow* self, Person* person) {
    if (self->address_rows->len == 0) {
        return fail(self, nullptr, "Eine Person braucht mindestens eine Adresse.");
    }
    for (guint i = 0; i < self->address_rows->len; i++) {
        const AddressRow* const row = g_ptr_array_index(self->address_rows, i);
        const auto address = address_new();
        g_ptr_array_add(person->addresses, address);
        address->street = text_of(row->street);
        address->house_number = text_of(row->house_number);
        address->address_supplement = text_of(row->supplement);
        address->postal_code = text_of(row->postal_code);
        address->city = text_of(row->city);
        address->country_code = g_ascii_strup(gtk_editable_get_text(GTK_EDITABLE(row->country)), -1);
        g_strstrip(address->country_code);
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
        if (strlen(address->country_code) != 2 || !g_ascii_isalpha(address->country_code[0])
            || !g_ascii_isalpha(address->country_code[1])) {
            return fail(self, row->country, "Das Land ist ein Code aus zwei Buchstaben, z. B. AT.");
        }
        if (gtk_check_button_get_active(GTK_CHECK_BUTTON(row->main))) {
            person->main_address_index = i;
        }
    }
    return TRUE;
}

static gboolean
read_partnerships(const PersonWindow* self, Person* person) {
    for (guint i = 0; i < self->partnership_rows->len; i++) {
        const PartnershipRow* const row = g_ptr_array_index(self->partnership_rows, i);
        Partnership partnership = {.partner_id = selected_id(self, row->partner)};
        g_autofree char* start = text_of(row->start_date);
        g_autofree char* end = text_of(row->end_date);
        if (!partnership.partner_id) {
            return fail(self, row->partner, "Wähle die Partnerin oder den Partner aus.");
        }
        for (guint j = 0; j < person->partnerships->len; j++) {
            if (g_array_index(person->partnerships, Partnership, j).partner_id == partnership.partner_id) {
                return fail(self, row->partner, "Diese Partnerschaft ist schon eingetragen.");
            }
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
        partnership.start_date = *start ? g_steal_pointer(&start) : nullptr;
        partnership.end_date = *end ? g_steal_pointer(&end) : nullptr;
        g_array_append_val(person->partnerships, partnership);
    }
    return TRUE;
}

static void
on_save_clicked(const GtkButton* button, PersonWindow* self) {
    gtk_widget_set_visible(GTK_WIDGET(self->error_label), FALSE);
    g_autoptr(Person) person = person_new();
    person->id = own_id(self);
    if (!read_identity(self, person) || !read_addresses(self, person) || !read_partnerships(self, person)) {
        return;
    }

    const auto saved = self->item ? data_update_person(self->db, person) : data_create_person(self->db, person) != 0;
    if (!saved) {
        fail(self, nullptr,
             "Speichern fehlgeschlagen. Die Datenbank hat die Änderung abgelehnt, es wurde nichts geändert.");
        return;
    }
    g_signal_emit(self, saved_signal, 0);
    gtk_window_destroy(GTK_WINDOW(self));
}

static void
fill_form(PersonWindow* self) {
    const auto person = self->item ? person_item_get_person(self->item) : nullptr;
    g_autofree char* name = person ? full_name(person) : g_strdup("Neue Person");
    gtk_label_set_text(self->heading, name);
    gtk_window_set_title(GTK_WINDOW(self), person ? "Person bearbeiten" : "Neue Person");

    setup_dropdown(self, self->mother_dropdown, person ? person->mother_id : 0);
    setup_dropdown(self, self->father_dropdown, person ? person->father_id : 0);
    if (!person) {
        add_address_row(self, nullptr, TRUE);
        gtk_label_set_text(self->children_label, "Keine");
        return;
    }

    g_autofree char* first_names = g_strjoinv(" ", person->first_names);
    g_autofree char* ssn = g_strdup_printf("%" G_GINT64_FORMAT, person->social_security_number);
    gtk_editable_set_text(GTK_EDITABLE(self->first_names_entry), first_names);
    gtk_editable_set_text(GTK_EDITABLE(self->last_name_entry), person->last_name);
    gtk_editable_set_text(GTK_EDITABLE(self->ssn_entry), ssn);
    gtk_editable_set_text(GTK_EDITABLE(self->id_card_entry), person->id_card_number);

    for (guint i = 0; i < person->addresses->len; i++) {
        add_address_row(self, g_ptr_array_index(person->addresses, i), i == person->main_address_index);
    }
    for (guint i = 0; i < person->partnerships->len; i++) {
        add_partnership_row(self, &g_array_index(person->partnerships, Partnership, i));
    }

    g_autoptr(GString) children = g_string_new(nullptr);
    for (guint i = 0; i < person->child_ids->len; i++) {
        const auto child = find_person(self, g_array_index(person->child_ids, gint64, i));
        if (!child) {
            continue;
        }
        g_autofree char* child_name = full_name(child);
        if (children->len) {
            g_string_append(children, ", ");
        }
        g_string_append(children, child_name);
    }
    gtk_label_set_text(self->children_label, children->len ? children->str : "Keine");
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
    build_choices(self);
    fill_form(self);
    gtk_widget_grab_focus(GTK_WIDGET(self->first_names_entry));
    return self;
}
