// @flags /O2 /GL- /GX
// Havok (third-party physics library): an array of 48-byte elements whose
// storage comes from the allocator's stack area: its constructor and
// destructor (the same shape as the arrays in havok_axis_sweep.cpp).
#include "havok_referenced_objects.h"

// a block from the top of the allocator's stack area, or from its slot 9 when
// the area is too small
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

struct s_havok_contact_buffer_entry
{
	char bytes[0x30];
};

struct s_havok_contact_scratch_array
{
	s_havok_contact_buffer_entry *data;
	long size;
	unsigned long capacity_and_flags;

	s_havok_contact_scratch_array() : data(0), size(0), capacity_and_flags(0x80000000) {}
	~s_havok_contact_scratch_array()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_contact_buffer_entry), 0x12);
		}
	}
};

struct s_havok_stack_contact_array : s_havok_contact_scratch_array
{
	s_havok_contact_buffer_entry *stack_block;
	long stack_capacity;

	s_havok_stack_contact_array(long capacity);
	~s_havok_stack_contact_array();
};

// Keeps the original stack allocation and capacity alongside a resizable array of contacts.
// @retail 0x317060
s_havok_stack_contact_array::s_havok_stack_contact_array(long capacity)
{
	void *block = havok_contact_stack_allocate((capacity * sizeof(s_havok_contact_buffer_entry) + 15) & ~15);
	capacity_and_flags = capacity | 0x80000000;
	stack_capacity = capacity;
	data = (s_havok_contact_buffer_entry *)block;
	stack_block = (s_havok_contact_buffer_entry *)block;
}

// the block goes back to the allocator's stack area, then the array's own
// storage is given back
// @retail 0x317100
s_havok_stack_contact_array::~s_havok_stack_contact_array()
{
	g_havok_block_allocator->release_stack(stack_block, (stack_capacity * sizeof(s_havok_contact_buffer_entry) + 15) & ~15);
}
