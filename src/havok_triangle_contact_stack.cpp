// @flags /O2 /GL- /GX
// Havok (third-party physics library): an array of 48-byte elements whose
// storage comes from the allocator's stack area: its constructor and
// destructor (the same shape as the arrays in havok_axis_sweep.cpp).
#include "havok_referenced_objects.h"
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_wrapped_shape_queries.h"

// a block from the top of the allocator's stack area, or from its slot 9 when
// the area is too small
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

struct s_havok_triangle_contact_slot
{
	char bytes[0x30];
};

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

// Borrows stack space for one contact per part and returns the block after the query.
// @retail 0x2faeb0
s_havok_triangle_contact_stack::s_havok_triangle_contact_stack(long capacity)
{
	void *block = havok_triangle_contact_stack_allocate((capacity * sizeof(s_havok_triangle_contact_slot) + 15) & ~15);
	capacity_and_flags = capacity | 0x80000000;
	stack_capacity = capacity;
	data = (s_havok_triangle_contact_slot *)block;
	stack_block = (s_havok_triangle_contact_slot *)block;
}

// Borrows stack space for one contact per part and returns the block after the query.
// @retail 0x2faf50
s_havok_triangle_contact_stack::~s_havok_triangle_contact_stack()
{
	g_havok_block_allocator->release_stack(stack_block, (stack_capacity * sizeof(s_havok_triangle_contact_slot) + 15) & ~15);
}

// the query with the first side replaced by the child of the shape that wraps
// it, and the two sides the other way round, its pairs passed on swapped back
// @retail 0x2faff0
void c_havok_tree_penetration_query::havok_reversed_sphere_welder_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	c_havok_reversed_pair_collector swapped(collector);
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
// @retail 0x2fb070
void c_havok_tree_closest_points::havok_reversed_sphere_welder_proximity(void const *a, void const *b, void const *input, void *collector)
{
	c_havok_reversed_point_collector swapped(collector);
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
