// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include "contact_volume_30bb50.h"

extern descriptor_callback const g_4137f4[6];

struct object_4805b8
{
	registered_descriptor fields;
};

object_4805b8 g_4805b8 = { g_4137f4 };

// @retail 0x30b610
void *c_contact_query_transform_volume::v3()
{
    return &g_4805b8;
}
