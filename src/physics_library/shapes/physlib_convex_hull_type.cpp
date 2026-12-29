// @flags /O2 /GL-
// Defines the type descriptor of a convex hull. The physics library uses a type descriptor to
// create objects from descriptions and to write objects back into descriptions. This one holds the
// hull's callbacks and the size of its description in bytes. Its parent is the rounded shape type.
// It has no name and declares no items or members of its own.

#include "descriptor_callbacks.h"
#include "convex_hull_shape.h"
#include "physlib_rounded_shape_types.h"

enum
{
	k_convex_hull_callback_count = 6,
	k_convex_hull_description_size = 0x20
};

extern descriptor_callback const g_physlib_convex_hull_callback_table[k_convex_hull_callback_count];

struct s_physlib_convex_hull_type
{
	c_physlib_type_descriptor fields;
};

s_physlib_convex_hull_type g_physlib_convex_hull_type = {
	c_physlib_type_descriptor(0, (long)&g_physlib_rounded_shape_type, g_physlib_convex_hull_callback_table,
		k_convex_hull_description_size, 0, 0, 0, 0)
};

// Returns the type descriptor of a convex hull. The heap-allocated hull forwards to this function.
// @retail 0x2fd0a0
void *c_model_hull_shape::get_type_descriptor()
{
	return &g_physlib_convex_hull_type;
}
