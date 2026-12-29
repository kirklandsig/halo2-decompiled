// @flags /O2 /GL- /GX
// Temporary arrays of words, overlap pairs and vectors keep their original block on the allocator's scratch stack
// even if they grow into a separate buffer.
// The destructor returns that block using its original size in bytes, rounded up to a multiple of 16.
#include "havok_stack_arrays.h"

// @retail 0x30d740
s_havok_stack_word_array::s_havok_stack_word_array(long capacity)
{
	void *block = havok_stack_array_allocate((capacity * sizeof(long) + k_havok_stack_alignment_mask) & ~k_havok_stack_alignment_mask);
	data = (long *)block;
	capacity_and_flags = capacity | k_havok_array_unowned_flag;
	stack_block = (long *)block;
	stack_capacity = capacity;
}

// @retail 0x30d7d0
s_havok_stack_word_array::~s_havok_stack_word_array()
{
	g_havok_block_allocator->release_stack(stack_block, (stack_capacity * sizeof(long) + k_havok_stack_alignment_mask) & ~k_havok_stack_alignment_mask);
}

// @retail 0x30d870
s_havok_stack_pair_array::s_havok_stack_pair_array(long capacity)
{
	void *block = havok_stack_array_allocate((capacity * sizeof(s_havok_overlap_pair) + k_havok_stack_alignment_mask) & ~k_havok_stack_alignment_mask);
	data = (s_havok_overlap_pair *)block;
	capacity_and_flags = capacity | k_havok_array_unowned_flag;
	stack_block = (s_havok_overlap_pair *)block;
	stack_capacity = capacity;
}

// @retail 0x30d900
s_havok_stack_pair_array::~s_havok_stack_pair_array()
{
	g_havok_block_allocator->release_stack(stack_block, (stack_capacity * sizeof(s_havok_overlap_pair) + k_havok_stack_alignment_mask) & ~k_havok_stack_alignment_mask);
}

// @retail 0x30d9a0
s_havok_stack_vector_buffer::s_havok_stack_vector_buffer(long capacity)
{
	void *block = havok_stack_array_allocate((capacity * sizeof(__m128) + k_havok_stack_alignment_mask) & ~k_havok_stack_alignment_mask);
	data = (__m128 *)block;
	capacity_and_flags = capacity | k_havok_array_unowned_flag;
	stack_block = (__m128 *)block;
	stack_capacity = capacity;
}

// @retail 0x30da30
s_havok_stack_vector_buffer::~s_havok_stack_vector_buffer()
{
	g_havok_block_allocator->release_stack(stack_block, (stack_capacity * sizeof(__m128) + k_havok_stack_alignment_mask) & ~k_havok_stack_alignment_mask);
}
