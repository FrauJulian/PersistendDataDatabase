#pragma once

#include <glib.h>
#include "gender.h"

typedef struct {
    gint64 id;
    GStrv first_names;
    char* last_name;
    gint64 social_security_number;
    char* id_card_number;
    char* birth_date;
    Gender gender;
    GArray* first_name_periods;
    GArray* last_name_periods;
    gint64 mother_id;
    gint64 father_id;
    GArray* child_ids;
    GArray* partnerships;
    GPtrArray* addresses;
    guint main_address_index;
} Person;

Person* person_new();
void person_free(Person* person);
char* person_first_names(const Person* person);
char* person_full_name(const Person* person);

G_DEFINE_AUTOPTR_CLEANUP_FUNC(Person, person_free)
