// @flags /O2 /GL-
// The shape reference descriptor links its eight-byte description to the
// base shape descriptor.

#include "havok_tree_shape.h"
#include "havok_type_descriptor.h"
#include "havok_shape_reference_descriptor.h"
#include "havok_shape_user_value.h"

struct s_havok_shape_reference_type
{
    c_havok_type_descriptor fields;
};

s_havok_shape_reference_type g_havok_shape_reference_type = {
    c_havok_type_descriptor(0, (long)&g_havok_shape_base_type, 0, 8, 0, 0, 0, 0)
};

// @retail 0x2fc520
void *c_shape_reference::get_type_descriptor()
{
    return &g_havok_shape_reference_type;
}
