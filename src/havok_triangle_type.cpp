// @flags /O2 /GL-
// All triangle shapes share a type descriptor derived from the type for shapes with a radius.
// Its callbacks create triangles from 64-byte descriptions and export them in the same format.
#include "descriptor_callbacks.h"
#include "triangle_shape.h"

extern descriptor_callback const g_havok_triangle_callback_table[6];
struct s_havok_rounded_shape_type;
extern s_havok_rounded_shape_type g_havok_rounded_shape_type;

struct s_havok_triangle_type
{
	c_havok_type_descriptor fields;
};

s_havok_triangle_type g_havok_triangle_type = {
	c_havok_type_descriptor(0, (long)&g_havok_rounded_shape_type, g_havok_triangle_callback_table, 0x40, 0, 0, 0, 0)
};

// @retail 0x2fca70
void *c_triangle_shape::v3()
{
    return &g_havok_triangle_type;
}
