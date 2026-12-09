#pragma once

#include "person.h"
#include "grouping_state.h"

typedef struct {
    const Person *person;
    int generation;
    double x;
    double y;
    double order_hint;
    GroupingState grouping;
} PlacedPerson;
