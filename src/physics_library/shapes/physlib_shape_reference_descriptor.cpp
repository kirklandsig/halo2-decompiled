// @flags /O2 /GL-
// The type descriptor of c_shape_reference, the base of c_physlib_tree_shape.
// It links that type to its parent, the base type of all shapes. Its eight-byte description holds the user value
// and the child collection that the shape retains. A tree shape's description adds the tree code.

#include "physlib_tree_shape.h"
#include "physlib_type_descriptor.h"
#include "physlib_shape_reference_descriptor.h"
#include "physlib_shape_user_value.h"
#include "physlib_shape_descriptions.h"

// A struct of its own, so that the header can name the object without the class of descriptors.
struct s_physlib_shape_reference_type
{
    c_physlib_type_descriptor fields;
};

// The zeros mean, in their order, no name, no callbacks, and no items and no members of its own.
s_physlib_shape_reference_type g_physlib_shape_reference_type = {
    c_physlib_type_descriptor(0, (long)&g_physlib_shape_base_type, 0,
        (long)sizeof(s_physlib_shape_reference_description), 0, 0, 0, 0)
};

// @retail 0x2fc520
void *c_shape_reference::get_type_descriptor()
{
    return &g_physlib_shape_reference_type;
}
