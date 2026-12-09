#pragma once

#include <glib.h>

typedef struct {
    gint64 id;
    char* street;
    char* house_number;
    char* address_supplement;
    char* postal_code;
    char* city;
    char* country_code; // ISO 3166-1 alpha-2
} Address;

Address* address_new();
void address_free(Address* address);

G_DEFINE_AUTOPTR_CLEANUP_FUNC(Address, address_free)
