// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include "rigid_body_311ba0.h"

extern descriptor_callback const g_414108[6];

struct object_480608
{
	registered_descriptor fields;
};

object_480608 g_480608 = { g_414108 };

// @retail 0x3112d0
void *c_311ba0::v3()
{
    return &g_480608;
}
