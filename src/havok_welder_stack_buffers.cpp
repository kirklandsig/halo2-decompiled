// @flags /O2 /GL- /GX
// Havok (third-party physics library): an array of 256-byte elements whose
// storage comes from the allocator's stack area: its constructor and
// destructor (the same shape as the arrays in havok_axis_sweep.cpp).
#include "stack_array_storage.h"
#include "reference_counted_2d88a0.h"
#include "pair_agents_2eab70.h"
#include "side_swap_collectors_2eb1d0.h"
#include "child_query_2f9950.h"

// a block from the top of the allocator's stack area, or from its slot 9 when
// the area is too small
inline void *stack_allocate_2f9c10(long size)
{
	c_havok_memory_allocator *memory = g_havok_block_allocator;
	long free = memory->stack_free;
	if (size > free)
	{
		return memory->allocate_stack_overflow(size);
	}
	char *block = memory->stack_cursor;
	memory->stack_cursor = block + size;
	memory->stack_free = free - size;
	return block;
}


// Borrows a stack block for child shape buffers and returns it when the array is destroyed.
// @retail 0x2f9c10
s_havok_part_buffer_stack::s_havok_part_buffer_stack(long capacity)
{
	void *block = stack_allocate_2f9c10((capacity * sizeof(s_havok_part_buffer) + 15) & ~15);
	data = (s_havok_part_buffer *)block;
	capacity_and_flags = capacity | 0x80000000;
	stack_block = (s_havok_part_buffer *)block;
	stack_capacity = capacity;
}

// Borrows a stack block for child shape buffers and returns it when the array is destroyed.
// @retail 0x2f9ca0
s_havok_part_buffer_stack::~s_havok_part_buffer_stack()
{
	g_havok_block_allocator->release_stack(stack_block, (stack_capacity * sizeof(s_havok_part_buffer) + 15) & ~15);
}

// the query with the first side replaced by the child of the shape that wraps
// it, and the two sides the other way round, its pairs passed on swapped back
// @retail 0x2f9d40
void c_havok_tree_penetration_query::havok_reversed_convex_welder_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	swapped_collector_2eb1d0 swapped(collector);
	s_havok_child_query_body const *side = (s_havok_child_query_body const *)a;
	s_havok_child_shape_wrapper const *wrapper = (s_havok_child_shape_wrapper const *)side->shape;
	void const *placement = side->placement;
	s_havok_child_query_body child;
	child.placement = placement;
	child.parent = side;
	child.shape = wrapper->child;
	child.key = side->key;
	havok_tree_agent_penetrations(b, &child, input, &swapped);
}

// the query with the first side replaced by the child of the shape that wraps
// it, and the two sides the other way round, its hits passed on as seen from
// the other side
// @retail 0x2f9dc0
void c_havok_tree_closest_points::havok_reversed_convex_welder_proximity(void const *a, void const *b, void const *input, void *collector)
{
	flipped_collector_2ed110 swapped(collector);
	s_havok_child_query_body const *side = (s_havok_child_query_body const *)a;
	s_havok_child_shape_wrapper const *wrapper = (s_havok_child_shape_wrapper const *)side->shape;
	void const *placement = side->placement;
	s_havok_child_query_body child;
	child.placement = placement;
	child.parent = side;
	child.shape = wrapper->child;
	child.key = side->key;
	havok_tree_agent_closest_points(b, &child, input, &swapped);
}
