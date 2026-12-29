// @flags /O2 /Gr
// Freeing the property list in the description of a physics object.
#include "base_definitions.h"
#include "physlib_object_description_cleanup.h"
#include "globals.h"
#include "physlib_referenced_objects.h"

#define k_physlib_property_size 8

// Frees the array only when the description owns it.
// @retail 0x1c3d00
void s_physlib_body_property_storage::physlib_body_properties_release()
{
	dword capacity_and_flags = property_capacity_and_flags;
	if (!(capacity_and_flags & k_physlib_array_unowned_flag))
	{
		c_physlib_block_release_view *allocator = g_physlib_memory_allocator;
		long property_block = (long)properties;
		allocator->release_block(property_block,
			(capacity_and_flags & k_physlib_array_capacity_mask) * k_physlib_property_size, k_physlib_array_block_tag);
	}
}
