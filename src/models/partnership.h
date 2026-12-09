#pragma once

#include <glib.h>

typedef struct {
    gint64 partner_id;
    char* start_date; // ISO 8601
    char* end_date;   // ISO 8601
} Partnership;
