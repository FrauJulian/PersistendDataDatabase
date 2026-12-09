#pragma once

#include "grouping_state.h"
#include "person.h"

typedef struct {
    const Person* person;
    int generation;
    double x;
    double y;
    double order_hint;
    GroupingState grouping;
} PlacedPerson;
