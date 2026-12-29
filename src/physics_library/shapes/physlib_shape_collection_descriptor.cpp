// @flags /O2 /GL-
// The type descriptor of shape collections. A collection is a shape made of child shapes, each found by a key.
// The descriptor (physlib_type_descriptor.h) links the type to its parent, the base type of all shapes.
// A shape list has its own descriptor with this one as its parent.

#include "collision_instance_markers.h"
#include "physlib_type_descriptor.h"
#include "physlib_shape_collection_descriptor.h"
#include "physlib_shape_user_value.h"
#include "physlib_shape_descriptions.h"

// A struct of its own, so that the header can name the object without the class of descriptors.
struct s_physlib_shape_collection_descriptor
{
    c_physlib_type_descriptor fields;
};

// A collection adds nothing to s_physlib_shape_description, the record from which a shape is created.
// The zeros mean, in their order, no name, no callbacks, and no items and no members of its own.
s_physlib_shape_collection_descriptor g_physlib_shape_collection_type = {
    c_physlib_type_descriptor(0, (long)&g_physlib_shape_base_type, 0,
        (long)sizeof(s_physlib_shape_description), 0, 0, 0, 0)
};

// Gives the type descriptor of shape collections.
// @retail 0x2fbb30
void *c_physlib_shape_collection_base::get_type_descriptor()
{
    return &g_physlib_shape_collection_type;
}
