#pragma once

#include <glib.h>
#include "placed_person.h"

typedef struct {
    PlacedPerson* mother;
    PlacedPerson* father;
    GPtrArray* children;
} Family;
