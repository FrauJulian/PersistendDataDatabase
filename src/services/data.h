#pragma once

#include <gio/gio.h>
#include <sqlite3.h>
#include "../models/person.h"
#include "../models/address.h"

GListModel *data_get_persons(sqlite3 *db);

Person *data_get_person(sqlite3 *db, gint64 id);

gint64 data_create_person(sqlite3 *db, const Person *person);

gboolean data_update_person(sqlite3 *db, const Person *person);

gboolean data_delete_person(sqlite3 *db, gint64 id);

Address *data_get_address(sqlite3 *db, gint64 id);

gint64 data_create_address(sqlite3 *db, const Address *address);

gboolean data_update_address(sqlite3 *db, const Address *address);

gboolean data_delete_address(sqlite3 *db, gint64 id);
