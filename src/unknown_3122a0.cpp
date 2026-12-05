// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include "contact_query_bounds_30b480.h"

extern descriptor_callback const g_4144c4[6];

struct object_480630
{
	registered_descriptor fields;
};

object_480630 g_480630 = { g_4144c4 };

// @retail 0x3122a0
void *c_contact_query_bounds_volume::v3()
{
    return &g_480630;
}
