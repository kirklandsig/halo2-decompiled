// @flags /O2 /GL- /GX
// Temporary arrays of words, pairs and vectors use the same layout as those in havok_axis_sweep.cpp.
// Each array rounds the block size up to a multiple of 16 bytes for both allocation and release.
#include "havok_stack_arrays.h"

// @retail 0x30d740
s_havok_stack_word_array::s_havok_stack_word_array(long capacity)
{
	void *block = havok_stack_array_allocate((capacity * sizeof(long) + 15) & ~15);
	data = (long *)block;
	capacity_and_flags = capacity | 0x80000000;
	stack_block = (long *)block;
	stack_capacity = capacity;
}

// @retail 0x30d7d0
s_havok_stack_word_array::~s_havok_stack_word_array()
{
	g_havok_block_allocator->release_stack(stack_block, (stack_capacity * sizeof(long) + 15) & ~15);
}

// @retail 0x30d870
s_havok_stack_pair_array::s_havok_stack_pair_array(long capacity)
{
	void *block = havok_stack_array_allocate((capacity * sizeof(s_havok_stack_pair_entry) + 15) & ~15);
	data = (s_havok_stack_pair_entry *)block;
	capacity_and_flags = capacity | 0x80000000;
	stack_block = (s_havok_stack_pair_entry *)block;
	stack_capacity = capacity;
}

// @retail 0x30d900
s_havok_stack_pair_array::~s_havok_stack_pair_array()
{
	g_havok_block_allocator->release_stack(stack_block, (stack_capacity * sizeof(s_havok_stack_pair_entry) + 15) & ~15);
}

// @retail 0x30d9a0
s_havok_stack_vector_buffer::s_havok_stack_vector_buffer(long capacity)
{
	void *block = havok_stack_array_allocate((capacity * sizeof(__m128) + 15) & ~15);
	data = (__m128 *)block;
	capacity_and_flags = capacity | 0x80000000;
	stack_block = (__m128 *)block;
	stack_capacity = capacity;
}

// @retail 0x30da30
s_havok_stack_vector_buffer::~s_havok_stack_vector_buffer()
{
	g_havok_block_allocator->release_stack(stack_block, (stack_capacity * sizeof(__m128) + 15) & ~15);
}
