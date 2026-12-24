#ifndef SWEEP_SHORT_STORAGE_H
#define SWEEP_SHORT_STORAGE_H
#include "physics_allocator.h"

// The endpoint lists own 16-bit slots unless they refer to their stack
// block. The same header is used to construct, renumber and destroy them.
struct s_havok_sweep_index_array
{
	short *data;
	long size;
	union { unsigned long capacity_and_flags; unsigned long capacity; };

	s_havok_sweep_index_array() : data(0), size(0), capacity_and_flags(0x80000000) {}
	~s_havok_sweep_index_array();
};
struct s_havok_sweep_index_stack : s_havok_sweep_index_array
{
	short *stack_block;
	long stack_capacity;

	s_havok_sweep_index_stack(long capacity);
	~s_havok_sweep_index_stack();
};

#include "../src/havok_sweep_array_storage.cpp"
#endif
