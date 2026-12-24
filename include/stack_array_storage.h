// Havok (third-party physics library): an array of 0x100-byte buffers for building child shapes, and the
// version of it that borrows its storage from the allocator's stack area.

#ifndef STACK_ARRAY_STORAGE_H
#define STACK_ARRAY_STORAGE_H

struct s_havok_part_buffer
{
	char bytes[0x100];
};

// The top bit of the capacity marks storage that the array does not own and must not free.
struct s_havok_part_buffer_array
{
	s_havok_part_buffer *data;
	long size;
	union { unsigned long capacity_and_flags; unsigned long capacity; };

	s_havok_part_buffer_array() : data(0), size(0), capacity_and_flags(0x80000000) {}
	~s_havok_part_buffer_array();
};

// Gives the borrowed block back when it is destroyed, before the array itself is.
struct s_havok_part_buffer_stack : s_havok_part_buffer_array
{
	s_havok_part_buffer *stack_block;
	long stack_capacity;

	s_havok_part_buffer_stack(long capacity);
	~s_havok_part_buffer_stack();
};

#include "../src/havok_part_buffer_release.cpp"
#endif
