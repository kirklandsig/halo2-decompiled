// @flags /O2 /GL-
// The box query volume exposes its two corners through a Havok type descriptor.
#include "descriptor_callbacks.h"
#include <stddef.h>
#include "havok_bounds_volume.h"
#include "havok_world_object_dispatch.h"

enum
{
	k_havok_type_callback_count = 6,
	_havok_type_member_vector = 12,
	k_havok_box_volume_member_count = 2
};

extern descriptor_callback const g_havok_box_volume_callback_table[k_havok_type_callback_count];

static s_havok_type_member const bounds_members[k_havok_box_volume_member_count] = {
	{ "min", 0, _havok_type_member_vector, 0, 0, offsetof(c_contact_query_bounds_info, lower) },
	{ "max", 0, _havok_type_member_vector, 0, 0, offsetof(c_contact_query_bounds_info, upper) }
};

struct s_havok_box_volume_class
{
	c_havok_type_descriptor fields;
};

// The descriptor has no type name and inherits the fields of the base query volume.
s_havok_box_volume_class g_havok_box_volume_type = {
	c_havok_type_descriptor(0, (long)&g_havok_query_volume_type, g_havok_box_volume_callback_table,
		sizeof(c_contact_query_bounds_info), 0, 0, (long)bounds_members, k_havok_box_volume_member_count)
};

// Returns the type descriptor of the volume.
// @retail 0x3122a0
void *c_contact_query_bounds_volume::get_type_descriptor()
{
	return &g_havok_box_volume_type;
}
