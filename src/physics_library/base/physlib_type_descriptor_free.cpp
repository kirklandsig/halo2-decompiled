// @flags /O2 /GL-
// Returns the memory of a type descriptor to the allocator if its construction fails.
// It does the work of the operator delete that PHYSLIB_REFERENCED_NEW (physlib_referenced_objects.h) gives the
// class. No file calls it by name.
#include "physlib_type_descriptor.h"
#include "physics_allocator.h"

// Gives the block back with the size in bytes that the object keeps and the tag that says what the memory is for.
// @retail 0x2da050
void __cdecl physlib_type_descriptor_free_block(s_physlib_block_header *object)
{
	physlib_allocator()->release(object, object->allocation_size, k_physlib_type_descriptor_tag);
}
