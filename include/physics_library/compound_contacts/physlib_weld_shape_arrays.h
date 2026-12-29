/* The physics library borrows space on the allocator's stack to build child shapes while welding
   contacts. Welding discards contacts hidden by neighboring parts. */

#ifndef PHYSLIB_WELD_SHAPE_ARRAYS_H
#define PHYSLIB_WELD_SHAPE_ARRAYS_H

#include "physlib_referenced_objects.h"

enum { k_physlib_part_buffer_size = 0x100 };

/* One temporary shape for the contact welder. */
struct s_physlib_part_buffer
{
	char bytes[k_physlib_part_buffer_size];
};

/* Size and capacity count elements. The high bit of capacity marks borrowed storage. */
struct s_physlib_part_buffer_array
{
	s_physlib_part_buffer *data;
	long size;
	unsigned long capacity_and_flags;

	s_physlib_part_buffer_array() : data(0), size(0), capacity_and_flags(k_physlib_array_unowned_flag) {}
	~s_physlib_part_buffer_array();
};

/* An array that borrows its initial part buffers from the allocator's stack.
   Its destructor returns the original stack block first. The base destructor frees any replacement block. */
struct s_physlib_part_buffer_stack : s_physlib_part_buffer_array
{
	s_physlib_part_buffer *stack_block;
	long stack_capacity; // Original element count, even if data has moved.

	s_physlib_part_buffer_stack(long capacity);
	~s_physlib_part_buffer_stack();
};

/* Inline array destructor. */
#include "physlib_part_buffer_release.cpp"
#endif
