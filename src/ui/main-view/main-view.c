#include "main-view.h"
#include "../../db/database.h"

struct _MainWindow {
    GtkApplicationWindow parent;
    GtkLabel *label;
    sqlite3 *db;
};

G_DEFINE_TYPE(MainWindow, main_window, GTK_TYPE_APPLICATION_WINDOW)

static void main_window_init(MainWindow *self) {
    gtk_widget_init_template(GTK_WIDGET(self));
}

static void main_window_class_init(MainWindowClass *klass) {
    GtkWidgetClass *widget_class = GTK_WIDGET_CLASS(klass);

    gtk_widget_class_set_template_from_resource(
        widget_class, "/at/julian/persistentdatadatabase/main-view/main-window.ui");
    gtk_widget_class_bind_template_child(widget_class, MainWindow, label);
}

MainWindow *main_window_new(GtkApplication *app, sqlite3 *db) {
    MainWindow *self = g_object_new(MAIN_TYPE_WINDOW, "application", app, nullptr);
    self->db = db;

    //TODO: Data Bindings

    return self;
}
