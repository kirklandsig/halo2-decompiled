// @flags /O2 /GL- /GX
// The sphere contact welder gathers triangle contacts in a temporary array so it can discard
// redundant contacts. Its overlap and distance queries pass through the wrapper to the child tree.
#include "havok_referenced_objects.h"
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_wrapped_shape_queries.h"

// If the stack has too little room, the allocator supplies an overflow block through slot 9.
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

// The sphere welder reads each slot as s_havok_triangle_contact_candidate.
struct s_havok_triangle_contact_slot
{
	char bytes[0x30];
};

// The high bit marks borrowed storage. The low 31 bits count slots, including unused ones.
// The array releases any storage it owns under allocation tag 0x12.
struct s_havok_triangle_contact_array
{
	s_havok_triangle_contact_slot *data;
	long size;
	unsigned long capacity_and_flags;

	s_havok_triangle_contact_array() : data(0), size(0), capacity_and_flags(0x80000000) {}
	~s_havok_triangle_contact_array()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_triangle_contact_slot), 0x12);
		}
	}
};

struct s_havok_triangle_contact_stack : s_havok_triangle_contact_array
{
	s_havok_triangle_contact_slot *stack_block;
	long stack_capacity;

	s_havok_triangle_contact_stack(long capacity);
	~s_havok_triangle_contact_stack();
};

// The welder requests one 48-byte slot per entry in the list of part agents.
// The allocator takes the size in bytes, rounded up to a multiple of 16.
// @retail 0x2faeb0
s_havok_triangle_contact_stack::s_havok_triangle_contact_stack(long capacity)
{
	void *block = havok_triangle_contact_stack_allocate((capacity * sizeof(s_havok_triangle_contact_slot) + 15) & ~15);
	capacity_and_flags = capacity | 0x80000000;
	stack_capacity = capacity;
	data = (s_havok_triangle_contact_slot *)block;
	stack_block = (s_havok_triangle_contact_slot *)block;
}

// The original stack block goes back to the allocator even if the array grew into a separate block.
// @retail 0x2faf50
s_havok_triangle_contact_stack::~s_havok_triangle_contact_stack()
{
	g_havok_block_allocator->release_stack(stack_block, (stack_capacity * sizeof(s_havok_triangle_contact_slot) + 15) & ~15);
}

// The child tree keeps the wrapper's placement and key. The query tests the sphere first,
// then the collector puts the tree part first in each overlapping pair.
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

// The distance test takes the sphere first. The collector moves each point to the sphere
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
