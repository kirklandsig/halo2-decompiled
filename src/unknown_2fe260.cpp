// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include "box_shape.h"

extern descriptor_callback const g_413428[6];

struct object_480554
{
	registered_descriptor fields;
};

object_480554 g_480554 = { g_413428 };

// @retail 0x2fe260
void *c_box_shape::v3()
{
    return &g_480554;
}
