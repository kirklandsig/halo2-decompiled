// @flags /O2 /GL-
// The convex hull type descriptor links the hull's callbacks to the rounded shape type.

#include "descriptor_callbacks.h"
#include "convex_hull_shape.h"
#include "havok_rounded_shape_types.h"

enum
{
	k_convex_hull_callback_count = 6,
	k_convex_hull_description_size = 0x20
};

extern descriptor_callback const g_havok_convex_hull_callback_table[k_convex_hull_callback_count];

struct s_havok_convex_hull_type
{
	c_havok_type_descriptor fields;
};

s_havok_convex_hull_type g_havok_convex_hull_type = {
	c_havok_type_descriptor(0, (long)&g_havok_rounded_shape_type, g_havok_convex_hull_callback_table,
		k_convex_hull_description_size, 0, 0, 0, 0)
};

// @retail 0x2fd0a0
void *c_shape_array_members::get_type_descriptor()
{
	return &g_havok_convex_hull_type;
}
