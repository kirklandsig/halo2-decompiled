/* A body changing motion type borrows stack space for its detached constraints.
   Extraction and reinsertion view the same words as pointers to their own constraint types. */

#ifndef HAVOK_CONSTRAINT_STACK_STORAGE_H
#define HAVOK_CONSTRAINT_STACK_STORAGE_H

#include "havok_referenced_objects.h"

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
			g_havok_block_allocator->release_block(data,
				(capacity_and_flags & k_havok_array_capacity_mask) * sizeof(long), k_havok_array_block_tag);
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

#endif
