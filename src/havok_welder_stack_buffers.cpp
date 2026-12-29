// @flags /O2 /GL- /GX
// The convex contact welder discards contacts hidden by neighboring parts of a shape.
// It reserves a 256-byte shape buffer for each cached child agent that tests one part against the convex body.
// Its agents also handle overlap and closest point queries that put the wrapped tree first.
#include "havok_weld_shape_arrays.h"
#include "havok_referenced_objects.h"
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_wrapped_shape_queries.h"

// Allocates the requested bytes from the allocator's stack.
// If the current page has too little space, allocate_stack_overflow saves the stack
// state and returns the first allocation on a new page.
inline void *havok_welder_stack_allocate(long size)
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

// Reserves one temporary child shape per agent on the allocator's stack.
// The high bit of the capacity tells the base array that the initial block is borrowed.
// @retail 0x2f9c10
s_havok_part_buffer_stack::s_havok_part_buffer_stack(long capacity)
{
	void *block = havok_welder_stack_allocate((capacity * sizeof(s_havok_part_buffer) + k_havok_stack_alignment_mask) &
		~k_havok_stack_alignment_mask);
	data = (s_havok_part_buffer *)block;
	capacity_and_flags = capacity | k_havok_array_unowned_flag;
	stack_block = (s_havok_part_buffer *)block;
	stack_capacity = capacity;
}

// Releases the original block of child shape buffers back to the allocator's stack.
// This happens even if the array has grown. The base destructor frees any replacement.
// @retail 0x2f9ca0
s_havok_part_buffer_stack::~s_havok_part_buffer_stack()
{
	g_havok_block_allocator->release_stack(stack_block, (stack_capacity * sizeof(s_havok_part_buffer) + k_havok_stack_alignment_mask) &
		~k_havok_stack_alignment_mask);
}

// Uses the tree agent to test the convex body for overlap with the wrapped tree.
// The collector reports each overlapping tree part first and ignores the caller's stop flag.
// @retail 0x2f9d40
void c_havok_tree_penetration_query::havok_reversed_convex_welder_penetrations(
	void const *wrapper_body, void const *convex_body, void const *input, void *collector)
{
	c_havok_reversed_pair_collector swapped(collector);
	s_havok_child_query_body const *wrapper_query_body = (s_havok_child_query_body const *)wrapper_body;
	s_havok_child_shape_wrapper const *wrapper = (s_havok_child_shape_wrapper const *)wrapper_query_body->shape;
	void const *placement = wrapper_query_body->placement;
	s_havok_child_query_body child;
	child.placement = placement;
	child.parent = wrapper_query_body;
	child.shape = wrapper->child;
	child.key = wrapper_query_body->key;
	havok_tree_agent_penetrations(convex_body, &child, input, &swapped);
}

// Finds the closest points between the wrapped tree and the convex body.
// The tree agent takes the unwrapped tree second. Each cached agent tests the convex
// body against one tree part. The collector restores the caller's body order, moves
// the contact point to the convex body and reverses the normal.
// @retail 0x2f9dc0
void c_havok_tree_closest_points::havok_reversed_convex_welder_closest_points(
	void const *wrapper_body, void const *convex_body, void const *input, void *collector)
{
	c_havok_reversed_point_collector swapped(collector);
	s_havok_child_query_body const *wrapper_query_body = (s_havok_child_query_body const *)wrapper_body;
	s_havok_child_shape_wrapper const *wrapper = (s_havok_child_shape_wrapper const *)wrapper_query_body->shape;
	void const *placement = wrapper_query_body->placement;
	s_havok_child_query_body child;
	child.placement = placement;
	child.parent = wrapper_query_body;
	child.shape = wrapper->child;
	child.key = wrapper_query_body->key;
	havok_tree_agent_closest_points(convex_body, &child, input, &swapped);
}
