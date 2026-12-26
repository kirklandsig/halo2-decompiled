// @flags /O2 /GL-
// The base collection descriptor links collections to the base shape type.
// A shape list has its own descriptor with this one as its parent.

#include "collision_instance_markers.h"
#include "havok_type_descriptor.h"
#include "havok_shape_collection_descriptor.h"
#include "havok_shape_user_value.h"
#include "havok_sweep_settings.h"

// A collection adds no fields to the record from which a shape is created.
struct s_havok_shape_collection_descriptor
{
    c_havok_type_descriptor fields;
};

s_havok_shape_collection_descriptor g_havok_shape_collection_type = {
    c_havok_type_descriptor(0, (long)&g_havok_shape_base_type, 0,
        (long)sizeof(s_havok_shape_description), 0, 0, 0, 0)
};

// @retail 0x2fbb30
void *c_havok_shape_collection_base::get_type_descriptor()
{
    return &g_havok_shape_collection_type;
}
