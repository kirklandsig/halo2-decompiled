// @flags /O2 /GL-
// Physics descriptions and transform query volumes release their storage here.
#include "havok_transform_query_volume.h"
#include "havok_object_description_cleanup.h"

// Frees the description's property array if it owns the storage. The array fields stay unchanged.
// @retail 0x30b6f0
void __cdecl havok_description_release_properties(s_havok_body_property_storage *description)
{
	description->havok_body_properties_release();
}

// Destroys the query volume base. The compiler generates this destructor from the class in
// havok_transform_query_volume.h. Such a volume is a placed shape that keeps a list of the bodies near it.
// The destructor notifies the destruction listeners, frees owned storage in the
// destruction and overlap listener arrays, and destroys its shape owner base.
// @retail 0x30b700 destructor c_havok_transform_volume_base
