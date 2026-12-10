#include "person_window.h"
#include "../../models/address_row.h"
#include "../../models/name_period.h"
#include "../../models/name_period_row.h"
#include "../../models/partnership.h"
#include "../../models/partnership_row.h"
#include "../../services/data.h"
#include "../card/person_card.h"

struct _PersonWindow {
    GtkApplicationWindow parent;
    GtkLabel* heading;
    GtkWidget* children_section;
    GtkFlowBox* children_list;
    GtkLabel* error_label;
    GtkEntry* birth_date_entry;
    GtkDropDown* gender_dropdown;
    GtkBox* first_name_list;
    GtkBox* last_name_list;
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
    GPtrArray* first_name_rows;
    GPtrArray* last_name_rows;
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

static char*
display_date(const char* iso_date) {
    int year, month, day;
    if (!iso_date || sscanf(iso_date, "%4d-%2d-%2d", &year, &month, &day) != 3) {
        return g_strdup(iso_date);
    }
    return g_strdup_printf("%02d-%02d-%04d", day, month, year);
}

static GtkWidget*
new_date_entry(const char* iso_date) {
    g_autofree char* text = display_date(iso_date);
    return new_entry(text, "TT-MM-JJJJ", 11);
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
    constexpr gint64 NO_PERSON = 0;
    self->choices = gtk_string_list_new(nullptr);
    self->choice_ids = g_array_new(FALSE, FALSE, sizeof(gint64));
    gtk_string_list_append(self->choices, "Keine Angabe");
    g_array_append_val(self->choice_ids, NO_PERSON);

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
    row->start_date = new_date_entry(partnership ? partnership->start_date : nullptr);
    row->end_date = new_date_entry(partnership ? partnership->end_date : nullptr);

    row->row = new_horizontal_box(labeled("Partner/in", row->partner, TRUE));
    gtk_widget_add_css_class(row->row, "form-row");
    gtk_box_append(GTK_BOX(row->row), labeled("Seit", row->start_date, FALSE));
    gtk_box_append(GTK_BOX(row->row), labeled("Bis", row->end_date, FALSE));
    gtk_box_append(GTK_BOX(row->row),
                   new_remove_button("Partnerschaft entfernen", G_CALLBACK(on_remove_partnership_clicked), row, self));

    gtk_box_append(self->partnership_list, row->row);
    g_ptr_array_add(self->partnership_rows, row);
}

static GPtrArray*
name_rows_of(const PersonWindow* self, const GtkWidget* list) {
    return list == GTK_WIDGET(self->first_name_list) ? self->first_name_rows : self->last_name_rows;
}

static void
on_remove_name_clicked(const GtkButton* button, const PersonWindow* self) {
    NamePeriodRow* const row = g_object_get_data(G_OBJECT(button), "row");
    const auto list = gtk_widget_get_parent(row->row);
    const auto rows = name_rows_of(self, list);
    gtk_box_remove(GTK_BOX(list), row->row);
    g_ptr_array_remove(rows, row);
}

static NamePeriodRow*
add_name_row(PersonWindow* self, GtkBox* list, const NamePeriod* period) {
    const auto is_first_names = list == self->first_name_list;
    const auto row = g_new0(NamePeriodRow, 1);
    row->name = new_entry(period ? period->name : nullptr, is_first_names ? "z. B. Anna Maria" : nullptr, 0);
    row->start_date = new_date_entry(period ? period->start_date : nullptr);
    row->end_date = new_date_entry(period ? period->end_date : nullptr);

    row->row = new_horizontal_box(labeled(is_first_names ? "Vornamen" : "Nachname", row->name, TRUE));
    gtk_widget_add_css_class(row->row, "form-row");
    gtk_box_append(GTK_BOX(row->row), labeled("Seit", row->start_date, FALSE));
    gtk_box_append(GTK_BOX(row->row), labeled("Bis", row->end_date, FALSE));
    gtk_box_append(GTK_BOX(row->row), new_remove_button(is_first_names ? "Vornamen entfernen" : "Nachnamen entfernen",
                                                        G_CALLBACK(on_remove_name_clicked), row, self));

    gtk_box_append(list, row->row);
    g_ptr_array_add(name_rows_of(self, GTK_WIDGET(list)), row);
    return row;
}

static void
on_add_first_name_clicked(const GtkButton* button, PersonWindow* self) {
    gtk_widget_grab_focus(add_name_row(self, self->first_name_list, nullptr)->name);
}

static void
on_add_last_name_clicked(const GtkButton* button, PersonWindow* self) {
    gtk_widget_grab_focus(add_name_row(self, self->last_name_list, nullptr)->name);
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

static char*
parse_date(const char* text) {
    int day, month, year;
    char rest;
    if (strlen(text) != 10 || sscanf(text, "%2d-%2d-%4d%c", &day, &month, &year, &rest) != 3
        || !g_date_valid_dmy(day, month, year)) {
        return nullptr;
    }
    return g_strdup_printf("%04d-%02d-%02d", year, month, day);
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
read_date(const PersonWindow* self, GtkWidget* entry, char** date) {
    g_autofree char* text = entry_text(entry);
    *date = *text ? parse_date(text) : nullptr;
    if (*text && !*date) {
        return fail(self, entry, "Das Datum hat die Form TT-MM-JJJJ, z. B. 30-06-2015.");
    }
    return TRUE;
}

static gboolean
read_date_range(const PersonWindow* self, GtkWidget* start_entry, GtkWidget* end_entry, const char* order_error,
                char** start_date, char** end_date) {
    if (!read_date(self, start_entry, start_date) || !read_date(self, end_entry, end_date)) {
        return FALSE;
    }
    if (*start_date && *end_date && strcmp(*end_date, *start_date) < 0) {
        return fail(self, end_entry, order_error);
    }
    return TRUE;
}

static gboolean
read_period_name(const PersonWindow* self, GtkWidget* entry, const gboolean is_first_names, char** name) {
    g_autofree char* text = entry_text(entry);
    g_auto(GStrv) words = g_strsplit_set(text, " \t", -1);
    g_autoptr(GStrvBuilder) builder = g_strv_builder_new();
    for (int i = 0; words[i]; i++) {
        if (!*words[i]) {
            continue;
        }
        if (is_first_names && appears_before(words, i)) {
            return fail(self, entry, "Ein Vorname kommt doppelt vor.");
        }
        g_strv_builder_add(builder, words[i]);
    }
    g_auto(GStrv) parts = g_strv_builder_end(builder);
    if (!parts[0]) {
        return fail(self, entry, is_first_names ? "Gib mindestens einen Vornamen ein." : "Gib einen Nachnamen ein.");
    }
    *name = g_strjoinv(" ", parts);
    return TRUE;
}

static gboolean
read_name_period(const PersonWindow* self, const NamePeriodRow* row, const gboolean is_first_names,
                 NamePeriod* period) {
    g_autofree char* name = nullptr;
    g_autofree char* start_date = nullptr;
    g_autofree char* end_date = nullptr;
    if (!read_period_name(self, row->name, is_first_names, &name)
        || !read_date_range(self, row->start_date, row->end_date, "Das Bis-Datum liegt vor dem Seit-Datum.",
                            &start_date, &end_date)) {
        return FALSE;
    }
    period->name = g_steal_pointer(&name);
    period->start_date = g_steal_pointer(&start_date);
    period->end_date = g_steal_pointer(&end_date);
    return TRUE;
}

static gboolean
check_one_current_name(const PersonWindow* self, const GPtrArray* rows, const GArray* periods,
                       const gboolean is_first_names) {
    const NamePeriodRow* current = nullptr;
    for (guint i = 0; i < periods->len; i++) {
        if (g_array_index(periods, NamePeriod, i).end_date) {
            continue;
        }
        const NamePeriodRow* const row = g_ptr_array_index(rows, i);
        if (current) {
            return fail(self, row->end_date,
                        is_first_names ? "Nur die aktuellen Vornamen dürfen ohne Bis-Datum sein."
                                       : "Nur der aktuelle Nachname darf ohne Bis-Datum sein.");
        }
        current = row;
    }
    if (!current) {
        const NamePeriodRow* const first_row = g_ptr_array_index(rows, 0);
        return fail(self, first_row->end_date,
                    is_first_names ? "Lass bei den aktuellen Vornamen das Bis-Datum leer."
                                   : "Lass beim aktuellen Nachnamen das Bis-Datum leer.");
    }
    return TRUE;
}

static gboolean
read_name_periods(const PersonWindow* self, const GPtrArray* rows, const gboolean is_first_names, GArray* periods) {
    if (rows->len == 0) {
        return fail(self, nullptr, is_first_names ? "Gib mindestens einen Vornamen ein." : "Gib einen Nachnamen ein.");
    }
    for (guint i = 0; i < rows->len; i++) {
        NamePeriod period = {};
        if (!read_name_period(self, g_ptr_array_index(rows, i), is_first_names, &period)) {
            return FALSE;
        }
        g_array_append_val(periods, period);
    }
    return check_one_current_name(self, rows, periods, is_first_names);
}

static char*
today_iso_date(void) {
    g_autoptr(GDateTime) now = g_date_time_new_now_local();
    return g_date_time_format(now, "%Y-%m-%d");
}

static gboolean
read_birth_date(const PersonWindow* self, Person* person) {
    const auto entry = GTK_WIDGET(self->birth_date_entry);
    g_autofree char* text = entry_text(entry);
    if (!*text) {
        return fail(self, entry, "Gib das Geburtsdatum ein.");
    }
    g_autofree char* date = parse_date(text);
    if (!date) {
        return fail(self, entry, "Das Geburtsdatum hat die Form TT-MM-JJJJ, z. B. 23-04-1990.");
    }
    g_autofree char* today = today_iso_date();
    if (strcmp(date, today) > 0) {
        return fail(self, entry, "Das Geburtsdatum liegt in der Zukunft.");
    }
    person->birth_date = g_steal_pointer(&date);
    return TRUE;
}

static gboolean
read_gender(const PersonWindow* self, Person* person) {
    person->gender = (Gender)(gtk_drop_down_get_selected(self->gender_dropdown) + GENDER_MALE);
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
    g_autofree char* start_date = nullptr;
    g_autofree char* end_date = nullptr;
    if (!partnership->partner_id) {
        return fail(self, row->partner, "Wähle die Partnerin oder den Partner aus.");
    }
    if (has_partner(person, partnership->partner_id)) {
        return fail(self, row->partner, "Diese Partnerschaft ist schon eingetragen.");
    }
    if (!read_date_range(self, row->start_date, row->end_date, "Das Ende liegt vor dem Beginn der Partnerschaft.",
                         &start_date, &end_date)) {
        return FALSE;
    }
    partnership->start_date = g_steal_pointer(&start_date);
    partnership->end_date = g_steal_pointer(&end_date);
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
    return read_name_periods(self, self->first_name_rows, TRUE, person->first_name_periods)
           && read_name_periods(self, self->last_name_rows, FALSE, person->last_name_periods)
           && read_birth_date(self, person) && read_gender(self, person) && read_social_security_number(self, person)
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

static PersonItem*
find_person_item(GListModel* persons, const gint64 person_id) {
    for (guint i = 0; i < g_list_model_get_n_items(persons); i++) {
        g_autoptr(PersonItem) item = g_list_model_get_item(persons, i);
        if (person_item_get_person(item)->id == person_id) {
            return g_steal_pointer(&item);
        }
    }
    return nullptr;
}

static void
on_child_saved(const PersonWindow* child, PersonWindow* self) {
    g_signal_emit(self, saved_signal, 0);
}

static void
on_child_clicked(const GtkButton* button, PersonWindow* self) {
    const auto child_id = *(gint64*)g_object_get_data(G_OBJECT(button), "person-id");
    g_autoptr(PersonItem) item = find_person_item(self->persons, child_id);
    if (!item) {
        return;
    }
    const auto app = gtk_window_get_application(GTK_WINDOW(self));
    const auto window = GTK_WINDOW(person_window_new(app, self->db, self->persons, item));
    g_signal_connect_object(window, "saved", G_CALLBACK(on_child_saved), self, G_CONNECT_DEFAULT);
    gtk_window_set_transient_for(window, GTK_WINDOW(self));
    gtk_window_set_modal(window, TRUE);
    gtk_window_present(window);
}

static void
fill_children(PersonWindow* self, const Person* person) {
    guint count = 0;
    for (guint i = 0; i < person->child_ids->len; i++) {
        const auto child = person_item_find(self->persons, g_array_index(person->child_ids, gint64, i));
        if (!child) {
            continue;
        }
        const auto card = person_card_new(child, FALSE);
        g_signal_connect(card, "clicked", G_CALLBACK(on_child_clicked), self);
        gtk_flow_box_append(self->children_list, card);
        count++;
    }
    gtk_widget_set_visible(self->children_section, count > 0);
}

static void
fill_names(PersonWindow* self, const Person* person) {
    for (guint i = 0; i < person->first_name_periods->len; i++) {
        add_name_row(self, self->first_name_list, &g_array_index(person->first_name_periods, NamePeriod, i));
    }
    for (guint i = 0; i < person->last_name_periods->len; i++) {
        add_name_row(self, self->last_name_list, &g_array_index(person->last_name_periods, NamePeriod, i));
    }
}

static void
fill_identity(const PersonWindow* self, const Person* person) {
    g_autofree char* ssn = g_strdup_printf("%" G_GINT64_FORMAT, person->social_security_number);
    g_autofree char* birth_date = display_date(person->birth_date);
    gtk_editable_set_text(GTK_EDITABLE(self->birth_date_entry), birth_date ? birth_date : "");
    gtk_drop_down_set_selected(self->gender_dropdown, person->gender - GENDER_MALE);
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
    fill_children(self, person);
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
        add_name_row(self, self->first_name_list, nullptr);
        add_name_row(self, self->last_name_list, nullptr);
        add_address_row(self, nullptr, TRUE);
        return;
    }
    fill_names(self, person);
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
    g_clear_pointer(&self->first_name_rows, g_ptr_array_unref);
    g_clear_pointer(&self->last_name_rows, g_ptr_array_unref);
    g_clear_pointer(&self->address_rows, g_ptr_array_unref);
    g_clear_pointer(&self->partnership_rows, g_ptr_array_unref);
    G_OBJECT_CLASS(person_window_parent_class)->dispose(object);
}

static void
person_window_init(PersonWindow* self) {
    gtk_widget_init_template(GTK_WIDGET(self));
    self->first_name_rows = g_ptr_array_new_with_free_func(g_free);
    self->last_name_rows = g_ptr_array_new_with_free_func(g_free);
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
    gtk_widget_class_bind_template_child(widget_class, PersonWindow, children_section);
    gtk_widget_class_bind_template_child(widget_class, PersonWindow, children_list);
    gtk_widget_class_bind_template_child(widget_class, PersonWindow, error_label);
    gtk_widget_class_bind_template_child(widget_class, PersonWindow, birth_date_entry);
    gtk_widget_class_bind_template_child(widget_class, PersonWindow, gender_dropdown);
    gtk_widget_class_bind_template_child(widget_class, PersonWindow, first_name_list);
    gtk_widget_class_bind_template_child(widget_class, PersonWindow, last_name_list);
    gtk_widget_class_bind_template_child(widget_class, PersonWindow, ssn_entry);
    gtk_widget_class_bind_template_child(widget_class, PersonWindow, id_card_entry);
    gtk_widget_class_bind_template_child(widget_class, PersonWindow, mother_dropdown);
    gtk_widget_class_bind_template_child(widget_class, PersonWindow, father_dropdown);
    gtk_widget_class_bind_template_child(widget_class, PersonWindow, address_list);
    gtk_widget_class_bind_template_child(widget_class, PersonWindow, partnership_list);

    gtk_widget_class_bind_template_callback(widget_class, on_add_first_name_clicked);
    gtk_widget_class_bind_template_callback(widget_class, on_add_last_name_clicked);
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
    if (self->first_name_rows->len > 0) {
        const NamePeriodRow* const first_row = g_ptr_array_index(self->first_name_rows, 0);
        gtk_widget_grab_focus(first_row->name);
    }
    return self;
}
