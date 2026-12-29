/* Temporary arrays of 16-bit values for the broad phase sweep of the physics library. The removal of a batch of boxes
   (physlib_sweep_remove_box_batch) keeps endpoint slots and new box indices in them. */

#ifndef PHYSLIB_SWEEP_INDEX_ARRAYS_H
#define PHYSLIB_SWEEP_INDEX_ARRAYS_H

#include "physics_allocator.h"

#include "physlib_referenced_objects.h"

/* Size and capacity count elements. The high bit of capacity marks borrowed storage. */
struct s_physlib_sweep_index_array
{
	short *data;
	long size;
	unsigned long capacity_and_flags;

	s_physlib_sweep_index_array() : data(0), size(0), capacity_and_flags(k_physlib_array_unowned_flag) {}
	~s_physlib_sweep_index_array();
};

/* Index array backed initially by storage from the allocator's scratch stack.
   Its destructor releases the original stack block first, and the base destructor frees any replacement block. */
struct s_physlib_sweep_index_stack : s_physlib_sweep_index_array
{
	short *stack_block;
	long stack_capacity; // Original element count, even if data has moved.

	s_physlib_sweep_index_stack(long capacity);
	~s_physlib_sweep_index_stack();
};

/* This header's guard selects only the inline destructor of s_physlib_sweep_index_array. */
#include "physlib_sweep_array_storage.cpp"
#endif
