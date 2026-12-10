#pragma once

#include <gtk/gtk.h>

typedef struct {
    GtkWidget* row;
    GtkWidget* name;
    GtkWidget* start_date;
    GtkWidget* end_date;
} NamePeriodRow;
