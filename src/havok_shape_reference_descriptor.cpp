// @flags /O2 /GL-
// The type descriptor of c_shape_reference, the base of c_havok_tree_shape.
// It links that type to its parent, the base type of all shapes. The description of the type, the record from
// which a shape is created, holds the user value and the child collection that the shape retains.

#include "havok_tree_shape.h"
#include "havok_type_descriptor.h"
#include "havok_shape_reference_descriptor.h"
#include "havok_shape_user_value.h"
#include "havok_shape_descriptions.h"

// A struct of its own, so that the header can name the object without the class of descriptors.
struct s_havok_shape_reference_type
{
    c_havok_type_descriptor fields;
};

// The zeros mean, in their order, no name, no callbacks, and no items and no members of its own.
s_havok_shape_reference_type g_havok_shape_reference_type = {
    c_havok_type_descriptor(0, (long)&g_havok_shape_base_type, 0,
        (long)sizeof(s_havok_shape_reference_description), 0, 0, 0, 0)
};

// Gives the type descriptor of c_shape_reference.
// @retail 0x2fc520
void *c_shape_reference::get_type_descriptor()
{
    return &g_havok_shape_reference_type;
}
