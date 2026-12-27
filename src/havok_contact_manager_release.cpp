// @flags /O2 /GL-
// Havok (third-party physics library): freeing the memory of a contact manager.
#include "havok_reference_base.h"
#include "havok_referenced_objects.h"

// Gives the block back to the allocator, with the size that the object keeps and the same tag used for allocation.
// @retail 0x318950
void __cdecl havok_contact_manager_free(c_havok_reference_base *object)
{
	g_havok_block_allocator->release_block(object, object->size_and_flags, k_havok_contact_manager_memory_class);
}
