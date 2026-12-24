// The agent for a pair of shapes of which one is a tree of child shapes. It keeps an agent for each child
// near the other shape, and the box in which it last searched the tree. Havok is a third-party physics
// library.
#ifndef HAVOK_BOUNDED_PAIR_AGENT_H
#define HAVOK_BOUNDED_PAIR_AGENT_H
#include "pair_agent_allocation.h"
#include "havok_sized_reference.h"
#include <xmmintrin.h>

// a child of the tree and the agent for it and the other shape
struct s_havok_child_agent_entry
{
	long key;
	long value_4;
	long agent;
};

// the high bit of the capacity marks storage that the array does not own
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

// the same array with its first storage in the allocator's stack area, which it gives back when destroyed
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

// Sorts keys[low] to keys[high], both included, in ascending order.
void __cdecl havok_child_keys_sort_range(unsigned long *keys, int low, int high, s_havok_child_key_order order);

// The part of the agent that is destroyed after the child array is freed. It is a class of its own to match
// the original's code. The constructor does not set the reference count.
class c_havok_tree_agent_base : public c_sized_reference_base
{
public:
	c_havok_tree_agent_base(long value_) : c_sized_reference_base(c_havok_referenced_object::preserve_reference()), value(value_) {}
	// the pair's contact manager, passed on to each child agent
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
	// The box of the last search. Both corners start at the largest float, so that the first query searches.
	__m128 minimum;
	__m128 maximum;

	c_havok_bounded_pair_agent(long value_);
	~c_havok_bounded_pair_agent();
	// Releases the agent of each child, then destroys this agent.
	void havok_tree_agent_cleanup();

	// Creates, refreshes or drops the child agents after a change of the collision filter. description is the
	// body with the tree.
	void havok_tree_agent_update_filter(s_havok_tree_type_view **other, s_havok_tree_body_view const *description, s_havok_tree_filter_context const *context);
	// The same where another shape wraps the one with the tree, for either order of the two bodies.
	void havok_reversed_welder_update_filter(s_havok_tree_body_view const *description, s_havok_tree_type_view **other, s_havok_tree_filter_context const *context);
	void havok_welder_update_filter(s_havok_tree_type_view **other, s_havok_tree_body_view const *description, s_havok_tree_filter_context const *context);

#if GAME_BUILD
	// The PC version calls the agents through their virtual table, so it needs the seven entries that follow
	// the destructor in the original's table. havok_tree_agent.cpp defines them.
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
