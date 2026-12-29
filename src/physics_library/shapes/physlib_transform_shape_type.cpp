// @flags /O2 /GL-
// The type descriptor shared by all transform shapes. A transform shape places another shape, its child, by a
// transform.
// The descriptor gives the parent type, the size of the description from which a shape is created, and the
// callbacks. The description holds the user value, the child and the transform. The callback that applies a
// description to an existing shape changes only the user value.

#include "physlib_type_descriptor.h"
#include "physlib_transform_type_get_description.h"
#include "physlib_shape_user_value.h"
#include "physlib_tag_shape_queries.h"

// The callbacks that create a shape and fill, read or apply a description. The table stands in
// physlib_class_descriptors.cpp.
extern descriptor_callback const g_physlib_transform_shape_callback_table[k_physlib_descriptor_callback_count];

struct s_physlib_transform_shape_type
{
	c_physlib_type_descriptor fields;
};

// The type has no name of its own, so the first value is zero. The last four are zero because its lists
// of items and members are empty.
s_physlib_transform_shape_type g_physlib_transform_shape_type = {
	c_physlib_type_descriptor(0, (long)&g_physlib_shape_base_type, g_physlib_transform_shape_callback_table,
		(long)sizeof(s_physlib_transform_shape_values), 0, 0, 0, 0)
};

// Returns a pointer to the type descriptor shared by all transform shapes.
// @retail 0x2df4b0
s_physlib_transform_shape_type *c_physlib_transform_type_source::physlib_transform_shape_get_type()
{
	return &g_physlib_transform_shape_type;
}
