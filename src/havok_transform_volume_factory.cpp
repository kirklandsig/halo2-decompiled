// @flags /O2 /GL- /GX
// Havok (third-party physics library): creates a transform contact-query
// volume from its description.
#include "havok_transform_query_volume.h"

// Allocates and constructs a transform contact query volume from the supplied settings.
// @retail 0x30b640
c_contact_query_transform_volume *__cdecl havok_transform_volume_create(c_contact_query_transform_info const *info)
{
	return new c_contact_query_transform_volume(info);
}
