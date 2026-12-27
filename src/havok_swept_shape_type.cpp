// @flags /O2 /GL-
// Swept shapes share a type descriptor derived from the rounded shape descriptor.
#include "descriptor_callbacks.h"
#include "havok_swept_shape.h"
#include "havok_rounded_shape_types.h"

extern descriptor_callback const g_havok_swept_shape_callback_table[k_havok_descriptor_callback_count];

struct s_havok_swept_shape_type
{
	c_havok_type_descriptor fields;
};

s_havok_swept_shape_type g_havok_swept_shape_type = {
	c_havok_type_descriptor(0, (long)&g_havok_rounded_shape_type, g_havok_swept_shape_callback_table,
		(long)sizeof(s_havok_swept_shape_description), 0, 0, 0, 0)
};

// Returns the shared type descriptor for swept shapes.
// Its description_size field gives the size of the settings used to create a swept shape.
// @retail 0x2dc140
void *c_havok_swept_shape::get_type_descriptor()
{
	return &g_havok_swept_shape_type;
}
