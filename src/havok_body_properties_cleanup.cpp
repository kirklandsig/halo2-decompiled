// @flags /O2 /Gr
// Freeing the property list in the description of a physics object.
#include "base_definitions.h"
#include "havok_object_description_cleanup.h"
#include "globals.h"
#include "havok_referenced_objects.h"

#define k_havok_property_size 8

// Frees the array only when the description owns it.
// @retail 0x1c3d00
void s_havok_body_property_storage::havok_body_properties_release()
{
	dword capacity_and_flags = property_capacity_and_flags;
	if (!(capacity_and_flags & k_havok_array_unowned_flag))
	{
		c_havok_block_release_view *allocator = g_havok_memory_allocator;
		long property_block = (long)properties;
		allocator->release_block(property_block,
			(capacity_and_flags & k_havok_array_capacity_mask) * k_havok_property_size, k_havok_array_block_tag);
	}
}
