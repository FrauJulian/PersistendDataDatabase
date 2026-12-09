#pragma once

#include <glib.h>

typedef struct {
    gint64 partner_id;
    char *start_date; // ISO 8601
    char *end_date; // ISO 8601
} Partnership;

typedef struct {
    gint64 id;
    GStrv first_names;
    char *last_name;
    gint64 social_security_number;
    char *id_card_number;
    gint64 mother_id;
    gint64 father_id;
    GArray *child_ids;
    GArray *partnerships;
    GPtrArray *addresses;
    guint main_address_index;
} Person;

Person *person_new();
void person_free(Person *person);

G_DEFINE_AUTOPTR_CLEANUP_FUNC(Person, person_free)
