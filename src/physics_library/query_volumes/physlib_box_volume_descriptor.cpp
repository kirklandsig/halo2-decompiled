// @flags /O2 /GL-
// The box query volume exposes its two corners through a type descriptor.
#include "descriptor_callbacks.h"
#include <stddef.h>
#include "physlib_bounds_volume.h"
#include "physlib_world_object_dispatch.h"

enum
{
	k_physlib_box_volume_member_count = 2
};

extern descriptor_callback const g_physlib_box_volume_callback_table[k_physlib_descriptor_callback_count];

static s_physlib_type_member const bounds_members[k_physlib_box_volume_member_count] = {
	{ "min", 0, _physlib_type_member_vector, 0, 0, offsetof(c_contact_query_bounds_info, bounds.minimum) },
	{ "max", 0, _physlib_type_member_vector, 0, 0, offsetof(c_contact_query_bounds_info, bounds.maximum) }
};

struct s_physlib_box_volume_class
{
	c_physlib_type_descriptor fields;
};

// The descriptor has no type name and inherits the fields of the base query volume.
s_physlib_box_volume_class g_physlib_box_volume_type = {
	c_physlib_type_descriptor(0, (long)&g_physlib_query_volume_type, g_physlib_box_volume_callback_table,
		sizeof(c_contact_query_bounds_info), 0, 0, (long)bounds_members, k_physlib_box_volume_member_count)
};

// Returns the type descriptor of the volume.
// @retail 0x3122a0
void *c_contact_query_bounds_volume::get_type_descriptor()
{
	return &g_physlib_box_volume_type;
}
