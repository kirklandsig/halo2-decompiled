// @flags /O2 /GL- /GX
// The contact search starts with 48-byte entries on the allocator's stack.
// The array can grow into a separate block while it still holds the stack allocation.
#include "havok_contact_stack_storage.h"

// Requests that exceed the free stack space go to the allocator's overflow handler in slot 9.
inline void *havok_contact_stack_allocate(long size)
{
	c_havok_memory_allocator *memory = g_havok_block_allocator;
	long free = memory->stack_free;
	if (size > free)
	{
		return memory->allocate_stack_overflow(size);
	}
	char *block = memory->stack_cursor;
	memory->stack_cursor = block + size;
	memory->stack_free = free - size;
	return block;
}

// Allocates aligned stack storage and marks it unowned so the base destructor does not free it.
// The derived destructor has given the stack block back by then.
// @retail 0x317060
s_havok_stack_contact_array::s_havok_stack_contact_array(long capacity)
{
	void *block = havok_contact_stack_allocate(
		(capacity * sizeof(s_havok_contact_buffer_entry) + k_havok_stack_alignment_mask) &
		~k_havok_stack_alignment_mask);
	capacity_and_flags = capacity | k_havok_array_unowned_flag;
	stack_capacity = capacity;
	data = (s_havok_contact_buffer_entry *)block;
	stack_block = (s_havok_contact_buffer_entry *)block;
}

// The base destructor releases any replacement block after the stack block goes back.
// @retail 0x317100
s_havok_stack_contact_array::~s_havok_stack_contact_array()
{
	g_havok_block_allocator->release_stack(stack_block,
		(stack_capacity * sizeof(s_havok_contact_buffer_entry) + k_havok_stack_alignment_mask) &
		~k_havok_stack_alignment_mask);
}
