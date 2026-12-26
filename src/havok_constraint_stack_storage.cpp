// @flags /O2 /GL- /GX
// Havok (third-party physics library): an array of constraints that starts in the allocator's stack area. A
// change of a body's motion keeps the constraints of the body in it (src/havok_body_motion_selection.cpp).
#include "havok_referenced_objects.h"

#define k_havok_array_unowned_flag 0x80000000
#define k_havok_array_capacity_mask 0x7fffffff
#define k_stack_alignment_mask 15

enum
{
	_havok_allocation_tag_array = 0x12
};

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

// The high bit of the capacity marks storage that the array does not own.
struct s_havok_detached_constraint_array
{
	long *data;
	long size;
	unsigned long capacity_and_flags;

	s_havok_detached_constraint_array()
		: data(0), size(0), capacity_and_flags(k_havok_array_unowned_flag)
	{
	}
	~s_havok_detached_constraint_array()
	{
		if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
		{
			g_havok_block_allocator->release_block(data, (capacity_and_flags & k_havok_array_capacity_mask) * sizeof(long), _havok_allocation_tag_array);
		}
	}
};

struct s_havok_constraint_stack_array : s_havok_detached_constraint_array
{
	long *stack_block;
	long stack_capacity;

	s_havok_constraint_stack_array(long capacity);
	~s_havok_constraint_stack_array();
};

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
	g_havok_block_allocator->release_stack(stack_block, (stack_capacity * sizeof(long) + k_stack_alignment_mask) & ~k_stack_alignment_mask);
}
