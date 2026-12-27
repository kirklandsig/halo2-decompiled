// @flags /O2 /GL- /GX
// The sphere contact welder gathers triangle contacts in a temporary array so it can discard
// redundant contacts. Its overlap and distance queries pass through the wrapper to the child tree.
#include "havok_triangle_contact_stack.h"
#include "havok_referenced_objects.h"
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_wrapped_shape_queries.h"

// Reserves size bytes on the allocator's temporary stack and returns the start of the block.
// If the stack has too little room, allocate_stack_overflow supplies a block elsewhere.
inline void *havok_triangle_contact_stack_allocate(long size)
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

// Reserves the temporary array. The welder requests one 48-byte slot per entry in the list of part agents.
// The allocator takes the size in bytes, rounded up to a multiple of 16.
// @retail 0x2faeb0
s_havok_triangle_contact_stack::s_havok_triangle_contact_stack(long capacity)
{
	void *block = havok_triangle_contact_stack_allocate((capacity * sizeof(s_havok_triangle_contact_candidate) + k_havok_stack_alignment_mask) & ~k_havok_stack_alignment_mask);
	capacity_and_flags = capacity | k_havok_array_unowned_flag;
	stack_capacity = capacity;
	data = (s_havok_triangle_contact_candidate *)block;
	stack_block = (s_havok_triangle_contact_candidate *)block;
}

// Gives the original stack block back to the allocator, even if the array grew into a separate block.
// @retail 0x2faf50
s_havok_triangle_contact_stack::~s_havok_triangle_contact_stack()
{
	g_havok_block_allocator->release_stack(stack_block, (stack_capacity * sizeof(s_havok_triangle_contact_candidate) + k_havok_stack_alignment_mask) & ~k_havok_stack_alignment_mask);
}

// Tests the sphere for overlap with the wrapped tree and reports each overlapping tree part first.
// The child tree keeps the wrapper's placement and key. The reversed collector ignores the caller's stop flag.
// @retail 0x2faff0
void c_havok_tree_penetration_query::havok_reversed_sphere_welder_penetrations(
	void const *wrapper_body, void const *sphere_body, void const *input, void *collector)
{
	c_havok_reversed_pair_collector swapped(collector);
	s_havok_child_query_body const *side = (s_havok_child_query_body const *)wrapper_body;
	s_havok_child_shape_wrapper const *wrapper = (s_havok_child_shape_wrapper const *)side->shape;
	void const *placement = side->placement;
	s_havok_child_query_body child;
	child.placement = placement;
	child.parent = side;
	child.shape = wrapper->child;
	child.key = side->key;
	havok_tree_agent_penetrations(sphere_body, &child, input, &swapped);
}

// Finds closest points between the sphere and the wrapped tree's children. The distance test takes the
// sphere first. The collector moves each point to the sphere
// and reverses its normal for the caller.
// @retail 0x2fb070
void c_havok_tree_closest_points::havok_reversed_sphere_welder_proximity(
	void const *wrapper_body, void const *sphere_body, void const *input, void *collector)
{
	c_havok_reversed_point_collector swapped(collector);
	s_havok_child_query_body const *side = (s_havok_child_query_body const *)wrapper_body;
	s_havok_child_shape_wrapper const *wrapper = (s_havok_child_shape_wrapper const *)side->shape;
	void const *placement = side->placement;
	s_havok_child_query_body child;
	child.placement = placement;
	child.parent = side;
	child.shape = wrapper->child;
	child.key = side->key;
	havok_tree_agent_closest_points(sphere_body, &child, input, &swapped);
}
