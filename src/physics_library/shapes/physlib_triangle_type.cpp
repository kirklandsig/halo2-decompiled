// @flags /O2 /GL-
// All triangle shapes share a type descriptor derived from the type for shapes with a radius.
// Its callbacks create triangles from 64-byte descriptions and export them in the same format.
#include "descriptor_callbacks.h"
#include "triangle_shape.h"
#include "physlib_rounded_shape_types.h"

enum
{
	k_triangle_description_size = 0x40
};

extern descriptor_callback const g_physlib_triangle_callback_table[k_physlib_descriptor_callback_count];

struct s_physlib_triangle_type
{
	c_physlib_type_descriptor fields;
};

// The type has no name and declares no items or members of its own.
s_physlib_triangle_type g_physlib_triangle_type = {
	c_physlib_type_descriptor(0, (long)&g_physlib_rounded_shape_type, g_physlib_triangle_callback_table,
		k_triangle_description_size, 0, 0, 0, 0)
};

// Returns the type descriptor that all triangle shapes share.
// @retail 0x2fca70
void *c_triangle_shape::get_type_descriptor()
{
    return &g_physlib_triangle_type;
}
