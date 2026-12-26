// @flags /O2 /GL-
// Havok's shared allocator uses a caller-supplied buffer for the initial scratch stack.
// The scratch stack holds short-lived memory that is released in reverse order.
#include "game_havok_memory.h"

/* havok_set_memory_allocator installs the allocator shared by physics objects and the scratch stack. */
class c_havok_block_release_view;
c_havok_block_release_view *g_havok_memory_allocator;

// Sets the next free address and the number of free bytes. The two words for an overflow page keep their values.
// @retail 0x2d6fc0
void c_havok_abstract_allocator::havok_allocator_set_stack_buffer(void *buffer, long size)
{
	scratch_stack_state[k_havok_stack_cursor_index] = (long)buffer;
	scratch_stack_state[k_havok_stack_free_index] = size;
}
