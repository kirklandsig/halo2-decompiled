// @flags /O2 /GL-
// The shape reference descriptor links its eight-byte description to the
// base shape descriptor.

#include "havok_tree_shape.h"
#include "havok_type_descriptor.h"

struct s_havok_shape_base_type;
extern s_havok_shape_base_type g_havok_shape_base_type;

struct s_havok_shape_reference_type
{
    c_havok_type_descriptor fields;
};

s_havok_shape_reference_type g_havok_shape_reference_type = {
    c_havok_type_descriptor(0, (long)&g_havok_shape_base_type, 0, 8, 0, 0, 0, 0)
};

// @retail 0x2fc520
void *c_shape_reference::v3()
{
    return &g_havok_shape_reference_type;
}
