#pragma once

#include <glib.h>

typedef struct {
    GPtrArray *members;
    double order_hint;
    guint original_index;
} PartnerGroup;
