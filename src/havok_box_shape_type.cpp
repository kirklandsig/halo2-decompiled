// @flags /O2 /GL-
// Havok (third-party physics library): the type descriptor of the box shape, and the shape's access to it.
#include "descriptor_callbacks.h"
#include "box_shape.h"

extern descriptor_callback const g_havok_box_shape_callback_table[6];
struct s_havok_rounded_shape_type;
extern s_havok_rounded_shape_type g_havok_rounded_shape_type;

struct s_havok_box_shape_type
{
	c_havok_type_descriptor fields;
};

// The type has no name here. It is derived from the type of the shapes with a radius, and 0x20 is the size of
// its description: the user value, the radius and the half extents.
s_havok_box_shape_type g_havok_box_shape_type = {
	c_havok_type_descriptor(0, (long)&g_havok_rounded_shape_type, g_havok_box_shape_callback_table, 0x20, 0, 0, 0, 0)
};

// Returns the type descriptor of the shape.
// @retail 0x2fe260
void *c_box_shape::v3()
{
    return &g_havok_box_shape_type;
}
