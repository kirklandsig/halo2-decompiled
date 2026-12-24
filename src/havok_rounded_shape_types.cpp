// @flags /O2 /GL-
// Havok identifies shapes with a radius through a shared descriptor and its parent shape type.
#include "havok_type_descriptor.h"

extern c_havok_type_descriptor g_havok_rounded_shape_parent_type;

struct s_havok_rounded_shape_type
{
    c_havok_type_descriptor fields;
};

s_havok_rounded_shape_type g_havok_rounded_shape_type = {
    c_havok_type_descriptor(0, (long)&g_havok_rounded_shape_parent_type, 0, 8, 0, 0, 0, 0)
};

// Rounded shapes and multispheres share this parent between their descriptors and the base shape.
struct s_havok_shape_base_type;
extern s_havok_shape_base_type g_havok_shape_base_type;
c_havok_type_descriptor g_havok_rounded_shape_parent_type(0, (long)&g_havok_shape_base_type, 0, 4, 0, 0, 0, 0);

struct c_havok_shape_descriptor_provider
{
    s_havok_rounded_shape_type *havok_radius_shape_get_type();
};

// @retail 0x2df1c0
s_havok_rounded_shape_type *c_havok_shape_descriptor_provider::havok_radius_shape_get_type()
{
    return &g_havok_rounded_shape_type;
}
