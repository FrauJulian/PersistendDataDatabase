#pragma once

#include <glib.h>

typedef struct {
    GHashTable *persons_by_id;
    GHashTable *placed_by_id;
    GPtrArray *placed;
    GArray *couples;
    GPtrArray *families;
    int min_generation;
    int row_count;
} Graph;
