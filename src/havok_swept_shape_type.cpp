// @flags /O2 /GL-
// The type descriptor shared by all swept shapes. A swept shape wraps one child shape and adds the motion of its
// body to some collision queries.
// The descriptor gives the parent type, which is that of all shapes with a radius, the size of the settings from
// which a shape is created, and the callbacks.

#include "descriptor_callbacks.h"
#include "havok_swept_shape.h"
#include "havok_rounded_shape_types.h"

// The callbacks that create a shape and fill, read or apply its settings. The table stands in
// havok_class_descriptors.cpp.
extern descriptor_callback const g_havok_swept_shape_callback_table[k_havok_descriptor_callback_count];

struct s_havok_swept_shape_type
{
	c_havok_type_descriptor fields;
};

// The type has no name of its own, so the first value is zero. The last four are zero because its lists
// of items and members are empty.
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
