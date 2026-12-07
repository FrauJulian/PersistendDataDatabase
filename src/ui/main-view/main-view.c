//
// Created by frauj on 07.12.2026.
//

#include "main-view.h"

struct _MainWindow {
    GtkApplicationWindow parent;

    GtkLabel *label;
};

G_DEFINE_TYPE(MainWindow, main_window, GTK_TYPE_APPLICATION_WINDOW)

static void main_window_init(MainWindow *self) {
    gtk_widget_init_template(GTK_WIDGET(self));
    gtk_label_set_text(self->label, "Hello World!");
}

static void main_window_class_init(MainWindowClass *klass) {
    GtkWidgetClass *widget_class = GTK_WIDGET_CLASS(klass);

    gtk_widget_class_set_template_from_resource(
        widget_class, "/at/julian/persistentdatadatabase/main-view/main-window.ui");
    gtk_widget_class_bind_template_child(widget_class, MainWindow, label);
}

MainWindow *main_window_new(GtkApplication *app) {
    return g_object_new(MAIN_TYPE_WINDOW, "application", app, NULL);
}
