// @flags /O2 /GL-
// Swept shapes share a type descriptor derived from the rounded shape descriptor.
#include "descriptor_callbacks.h"
#include "havok_swept_shape.h"
#include "havok_rounded_shape_types.h"

extern descriptor_callback const g_havok_swept_shape_callback_table[6];

struct s_havok_swept_shape_type
{
	c_havok_type_descriptor fields;
};

s_havok_swept_shape_type g_havok_swept_shape_type = {
	c_havok_type_descriptor(0, (long)&g_havok_rounded_shape_type, g_havok_swept_shape_callback_table,
		(long)sizeof(s_havok_swept_shape_description), 0, 0, 0, 0)
};

// Returns the descriptor above, whose size is that of the settings a swept shape is made from.
// @retail 0x2dc140
void *c_havok_swept_shape::get_type_descriptor()
{
    return &g_havok_swept_shape_type;
}
