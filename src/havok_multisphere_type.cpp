// @flags /O2 /GL-
// The multisphere type descriptor identifies the sphere array in the shape's creation data.

#include "descriptor_callbacks.h"
#include "sphere_set_shape.h"
#include "havok_rounded_shape_types.h"

enum
{
	k_multisphere_description_size = 0x10,
	k_multisphere_spheres_offset = 4,
	k_multisphere_member_count = 1
};

extern descriptor_callback const g_havok_multisphere_callback_table[k_havok_descriptor_callback_count];

// The spheres array header follows the user value in the creation data. Each vector holds a sphere
// centre followed by its radius.
static s_havok_type_member const sphere_members[k_multisphere_member_count] =
{
	{ "spheres", 0, _havok_type_member_array, _havok_type_member_vector, 0, k_multisphere_spheres_offset }
};

struct s_havok_multisphere_type
{
	c_havok_type_descriptor fields;
};

s_havok_multisphere_type g_havok_multisphere_type =
{
	c_havok_type_descriptor(0, (long)&g_havok_rounded_shape_parent_type, g_havok_multisphere_callback_table,
		k_multisphere_description_size, 0, 0, (long)sphere_members, k_multisphere_member_count)
};

// Return the type descriptor shared by all sphere sets.
// @retail 0x2fc540
void *c_sphere_set_shape::get_type_descriptor()
{
	return &g_havok_multisphere_type;
}
