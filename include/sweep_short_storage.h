// The sweep stores slots and box indices in 16-bit arrays. An array can own its storage or use
// borrowed memory, including a block on the allocator's stack.

#ifndef SWEEP_SHORT_STORAGE_H
#define SWEEP_SHORT_STORAGE_H
#include "physics_allocator.h"

// An array of 16-bit values. The top bit of the capacity says that the array does not own its storage.
struct s_havok_sweep_index_array
{
	short *data;
	long size;
	union { unsigned long capacity_and_flags; unsigned long capacity; };

	s_havok_sweep_index_array() : data(0), size(0), capacity_and_flags(0x80000000) {}
	~s_havok_sweep_index_array();
};

// The array with room for capacity values in the allocator's stack area. If it has to move to a block of its
// own, the base class releases that block.
struct s_havok_sweep_index_stack : s_havok_sweep_index_array
{
	short *stack_block;
	long stack_capacity;

	s_havok_sweep_index_stack(long capacity);
	~s_havok_sweep_index_stack();
};

// With the guard above defined, this file gives the inline destructor of s_havok_sweep_index_array.
#include "../src/havok_sweep_array_storage.cpp"
#endif
