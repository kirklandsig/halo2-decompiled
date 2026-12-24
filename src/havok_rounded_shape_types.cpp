// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "havok_type_descriptor.h"

extern c_havok_type_descriptor g_havok_rounded_shape_parent_type;

struct s_havok_rounded_shape_type
{
    c_havok_type_descriptor fields;
};

s_havok_rounded_shape_type g_havok_rounded_shape_type = {
    c_havok_type_descriptor(0, (long)&g_havok_rounded_shape_parent_type, 0, 8, 0, 0, 0, 0) // verified at 0x378c20
};
// its parent, which only other descriptors name; verified at 0x378c50
struct s_havok_shape_base_type;
extern s_havok_shape_base_type g_havok_shape_base_type;
c_havok_type_descriptor g_havok_rounded_shape_parent_type(0, (long)&g_havok_shape_base_type, 0, 4, 0, 0, 0, 0);

struct c_havok_shape_descriptor_provider
{
    s_havok_rounded_shape_type *havok_radius_shape_get_type();
};

// Returns the type descriptor of shapes with a radius.
// @retail 0x2df1c0
s_havok_rounded_shape_type *c_havok_shape_descriptor_provider::havok_radius_shape_get_type()
{
    return &g_havok_rounded_shape_type;
}
