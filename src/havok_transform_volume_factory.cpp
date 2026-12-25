// @flags /O2 /GL- /GX
// The type descriptor uses this factory to create a query volume from a shape and its transform.
#include "havok_transform_query_volume.h"
#include "havok_transform_volume_factory.h"

// @retail 0x30b640
c_contact_query_transform_volume *__cdecl havok_transform_volume_create(c_contact_query_transform_info const *info)
{
	return new c_contact_query_transform_volume(info);
}
