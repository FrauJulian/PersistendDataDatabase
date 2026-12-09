#include "person.h"
#include "address.h"
#include "partnership.h"

static void
partnership_clear(const gpointer data) {
    const Partnership* const partnership = data;
    g_free(partnership->start_date);
    g_free(partnership->end_date);
}

Person*
person_new() {
    const auto person = g_new0(Person, 1);
    person->child_ids = g_array_new(FALSE, FALSE, sizeof(gint64));
    person->partnerships = g_array_new(FALSE, FALSE, sizeof(Partnership));
    g_array_set_clear_func(person->partnerships, partnership_clear);
    person->addresses = g_ptr_array_new_with_free_func((GDestroyNotify)address_free);
    return person;
}

void
person_free(Person* person) {
    if (!person) {
        return;
    }
    g_strfreev(person->first_names);
    g_free(person->last_name);
    g_free(person->id_card_number);
    g_array_unref(person->child_ids);
    g_array_unref(person->partnerships);
    g_ptr_array_unref(person->addresses);
    g_free(person);
}

char*
person_first_names(const Person* person) {
    return person->first_names ? g_strjoinv(" ", person->first_names) : g_strdup("");
}

char*
person_full_name(const Person* person) {
    g_autofree char* first_names = person_first_names(person);
    return g_strdup_printf("%s %s", first_names, person->last_name ? person->last_name : "");
}
