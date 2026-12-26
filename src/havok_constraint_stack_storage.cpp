// @flags /O2 /GL- /GX
// When a body stops being fixed, havok_body_set_motion_type saves pointers to its constraints
// here until the new island takes them. The array starts in the Havok allocator's stack area.
#include "havok_constraint_stack_storage.h"

#define k_stack_alignment_mask 15

// The allocator uses allocate_stack_overflow if the block does not fit on its stack.
inline void *havok_constraint_stack_allocate(long size)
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

// Borrows stack space for the given number of constraints. The size is rounded up to 16 bytes.
// @retail 0x311d10
s_havok_constraint_stack_array::s_havok_constraint_stack_array(long capacity)
{
	void *block = havok_constraint_stack_allocate((capacity * sizeof(long) + k_stack_alignment_mask) & ~k_stack_alignment_mask);
	data = (long *)block;
	capacity_and_flags = capacity | k_havok_array_unowned_flag;
	stack_block = (long *)block;
	stack_capacity = capacity;
}

// Gives the stack space back. If the array has outgrown it, the base frees the larger storage.
// @retail 0x311da0
s_havok_constraint_stack_array::~s_havok_constraint_stack_array()
{
	g_havok_block_allocator->release_stack(stack_block,
		(stack_capacity * sizeof(long) + k_stack_alignment_mask) & ~k_stack_alignment_mask);
}
