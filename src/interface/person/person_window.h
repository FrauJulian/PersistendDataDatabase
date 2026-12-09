#pragma once

#include <gtk/gtk.h>
#include <sqlite3.h>
#include "../../models/person_item.h"

#define PERSON_TYPE_WINDOW (person_window_get_type())
G_DECLARE_FINAL_TYPE(PersonWindow, person_window, PERSON, WINDOW, GtkApplicationWindow)

PersonWindow* person_window_new(GtkApplication* app, sqlite3* db, GListModel* persons, PersonItem* item);
