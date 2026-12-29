// @flags /O2 /GL- /GX
// Two pieces of the sphere contact welder, the agent for a sphere and a collision tree inside a wrapper.
// The first is the temporary array where it gathers triangle contacts so it can discard redundant contacts.
// The second is its overlap and distance queries for pairs with the wrapper as the first body. They pass
// through the wrapper to the child tree and do not use the array.
#include "physlib_triangle_contact_stack.h"
#include "physlib_referenced_objects.h"
#include "physlib_agent_queries.h"
#include "physlib_reversed_collectors.h"
#include "physlib_wrapped_shape_queries.h"

// Reserves size bytes on the allocator's temporary stack and returns the start of the block.
// If the stack has too little room, allocate_stack_overflow supplies a block elsewhere.
inline void *physlib_triangle_contact_stack_allocate(long size)
{
	c_physlib_memory_allocator *memory = g_physlib_block_allocator;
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

// Reserves the temporary array. The welder requests one 48-byte slot per entry in the list of part agents.
// The allocator takes the size in bytes, rounded up to a multiple of 16.
// @retail 0x2faeb0
s_physlib_triangle_contact_stack::s_physlib_triangle_contact_stack(long capacity)
{
	void *block = physlib_triangle_contact_stack_allocate((capacity * sizeof(s_physlib_triangle_contact_candidate) + k_physlib_stack_alignment_mask) & ~k_physlib_stack_alignment_mask);
	capacity_and_flags = capacity | k_physlib_array_unowned_flag;
	stack_capacity = capacity;
	data = (s_physlib_triangle_contact_candidate *)block;
	stack_block = (s_physlib_triangle_contact_candidate *)block;
}

// Gives the original stack block back to the allocator, even if the array grew into a separate block.
// @retail 0x2faf50
s_physlib_triangle_contact_stack::~s_physlib_triangle_contact_stack()
{
	g_physlib_block_allocator->release_stack(stack_block, (stack_capacity * sizeof(s_physlib_triangle_contact_candidate) + k_physlib_stack_alignment_mask) & ~k_physlib_stack_alignment_mask);
}

// Tests the sphere for overlap with the wrapped tree and reports overlapping pairs from the child agents.
// Parts rejected by the collision filter report no pairs.
// The tree's part is the first body of the pair and the sphere is the second.
// The child tree keeps the wrapper's placement and key. The reversed collector ignores the caller's stop flag.
// @retail 0x2faff0
void c_physlib_tree_penetration_query::physlib_reversed_sphere_welder_penetrations(
	void const *wrapper_body, void const *sphere_body, void const *input, void *collector)
{
	c_physlib_reversed_pair_collector swapped(collector);
	s_physlib_child_query_body const *side = (s_physlib_child_query_body const *)wrapper_body;
	s_physlib_child_shape_wrapper const *wrapper = (s_physlib_child_shape_wrapper const *)side->shape;
	void const *placement = side->placement;
	s_physlib_child_query_body child;
	child.placement = placement;
	child.parent = side;
	child.shape = wrapper->child;
	child.key = side->key;
	physlib_tree_agent_penetrations(sphere_body, &child, input, &swapped);
}

// Finds closest points between the sphere and the wrapped tree's children. The distance test takes the
// sphere first. The collector moves each point to the sphere
// and reverses its normal for the caller.
// @retail 0x2fb070
void c_physlib_tree_closest_points::physlib_reversed_sphere_welder_closest_points(
	void const *wrapper_body, void const *sphere_body, void const *input, void *collector)
{
	c_physlib_reversed_point_collector swapped(collector);
	s_physlib_child_query_body const *side = (s_physlib_child_query_body const *)wrapper_body;
	s_physlib_child_shape_wrapper const *wrapper = (s_physlib_child_shape_wrapper const *)side->shape;
	void const *placement = side->placement;
	s_physlib_child_query_body child;
	child.placement = placement;
	child.parent = side;
	child.shape = wrapper->child;
	child.key = side->key;
	physlib_tree_agent_closest_points(sphere_body, &child, input, &swapped);
}
