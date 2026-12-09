#include "person_window.h"
#include "../../database/database.h"

struct _PersonWindow {
    GtkApplicationWindow parent;
    GtkLabel *label;
    sqlite3 *db;
};

G_DEFINE_TYPE(PersonWindow, person_window, GTK_TYPE_APPLICATION_WINDOW)

static void person_window_init(PersonWindow *self) {
    gtk_widget_init_template(GTK_WIDGET(self));
}

static void person_window_class_init(PersonWindowClass *klass) {
    const auto widget_class = GTK_WIDGET_CLASS(klass);

    gtk_widget_class_set_template_from_resource(
        widget_class, "/at/julian/persistentdatadatabase/person/person_window.ui");
    gtk_widget_class_bind_template_child(widget_class, PersonWindow, label);
}

PersonWindow *person_window_new(GtkApplication *app, sqlite3 *db) {
    PersonWindow *self = g_object_new(PERSON_TYPE_WINDOW, "application", app, nullptr);
    self->db = db;

    return self;
}
