#pragma once

#include <glib.h>

typedef struct {
    GArray *nodes;
    GArray *lines;
    double width;
    double height;
} FamilyTree;
