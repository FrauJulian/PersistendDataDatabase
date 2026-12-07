#pragma once

#include <gtk/gtk.h>
#include <sqlite3.h>

#define MAIN_TYPE_WINDOW (main_window_get_type())
G_DECLARE_FINAL_TYPE(MainWindow, main_window, MAIN, WINDOW, GtkApplicationWindow)

MainWindow *main_window_new(GtkApplication *app, sqlite3 *db);
