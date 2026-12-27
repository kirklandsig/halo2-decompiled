// @flags /O2 /GL-
// The shared type descriptor links transform shapes to the base shape type and supplies their callbacks.
// The descriptor records the size of the creation record as 0x50 bytes.
// The description includes the child, placement and base user value. The apply callback updates only the user value.

#include "havok_type_descriptor.h"
#include "havok_transform_type_get_description.h"
#include "havok_shape_user_value.h"
#include "havok_tag_shape_queries.h"

extern descriptor_callback const g_havok_transform_shape_callback_table[k_havok_descriptor_callback_count];

struct s_havok_transform_shape_type
{
	c_havok_type_descriptor fields;
};

s_havok_transform_shape_type g_havok_transform_shape_type = {
	c_havok_type_descriptor(0, (long)&g_havok_shape_base_type, g_havok_transform_shape_callback_table,
		(long)sizeof(s_havok_transform_shape_values), 0, 0, 0, 0)
};

// Returns a pointer to the type descriptor shared by all transform shapes.
// @retail 0x2df4b0
s_havok_transform_shape_type *c_havok_transform_type_source::havok_transform_shape_get_type()
{
	return &g_havok_transform_shape_type;
}
