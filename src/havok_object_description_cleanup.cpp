// @flags /O2 /GL-
// Physics descriptions and transform query volumes release their storage here.
#include "havok_transform_query_volume.h"
#include "havok_object_description_cleanup.h"

// The description frees the property array only if it owns the storage. The array fields stay unchanged.
// @retail 0x30b6f0
void __cdecl havok_description_release_properties(s_havok_body_property_storage *description)
{
	description->havok_body_properties_release();
}

// The observed volume base notifies listeners, then frees the storage each of its two arrays owns.
// @retail 0x30b700 destructor c_havok_transform_volume_base
