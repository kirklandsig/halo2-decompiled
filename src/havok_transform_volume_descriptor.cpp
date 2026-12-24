// @flags /O2 /GL-
// The transform query volume shares the placed shape's 96-byte description.
// Its type descriptor supplies the callbacks that create a volume and read or apply its settings.
#include "descriptor_callbacks.h"
#include "havok_transform_query_volume.h"

extern descriptor_callback const g_havok_transform_volume_callback_table[6];
struct s_havok_object_class_descriptor;
extern s_havok_object_class_descriptor g_havok_placed_shape_type;

struct s_havok_transform_volume_descriptor
{
	c_havok_type_descriptor fields;
};

s_havok_transform_volume_descriptor g_havok_transform_volume_type = {
	c_havok_type_descriptor(0, (long)&g_havok_placed_shape_type, g_havok_transform_volume_callback_table, 0x60, 0, 0, 0, 0)
};

// @retail 0x30b610
void *c_contact_query_transform_volume::v3()
{
    return &g_havok_transform_volume_type;
}
