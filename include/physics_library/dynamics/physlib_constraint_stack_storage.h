/* When a body stops being fixed, this list holds the addresses of its constraints from the fixed island until the new
   island takes them. It starts on the stack of the physics library's allocator.
   Extraction and reinsertion view the same words as pointers to their own constraint types. */

#ifndef PHYSLIB_CONSTRAINT_STACK_STORAGE_H
#define PHYSLIB_CONSTRAINT_STACK_STORAGE_H

#include "physlib_referenced_objects.h"

// The high bit of the capacity marks storage that the array does not own.
struct s_physlib_detached_constraint_array
{
	long *data;
	long size;
	unsigned long capacity_and_flags;

	s_physlib_detached_constraint_array()
		: data(0), size(0), capacity_and_flags(k_physlib_array_unowned_flag)
	{
	}
	~s_physlib_detached_constraint_array()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			g_physlib_block_allocator->release_block(data,
				(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(long), k_physlib_array_block_tag);
		}
	}
};

/* stack_block keeps the original block from the allocator's stack even if the array grows.
   The destructor returns that block. The base frees any larger storage. */
struct s_physlib_constraint_stack_array : s_physlib_detached_constraint_array
{
	long *stack_block;
	long stack_capacity;

	s_physlib_constraint_stack_array(long capacity);
	~s_physlib_constraint_stack_array();
};

#endif
