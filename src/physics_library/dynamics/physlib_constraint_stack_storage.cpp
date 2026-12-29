// @flags /O2 /GL- /GX
// A temporary array of constraint pointers that physlib_body_set_motion_type uses when a body stops being fixed. It
// starts in the stack area of the physics library's allocator and holds the constraints until the new island takes
// them.
#include "physlib_constraint_stack_storage.h"

#define k_stack_alignment_mask 15

// Reserves size bytes on the allocator's stack and returns the start of the block.
// The allocator uses allocate_stack_overflow if the block does not fit on its stack.
inline void *physlib_constraint_stack_allocate(long size)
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

// Borrows stack space for the given number of constraints. The size is rounded up to 16 bytes.
// @retail 0x311d10
s_physlib_constraint_stack_array::s_physlib_constraint_stack_array(long capacity)
{
	void *block = physlib_constraint_stack_allocate((capacity * sizeof(long) + k_stack_alignment_mask) & ~k_stack_alignment_mask);
	data = (long *)block;
	capacity_and_flags = capacity | k_physlib_array_unowned_flag;
	stack_block = (long *)block;
	stack_capacity = capacity;
}

// Gives the stack space back. If the array has outgrown it, the base frees the larger storage.
// @retail 0x311da0
s_physlib_constraint_stack_array::~s_physlib_constraint_stack_array()
{
	g_physlib_block_allocator->release_stack(stack_block,
		(stack_capacity * sizeof(long) + k_stack_alignment_mask) & ~k_stack_alignment_mask);
}
