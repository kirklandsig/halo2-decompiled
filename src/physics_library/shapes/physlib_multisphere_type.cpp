// @flags /O2 /GL-
// Defines the type descriptor of a multisphere, one shape made of up to eight spheres, and the method that returns
// it. The class c_sphere_set_shape and some comments call the same shape a sphere set.
// The descriptor tells the physics library how to create and export the shape. It identifies the sphere array in
// the shape's creation data, the record s_physlib_multisphere_description in physlib_multisphere_vector_copy.cpp.

#include "descriptor_callbacks.h"
#include "sphere_set_shape.h"
#include "physlib_rounded_shape_types.h"

enum
{
	k_multisphere_description_size = 0x10, // the user value and the three words of the array header
	k_multisphere_spheres_offset = 4,
	k_multisphere_member_count = 1
};

extern descriptor_callback const g_physlib_multisphere_callback_table[k_physlib_descriptor_callback_count];

// The spheres array header follows the user value in the creation data. Each vector holds a sphere
// center followed by its radius. The two zeros stand for type_info and flags, which this member leaves unset.
static s_physlib_type_member const sphere_members[k_multisphere_member_count] =
{
	{ "spheres", 0, _physlib_type_member_array, _physlib_type_member_vector, 0, k_multisphere_spheres_offset }
};

struct s_physlib_multisphere_type
{
	c_physlib_type_descriptor fields;
};

// The descriptor shared by all sphere sets. The first zero means that the type has no name.
// The other two mean that it declares no items. Its only member is the sphere array.
s_physlib_multisphere_type g_physlib_multisphere_type =
{
	c_physlib_type_descriptor(0, (long)&g_physlib_rounded_shape_parent_type, g_physlib_multisphere_callback_table,
		k_multisphere_description_size, 0, 0, (long)sphere_members, k_multisphere_member_count)
};

// Return the type descriptor shared by all sphere sets.
// @retail 0x2fc540
void *c_sphere_set_shape::get_type_descriptor()
{
	return &g_physlib_multisphere_type;
}
