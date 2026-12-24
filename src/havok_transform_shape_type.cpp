// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "havok_type_descriptor.h"

extern descriptor_callback const g_havok_transform_shape_callback_table[6];
struct s_havok_shape_base_type;
extern s_havok_shape_base_type g_havok_shape_base_type;

struct s_havok_transform_shape_type
{
    c_havok_type_descriptor fields;
};

s_havok_transform_shape_type g_havok_transform_shape_type = {
    c_havok_type_descriptor(0, (long)&g_havok_shape_base_type, g_havok_transform_shape_callback_table, 0x50, 0, 0, 0, 0) // verified at 0x378d20
};

struct c_havok_transform_type_source
{
    s_havok_transform_shape_type *havok_transform_shape_get_type();
};

// Returns the type descriptor of shapes that place a child by a transform.
// @retail 0x2df4b0
s_havok_transform_shape_type *c_havok_transform_type_source::havok_transform_shape_get_type()
{
    return &g_havok_transform_shape_type;
}
