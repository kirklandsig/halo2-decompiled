// @flags /O2 /GL-
// The sphere type descriptor links spheres to their rounded shape base and supplies
// the callbacks for working with sphere descriptions.
#include "havok_type_descriptor.h"

extern descriptor_callback const g_havok_sphere_callback_table[6];
struct s_havok_rounded_shape_type;
extern s_havok_rounded_shape_type g_havok_rounded_shape_type;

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
