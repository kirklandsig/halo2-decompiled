// @flags /O2 /GL-
// Havok (third-party physics library): freeing the memory of the listener that slows bodies down on contacts
// (c_havok_contact_speed_limiter).
#include "physics_allocator.h"
#include "havok_contact_listener_free.h"

// The speed limiter's operator delete in the original. It returns the block to the allocator with the
// recorded size and the listener's usage tag. The compiler also calls it if construction fails.
// @retail 0x2da9d0
void __cdecl havok_contact_listener_free_block(s_havok_block_header *object)
{
	havok_allocator()->release(object, object->allocation_size, k_havok_contact_listener_allocation_tag);
}
