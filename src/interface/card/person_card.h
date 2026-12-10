#pragma once

#include <gtk/gtk.h>
#include "../../models/person.h"

GtkWidget* person_card_new(const Person* person, gboolean is_root);
