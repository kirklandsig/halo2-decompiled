// @flags /O2 /GL-
// Havok (third-party physics library): freeing the memory of the listener that slows bodies down on contacts
// (c_havok_contact_speed_limiter).
#include "physics_allocator.h"
#include "havok_contact_listener_free.h"

// Gives the block back to the allocator, with the size that the object keeps and the listener's usage tag.
// @retail 0x2da9d0
void __cdecl havok_contact_listener_free_block(s_havok_block_header *object)
{
	havok_allocator()->release(object, object->allocation_size, k_havok_contact_listener_allocation_tag);
}
