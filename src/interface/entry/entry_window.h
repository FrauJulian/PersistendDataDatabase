#pragma once

#include <gtk/gtk.h>
#include <sqlite3.h>

#define ENTRY_TYPE_WINDOW (entry_window_get_type())
G_DECLARE_FINAL_TYPE(EntryWindow, entry_window, ENTRY, WINDOW, GtkApplicationWindow)

EntryWindow* entry_window_new(GtkApplication* app, sqlite3* db);
