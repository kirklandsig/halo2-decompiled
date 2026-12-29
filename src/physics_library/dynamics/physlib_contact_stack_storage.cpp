// @flags /O2 /GL- /GX
// The array in which a contact search collects its contacts, 48 bytes each. It starts on the allocator's stack, a
// region for short use where blocks are given back in reverse order. It can grow into a separate block while it still
// holds the stack allocation.
#include "physlib_contact_stack_storage.h"

// Takes size bytes from the allocator's stack. Requests that exceed the free stack space go to the allocator's
// overflow handler in slot 9.
inline void *physlib_contact_stack_allocate(long size)
{
	c_physlib_memory_allocator *memory = g_physlib_block_allocator;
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
s_physlib_stack_contact_array::s_physlib_stack_contact_array(long capacity)
{
	void *block = physlib_contact_stack_allocate(
		(capacity * sizeof(s_physlib_contact_buffer_entry) + k_physlib_stack_alignment_mask) &
		~k_physlib_stack_alignment_mask);
	capacity_and_flags = capacity | k_physlib_array_unowned_flag;
	stack_capacity = capacity;
	data = (s_physlib_contact_buffer_entry *)block;
	stack_block = (s_physlib_contact_buffer_entry *)block;
}

// Gives the stack block back. The base destructor then releases the separate block, if the array has grown into one.
// @retail 0x317100
s_physlib_stack_contact_array::~s_physlib_stack_contact_array()
{
	g_physlib_block_allocator->release_stack(stack_block,
		(stack_capacity * sizeof(s_physlib_contact_buffer_entry) + k_physlib_stack_alignment_mask) &
		~k_physlib_stack_alignment_mask);
}
