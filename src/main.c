#include <gtk/gtk.h>
#include <sqlite3.h>

#include "database/database.h"
#include "interface/entry/entry_window.h"

static void
on_startup(const GtkApplication* app, const gconstpointer user_data) {
    const auto css = gtk_css_provider_new();
    gtk_css_provider_load_from_resource(css, "/at/julian/persistentdatadatabase/style.css");
    gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(css),
                                               GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(css);
}

static void
on_activate(GtkApplication* app, sqlite3* db) {
    auto win = gtk_application_get_active_window(app);
    if (!win) {
        win = GTK_WINDOW(entry_window_new(app, db));
    }
    gtk_window_present(win);
}

int
main(int argc, char** argv) {
    const auto db = database_open("database.db");
    if (!db) {
        return 1;
    }

    const auto app = gtk_application_new("at.julian.persistentdatadatabase", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "startup", G_CALLBACK(on_startup), nullptr);
    g_signal_connect(app, "activate", G_CALLBACK(on_activate), db);
    const auto status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);

    sqlite3_close(db);
    return status;
}