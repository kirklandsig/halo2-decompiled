// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include "child_shape_2dbfc0.h"

extern descriptor_callback const g_havok_swept_shape_callback_table[6];
struct s_havok_rounded_shape_type;
extern s_havok_rounded_shape_type g_havok_rounded_shape_type;

struct s_havok_swept_shape_type
{
	c_havok_type_descriptor fields;
};

s_havok_swept_shape_type g_havok_swept_shape_type = {
	c_havok_type_descriptor(0, (long)&g_havok_rounded_shape_type, g_havok_swept_shape_callback_table, 0x14, 0, 0, 0, 0) // verified at 0x378bc0
};

// @retail 0x2dc140
void *c_havok_swept_shape::v3()
{
    return &g_havok_swept_shape_type;
}
