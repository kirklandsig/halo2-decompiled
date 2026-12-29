// @flags /O2 /GL-
// The type descriptor of the transform query volume, a collision shape placed by a transform that keeps a list
// of the bodies whose bounds overlap its search box.
// The descriptor supplies the callbacks that create a volume and read or apply its settings.
// The volume shares the description of its parent type, the placed shape.

#include "descriptor_callbacks.h"
#include "havok_transform_query_volume.h"
#include "havok_world_object_descriptions.h"
#include "havok_class_descriptors.h"

// The table stands in havok_class_descriptors.cpp.
extern descriptor_callback const g_havok_transform_volume_callback_table[k_havok_descriptor_callback_count];

struct s_havok_transform_volume_descriptor
{
	c_havok_type_descriptor fields;
};

// The arguments are the name (none), the parent type, the callbacks and the size of a description in bytes.
// The last four are the declared items and the members, each a list with its count. Both lists are empty.
s_havok_transform_volume_descriptor g_havok_transform_volume_type = {
	c_havok_type_descriptor(0, (long)&g_havok_placed_shape_type, g_havok_transform_volume_callback_table,
		(long)sizeof(s_havok_placed_shape_description), 0, 0, 0, 0)
};

// Returns the type descriptor shared by all transform query volumes.
// @retail 0x30b610
void *c_contact_query_transform_volume::get_type_descriptor()
{
	return &g_havok_transform_volume_type;
}
