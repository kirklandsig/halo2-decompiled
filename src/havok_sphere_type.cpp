// @flags /O2 /GL-
// The sphere inherits its entire eight-byte description from the rounded shape base.
// The callback table creates spheres, reads their descriptions and writes only the user value.
#include "havok_type_descriptor.h"
#include "havok_rounded_shape_types.h"

extern descriptor_callback const g_havok_sphere_callback_table[k_havok_descriptor_callback_count];

struct s_havok_sphere_type
{
    c_havok_type_descriptor fields;
};

s_havok_sphere_type g_havok_sphere_type = {
    c_havok_type_descriptor(0, (long)&g_havok_rounded_shape_type, g_havok_sphere_callback_table, 8, 0, 0, 0, 0)
};

struct c_havok_sphere_type_source
{
    s_havok_sphere_type *havok_sphere_get_type();
};

// @retail 0x2df3f0
s_havok_sphere_type *c_havok_sphere_type_source::havok_sphere_get_type()
{
    return &g_havok_sphere_type;
}
