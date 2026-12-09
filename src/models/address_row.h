#pragma once

#include <gtk/gtk.h>

typedef struct {
    GtkWidget *row;
    GtkWidget *main;
    GtkWidget *street;
    GtkWidget *house_number;
    GtkWidget *supplement;
    GtkWidget *postal_code;
    GtkWidget *city;
    GtkWidget *country;
} AddressRow;
