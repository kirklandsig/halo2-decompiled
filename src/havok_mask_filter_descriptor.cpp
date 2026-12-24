// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include "contact_rule_filter.h"

extern descriptor_callback const g_413090[6];
struct object_48057c;
extern object_48057c g_48057c;

struct object_48039c
{
	eight_values_2d96c0 fields;
};

object_48039c g_48039c = {
	eight_values_2d96c0(0, (long)&g_48057c, g_413090, 0x84, 0, 0, 0, 0) // verified at 0x378d60
};

// @retail 0x2fbac0
void *c_1c2d40::v3()
{
    return &g_48039c;
}
