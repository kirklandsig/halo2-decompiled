// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "eight_values_2d96c0.h"

extern descriptor_callback const g_4124d0[6];
struct s_havok_rounded_shape_type;
extern s_havok_rounded_shape_type g_4802a8;

struct s_havok_capsule_type
{
    c_havok_type_descriptor fields;
};

s_havok_capsule_type g_480320 = {
    c_havok_type_descriptor(0, (long)&g_4802a8, g_4124d0, 0x30, 0, 0, 0, 0) // verified at 0x378cb0
};

struct c_havok_capsule_type_source
{
    s_havok_capsule_type *havok_capsule_get_type();
};

// Returns the type descriptor of capsule shapes.
// @retail 0x2df310
s_havok_capsule_type *c_havok_capsule_type_source::havok_capsule_get_type()
{
    return &g_480320;
}
