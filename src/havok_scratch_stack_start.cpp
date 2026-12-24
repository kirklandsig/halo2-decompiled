// @flags /O2 /GL-
#include "game_havok_memory.h"

/* Havok's memory instance; 0x2d6fe0 installs it. Defined in this /GL- library file: code built with
   link-time generation may read it ahead of pointer stores, as 0x1d5ec0 does. */
class c_allocator;
c_allocator *g_havok_memory_allocator;

// Sets the block and the size that the scratch stack of the allocator starts with.
// @retail 0x2d6fc0
void c_havok_abstract_allocator::havok_allocator_set_stack_buffer(void *buffer, long size)
{
	scratch_stack_state[0] = (long)buffer;
	scratch_stack_state[1] = size;
}
