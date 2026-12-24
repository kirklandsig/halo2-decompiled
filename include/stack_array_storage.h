#ifndef STACK_ARRAY_STORAGE_H
#define STACK_ARRAY_STORAGE_H

// The unwind records for these stack arrays destroy the owned buffer after
// returning the temporary stack block. The high capacity bit denotes storage
// that the buffer itself must leave alone.

struct s_havok_part_buffer
{
	char bytes[0x100];
};

struct s_havok_part_buffer_array
{
	s_havok_part_buffer *data;
	long size;
	union { unsigned long capacity_and_flags; unsigned long capacity; };

	s_havok_part_buffer_array() : data(0), size(0), capacity_and_flags(0x80000000) {}
	~s_havok_part_buffer_array();
};

struct s_havok_part_buffer_stack : s_havok_part_buffer_array
{
	s_havok_part_buffer *stack_block;
	long stack_capacity;

	s_havok_part_buffer_stack(long capacity);
	~s_havok_part_buffer_stack();
};

#include "../src/havok_part_buffer_release.cpp"
#endif
