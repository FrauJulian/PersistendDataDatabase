#include <gtk/gtk.h>

static void on_activate(GtkApplication *app, gpointer user_data) {
    GtkWindow *win = gtk_application_get_active_window(app);
    if (!win) {
        win = GTK_WINDOW(gtk_application_window_new(app));
        gtk_window_set_title(win, "Demo");
        gtk_window_set_default_size(win, 640, 480);
    }
    gtk_window_present(win);
}

static void on_startup(GApplication *app, gpointer user_data) {
    g_application_hold(app);
}

int main(int argc, char **argv) {
    GtkApplication *app = gtk_application_new("at.julian.demo", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(on_activate), NULL);
    g_signal_connect(app, "startup", G_CALLBACK(on_startup), NULL);
    int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return status;
}