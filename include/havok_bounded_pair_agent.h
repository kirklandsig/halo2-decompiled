#ifndef HAVOK_BOUNDED_PAIR_AGENT_H
#define HAVOK_BOUNDED_PAIR_AGENT_H
// Havok (third-party physics library): an object holding a value, an array of
// 12-byte elements and two vectors that start at the largest float, and a
// kind derived from it.
#include "pair_agent_allocation.h"
#include "havok_sized_reference.h"
#include <xmmintrin.h>

struct s_havok_child_agent_entry
{
	long key;
	long value_4;
	long agent;
};

struct s_havok_child_agent_array
{
	s_havok_child_agent_entry *data;
	long size;
	unsigned long capacity_and_flags;

	s_havok_child_agent_array() : data(0), size(0), capacity_and_flags(0x80000000) {}
	~s_havok_child_agent_array()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_child_agent_entry), 0x12);
		}
	}
};

// an array of the same elements whose storage comes from the allocator's
// stack area, given back when it goes
struct s_havok_stack_child_agents : s_havok_child_agent_array
{
	s_havok_child_agent_entry *stack_block;
	long stack_capacity;

	s_havok_stack_child_agents(long capacity);
	~s_havok_stack_child_agents();
};

// orders keys from low to high
struct s_havok_child_key_order
{
};

// sorts the keys from low to high (both included)
void __cdecl havok_child_keys_sort_range(unsigned long *keys, int low, int high, s_havok_child_key_order order);

// After releasing the child array, 0x2e9530 installs the sized reference table at 0x452c30.
class c_havok_tree_agent_base : public c_sized_reference_base
{
public:
	c_havok_tree_agent_base(long value_) : c_sized_reference_base(c_havok_referenced_object::preserve_reference()), value(value_) {}
	long value;
};

struct s_havok_tree_type_view;
struct s_havok_tree_body_view;
struct s_havok_tree_filter_context;

class c_havok_bounded_pair_agent : public c_havok_tree_agent_base
{
public:
	REFERENCED_NEW_WITH_RELEASE(0x1a, s_havok_pair_agent_block, havok_pair_agent_free_block)

	s_havok_child_agent_array elements;
	__m128 minimum;
	__m128 maximum;

	c_havok_bounded_pair_agent(long value_);
	~c_havok_bounded_pair_agent();
	// Releases each kept child, then destroys this object through its table.
	void havok_tree_agent_cleanup();

	// brings the objects kept for the shape's children up to date, with the
	// two sides the other way round (havok_tree_agent_update_filter)
	void havok_tree_agent_update_filter(s_havok_tree_type_view **other, s_havok_tree_body_view const *description, s_havok_tree_filter_context const *context);
	// the same for a shape that wraps the wrapper, both ways round (havok_reversed_welder_update_filter,
	// havok_welder_update_filter)
	void havok_reversed_welder_update_filter(s_havok_tree_body_view const *description, s_havok_tree_type_view **other, s_havok_tree_filter_context const *context);
	void havok_welder_update_filter(s_havok_tree_type_view **other, s_havok_tree_body_view const *description, s_havok_tree_filter_context const *context);

#if GAME_BUILD
	// The whole game calls these objects through their table, so it needs the
	// seven entries retail's 0x412a98 has after the destructor (defined in
	// havok_tree_agent.cpp).
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector);
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector);
	virtual void linear_cast(void const *a, void const *b, void const *input, void *collector, void *start);
	virtual void process_collision(void const *a, void const *b, void const *input, struct s_havok_swapped_contact_collector *collector);
	virtual void cleanup();
	virtual void is_symmetric(bool *result);
	virtual void update_filter(s_havok_tree_body_view const *a, s_havok_tree_type_view **b, s_havok_tree_filter_context const *context);
#endif
};

#endif
