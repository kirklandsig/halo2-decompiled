// @flags /O2 /GL-
// The physics library identifies shapes with a radius through a shared descriptor and its parent shape type.
#include "physlib_type_descriptor.h"
#include "physlib_rounded_shape_types.h"
#include "physlib_shape_user_value.h"
#include "physlib_shape_descriptions.h"

// A descriptor gives the size of the record from which such a shape is created. For a rounded shape that is
// the user value and the radius, four bytes each. For the parent it is the user value alone.
struct s_physlib_rounded_shape_type
{
    c_physlib_type_descriptor fields;
};

s_physlib_rounded_shape_type g_physlib_rounded_shape_type = {
    c_physlib_type_descriptor(0, (long)&g_physlib_rounded_shape_parent_type, 0,
        (long)sizeof(s_physlib_radius_description), 0, 0, 0, 0)
};

// Rounded shapes and multispheres share this parent between their descriptors and the base shape.
struct s_physlib_shape_base_type;
c_physlib_type_descriptor g_physlib_rounded_shape_parent_type(0, (long)&g_physlib_shape_base_type, 0,
    (long)sizeof(s_physlib_convex_description), 0, 0, 0, 0);

// @retail 0x2df1c0
s_physlib_rounded_shape_type *c_physlib_shape_descriptor_provider::physlib_radius_shape_get_type()
{
    return &g_physlib_rounded_shape_type;
}
