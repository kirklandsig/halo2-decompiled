// @flags /O2 /GL- /GX
// Creates a box query volume on the heap from its description.
#include "physlib_bounds_volume.h"
#include "physlib_box_volume_factory.h"

// Creates and returns a box query volume on the heap from its description. It skips the
// description's properties. This is the create operation of g_physlib_box_volume_type.
// @retail 0x3122b0
c_contact_query_bounds_volume *__cdecl physlib_box_volume_create(c_contact_query_bounds_info const *info)
{
	return new c_contact_query_bounds_volume(info);
}
