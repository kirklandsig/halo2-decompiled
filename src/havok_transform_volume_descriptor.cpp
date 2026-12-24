// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include "contact_volume_30bb50.h"

extern descriptor_callback const g_4137f4[6];
struct s_havok_object_class_descriptor;
extern s_havok_object_class_descriptor g_480b18;

struct s_havok_transform_volume_descriptor
{
	c_havok_type_descriptor fields;
};

s_havok_transform_volume_descriptor g_4805b8 = {
	c_havok_type_descriptor(0, (long)&g_480b18, g_4137f4, 0x60, 0, 0, 0, 0) // verified at 0x3790a0
};

// @retail 0x30b610
void *c_contact_query_transform_volume::v3()
{
    return &g_4805b8;
}
