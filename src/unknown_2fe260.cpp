// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include "box_shape.h"

extern descriptor_callback const g_413428[6];
struct object_4802a8;
extern object_4802a8 g_4802a8;

struct object_480554
{
	eight_values_2d96c0 fields;
};

object_480554 g_480554 = {
	eight_values_2d96c0(0, (long)&g_4802a8, g_413428, 0x20, 0, 0, 0, 0) // verified at 0x378ff0
};

// @retail 0x2fe260
void *c_box_shape::v3()
{
    return &g_480554;
}
