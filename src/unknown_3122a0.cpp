// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include <stddef.h>
#include "contact_query_bounds_30b480.h"

extern descriptor_callback const g_4144c4[6];
struct object_480af0;
extern object_480af0 g_480af0;

static s_2d95e0_entry const bounds_members[] = {
	{ "min", 0, 12, 0, 0, offsetof(c_contact_query_bounds_info, lower) },
	{ "max", 0, 12, 0, 0, offsetof(c_contact_query_bounds_info, upper) }
};

struct object_480630
{
	eight_values_2d96c0 fields;
};

object_480630 g_480630 = {
	// the parent verified at 0x379150
	eight_values_2d96c0(0, (long)&g_480af0, g_4144c4, sizeof(c_contact_query_bounds_info), 0, 0, (long)bounds_members, 2)
};

// @retail 0x3122a0
void *c_contact_query_bounds_volume::v3()
{
    return &g_480630;
}
