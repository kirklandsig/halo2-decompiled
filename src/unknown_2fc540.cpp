// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include "sphere_set_shape.h"

extern descriptor_callback const g_4131fc[6];
extern eight_values_2d96c0 g_4802d0;

// The creation info holds its array of centre/radius vectors at offset 4.
static s_2d95e0_entry const sphere_members[] = {
	{ "spheres", 0, 19, 12, 0, 4 }
};

struct object_48043c
{
	eight_values_2d96c0 fields;
};

object_48043c g_48043c = {
	// the parent verified at 0x378e40
	eight_values_2d96c0(0, (long)&g_4802d0, g_4131fc, 0x10, 0, 0, (long)sphere_members, 1)
};

// @retail 0x2fc540
void *c_sphere_set_shape::v3()
{
    return &g_48043c;
}
