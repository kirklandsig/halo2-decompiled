// @flags /O2 /GL-
// The shared type descriptor links transform shapes to the base shape type and supplies their callbacks.
// The description includes the child, placement and base user value. The apply callback updates only the user value.

#include "havok_type_descriptor.h"
#include "havok_shape_user_value.h"
#include "havok_tag_shape_queries.h"

extern descriptor_callback const g_havok_transform_shape_callback_table[6];

struct s_havok_transform_shape_type
{
    c_havok_type_descriptor fields;
};

s_havok_transform_shape_type g_havok_transform_shape_type = {
    c_havok_type_descriptor(0, (long)&g_havok_shape_base_type, g_havok_transform_shape_callback_table, 0x50, 0, 0, 0, 0)
};

// @retail 0x2df4b0
s_havok_transform_shape_type *c_havok_transform_type_source::havok_transform_shape_get_type()
{
    return &g_havok_transform_shape_type;
}
