// @flags /O2 /GL-
// Havok's shared allocator uses a caller-supplied buffer for the initial scratch stack.
#include "game_havok_memory.h"

/* havok_set_memory_allocator installs this allocator. The build settings let
   physics_model_build_group_shape read it ahead of pointer stores, as in the original code. */
class c_havok_block_release_view;
c_havok_block_release_view *g_havok_memory_allocator;

// @retail 0x2d6fc0
void c_havok_abstract_allocator::havok_allocator_set_stack_buffer(void *buffer, long size)
{
	scratch_stack_state[0] = (long)buffer;
	scratch_stack_state[1] = size;
}
