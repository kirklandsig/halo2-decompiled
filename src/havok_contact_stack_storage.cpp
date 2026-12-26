// @flags /O2 /GL- /GX
// The contact search starts with 48-byte entries on the allocator's stack.
// The array can grow into a separate block while it still holds the stack allocation.
#include "havok_referenced_objects.h"

#define k_havok_array_unowned_flag 0x80000000
#define k_havok_array_capacity_mask 0x7fffffff
#define k_havok_stack_alignment_mask 15

enum
{
	k_havok_contact_buffer_entry_size = 0x30,
	k_havok_array_allocation_tag = 0x12
};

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

struct s_havok_contact_buffer_entry
{
	char bytes[k_havok_contact_buffer_entry_size];
};

struct s_havok_contact_scratch_array
{
	s_havok_contact_buffer_entry *data;
	long size;
	unsigned long capacity_and_flags;

	s_havok_contact_scratch_array() : data(0), size(0), capacity_and_flags(k_havok_array_unowned_flag) {}
	~s_havok_contact_scratch_array()
	{
		if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
		{
			g_havok_block_allocator->release_block(data,
				(capacity_and_flags & k_havok_array_capacity_mask) * sizeof(s_havok_contact_buffer_entry),
				k_havok_array_allocation_tag);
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

// Allocates aligned stack storage and marks it unowned so the base destructor leaves it for the derived destructor.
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
