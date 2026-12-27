/* Havok keeps box indices and endpoint slots in arrays of 16-bit values during a sweep. */

#ifndef HAVOK_SWEEP_INDEX_ARRAYS_H
#define HAVOK_SWEEP_INDEX_ARRAYS_H

#include "physics_allocator.h"

#include "havok_referenced_objects.h"

/* Size and capacity count elements. The high bit of capacity marks borrowed storage. */
struct s_havok_sweep_index_array
{
	short *data;
	long size;
	unsigned long capacity_and_flags;

	s_havok_sweep_index_array() : data(0), size(0), capacity_and_flags(k_havok_array_unowned_flag) {}
	~s_havok_sweep_index_array();
};

/* Index array backed initially by storage from the allocator's scratch stack.
   Its destructor releases the original stack block first, and the base destructor frees any replacement block. */
struct s_havok_sweep_index_stack : s_havok_sweep_index_array
{
	short *stack_block;
	long stack_capacity; // Original element count, even if data has moved.

	s_havok_sweep_index_stack(long capacity);
	~s_havok_sweep_index_stack();
};

/* Inline array destructor. */
#include "../src/havok_sweep_array_storage.cpp"
#endif
