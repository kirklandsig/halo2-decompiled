// @flags /O2 /GL-
// The multisphere type descriptor identifies the sphere array in the shape's creation data.

#include "descriptor_callbacks.h"
#include "sphere_set_shape.h"

extern descriptor_callback const g_havok_multisphere_callback_table[6];
extern c_havok_type_descriptor g_havok_rounded_shape_parent_type;

// The array header starts at byte offset 4 in the creation data. Each vector holds a sphere centre
// followed by its radius.
static s_havok_type_member const sphere_members[] = {
	{ "spheres", 0, 19, 12, 0, 4 }
};

struct s_havok_multisphere_type
{
	c_havok_type_descriptor fields;
};

s_havok_multisphere_type g_havok_multisphere_type = {
	c_havok_type_descriptor(0, (long)&g_havok_rounded_shape_parent_type, g_havok_multisphere_callback_table, 0x10, 0, 0, (long)sphere_members, 1)
};

// All sphere sets share this descriptor.
// @retail 0x2fc540
void *c_sphere_set_shape::v3()
{
    return &g_havok_multisphere_type;
}
