// @flags /O2 /GL- /GX
// Havok (third-party physics library): creates a box query volume on the heap from its description.
#include "havok_bounds_volume.h"
#include "havok_box_volume_factory.h"

// Creates and returns a box query volume on the heap from its description. It skips the
// description's properties. This is the create operation of g_havok_box_volume_type.
// @retail 0x3122b0
c_contact_query_bounds_volume *__cdecl havok_box_volume_create(c_contact_query_bounds_info const *info)
{
	return new c_contact_query_bounds_volume(info);
}
