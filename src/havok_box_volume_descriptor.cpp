// @flags /O2 /GL-
// Havok (third-party physics library): the type descriptor of the box query volume, and the volume's access
// to it.
#include "descriptor_callbacks.h"
#include <stddef.h>
#include "havok_bounds_volume.h"

extern descriptor_callback const g_havok_box_volume_callback_table[6];
struct s_havok_volume_class;
extern s_havok_volume_class g_havok_query_volume_type;

// The members of the volume's description, which are its two corners. 12 is the type number of a vector.
static s_havok_type_member const bounds_members[] = {
	{ "min", 0, 12, 0, 0, offsetof(c_contact_query_bounds_info, lower) },
	{ "max", 0, 12, 0, 0, offsetof(c_contact_query_bounds_info, upper) }
};

struct s_havok_box_volume_class
{
	c_havok_type_descriptor fields;
};

// the type has no name here and is derived from the type of all query volumes
s_havok_box_volume_class g_havok_box_volume_type = {
	c_havok_type_descriptor(0, (long)&g_havok_query_volume_type, g_havok_box_volume_callback_table, sizeof(c_contact_query_bounds_info), 0, 0, (long)bounds_members, 2)
};

// Returns the type descriptor of the volume.
// @retail 0x3122a0
void *c_contact_query_bounds_volume::v3()
{
    return &g_havok_box_volume_type;
}
