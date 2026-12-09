#pragma once

#include <gtk/gtk.h>

#define TREE_TYPE_WINDOW (tree_window_get_type())
G_DECLARE_FINAL_TYPE(TreeWindow, tree_window, TREE, WINDOW, GtkApplicationWindow)

TreeWindow* tree_window_new(GtkApplication* app, GListModel* persons, gint64 root_id);
