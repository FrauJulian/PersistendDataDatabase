#include "entry_window.h"
#include "../../db/database.h"

struct _EntryWindow {
    GtkApplicationWindow parent;
    GtkLabel *label;
    sqlite3 *db;
};

G_DEFINE_TYPE(EntryWindow, entry_window, GTK_TYPE_APPLICATION_WINDOW)

static void entry_window_init(EntryWindow *self) {
    gtk_widget_init_template(GTK_WIDGET(self));
}

static void entry_window_class_init(EntryWindowClass *klass) {
    GtkWidgetClass *widget_class = GTK_WIDGET_CLASS(klass);

    gtk_widget_class_set_template_from_resource(
        widget_class, "/at/julian/persistentdatadatabase/entry_window/entry_window.ui");
    gtk_widget_class_bind_template_child(widget_class, EntryWindow, label);
}

EntryWindow *entry_window_new(GtkApplication *app, sqlite3 *db) {
    EntryWindow *self = g_object_new(ENTRY_TYPE_WINDOW, "application", app, nullptr);
    self->db = db;

    //TODO: Data Bindings

    return self;
}
