// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include "sphere_set_shape.h"

extern descriptor_callback const g_havok_multisphere_callback_table[6];
extern c_havok_type_descriptor g_havok_rounded_shape_parent_type;

// The creation info holds its array of centre/radius vectors at offset 4.
static s_havok_type_member const sphere_members[] = {
	{ "spheres", 0, 19, 12, 0, 4 }
};

struct s_havok_multisphere_type
{
	c_havok_type_descriptor fields;
};

s_havok_multisphere_type g_havok_multisphere_type = {
	// the parent verified at 0x378e40
	c_havok_type_descriptor(0, (long)&g_havok_rounded_shape_parent_type, g_havok_multisphere_callback_table, 0x10, 0, 0, (long)sphere_members, 1)
};

// @retail 0x2fc540
void *c_sphere_set_shape::v3()
{
    return &g_havok_multisphere_type;
}
