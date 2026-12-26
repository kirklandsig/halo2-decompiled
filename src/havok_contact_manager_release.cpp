// @flags /O2 /GL-
// Havok (third-party physics library): freeing the memory of a contact manager.
#include "havok_reference_base.h"

// Gives the block back to the allocator, with the size that the object keeps and the usage tag 0x1d.
// @retail 0x318950
void __cdecl havok_contact_manager_free(c_havok_reference_base *object)
{
	g_havok_block_allocator->release_block(object, object->size_and_flags, 0x1d);
}
