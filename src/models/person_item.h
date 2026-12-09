#pragma once

#include <gio/gio.h>
#include "person.h"

#define PERSON_TYPE_ITEM (person_item_get_type())
G_DECLARE_FINAL_TYPE(PersonItem, person_item, PERSON, ITEM, GObject)

PersonItem* person_item_new(Person* person);
const Person* person_item_get_person(const PersonItem* self);
const Person* person_item_find(GListModel* items, gint64 person_id);
