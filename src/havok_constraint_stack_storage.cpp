// @flags /O2 /GL- /GX
// Havok (third-party physics library): an array of constraints that starts in the allocator's stack area. A
// change of a body's motion keeps the constraints of the body in it (src/havok_body_motion_selection.cpp).
#include "havok_referenced_objects.h"

// a block from the top of the allocator's stack area, or from allocate_stack_overflow when too little is free
// there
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

// an array of constraints; the high bit of the capacity marks storage that it does not own
struct s_havok_detached_constraint_array
{
	long *data;
	long size;
	unsigned long capacity_and_flags;

	s_havok_detached_constraint_array() : data(0), size(0), capacity_and_flags(0x80000000) {}
	~s_havok_detached_constraint_array()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(long), 0x12);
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
	void *block = havok_constraint_stack_allocate((capacity * sizeof(long) + 15) & ~15);
	data = (long *)block;
	capacity_and_flags = capacity | 0x80000000;
	stack_block = (long *)block;
	stack_capacity = capacity;
}

// Gives the stack space back. If the array has outgrown it, the base frees the larger storage.
// @retail 0x311da0
s_havok_constraint_stack_array::~s_havok_constraint_stack_array()
{
	g_havok_block_allocator->release_stack(stack_block, (stack_capacity * sizeof(long) + 15) & ~15);
}
