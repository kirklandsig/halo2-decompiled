// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include "contact_rule_filter.h"

extern descriptor_callback const g_413090[6];

struct object_48039c
{
	registered_descriptor fields;
};

object_48039c g_48039c = { g_413090 };

// @retail 0x2fbac0
void *c_1c2d40::v3()
{
    return &g_48039c;
}
