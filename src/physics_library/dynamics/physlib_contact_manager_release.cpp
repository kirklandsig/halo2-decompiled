// @flags /O2 /GL-
// Freeing the memory of a contact manager.
#include "physlib_reference_base.h"
#include "physlib_referenced_objects.h"

// Gives the block back to the allocator, with the size that the object keeps and the same tag used for allocation.
// @retail 0x318950
void __cdecl physlib_contact_manager_free(c_physlib_reference_base *object)
{
	g_physlib_block_allocator->release_block(object, object->size_and_flags, k_physlib_contact_manager_memory_class);
}
