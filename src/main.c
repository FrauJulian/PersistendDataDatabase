#include <sqlite3.h>
#include <gtk/gtk.h>

#include "db/database.h"
#include "ui/entry_window/entry_window.h"

static void on_activate(GtkApplication *app, sqlite3 *db) {
    GtkWindow *win = gtk_application_get_active_window(app);
    if (!win) {
        win = GTK_WINDOW(entry_window_new(app, db));
        gtk_window_set_title(win, "Database");
        gtk_window_set_default_size(win, 640, 480);
    }
    gtk_window_present(win);
}

int main(int argc, char **argv) {
    sqlite3 *db = database_open("database.db");
    if (!db) return 1;

    GtkApplication *app = gtk_application_new("at.julian.persistentdatadatabase", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(on_activate), db);
    int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);

    sqlite3_close(db);
    return status;
}