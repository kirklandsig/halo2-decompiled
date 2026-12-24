// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "havok_type_descriptor.h"

extern descriptor_callback const g_havok_sphere_callback_table[6];
struct s_havok_rounded_shape_type;
extern s_havok_rounded_shape_type g_havok_rounded_shape_type;

struct s_havok_sphere_type
{
    c_havok_type_descriptor fields;
};

s_havok_sphere_type g_havok_sphere_type = {
    c_havok_type_descriptor(0, (long)&g_havok_rounded_shape_type, g_havok_sphere_callback_table, 8, 0, 0, 0, 0) // verified at 0x378cf0
};

struct c_havok_sphere_type_source
{
    s_havok_sphere_type *havok_sphere_get_type();
};

// Returns the type descriptor of sphere shapes.
// @retail 0x2df3f0
s_havok_sphere_type *c_havok_sphere_type_source::havok_sphere_get_type()
{
    return &g_havok_sphere_type;
}
