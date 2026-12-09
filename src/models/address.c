#include "address.h"

Address*
address_new() {
    return g_new0(Address, 1);
}

void
address_free(Address* address) {
    if (!address) {
        return;
    }
    g_free(address->street);
    g_free(address->house_number);
    g_free(address->address_supplement);
    g_free(address->postal_code);
    g_free(address->city);
    g_free(address->country_code);
    g_free(address);
}
