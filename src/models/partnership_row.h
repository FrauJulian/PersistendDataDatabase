#pragma once

#include <gtk/gtk.h>

typedef struct {
    GtkWidget* row;
    GtkWidget* partner;
    GtkWidget* start_date;
    GtkWidget* end_date;
} PartnershipRow;
