// @flags /O2 /GL-
// Frees the memory of the listener that slows bodies down on contacts (c_physlib_contact_speed_limiter).
#include "physics_allocator.h"
#include "physlib_contact_listener_free.h"

// Returns the block with the same size and tag as the speed limiter's operator delete.
// @retail 0x2da9d0
void __cdecl physlib_contact_listener_free_block(s_physlib_block_header *object)
{
	physlib_allocator()->release(object, object->allocation_size, k_physlib_contact_listener_allocation_tag);
}
