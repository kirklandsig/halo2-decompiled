/* A tree collision agent caches its last search box and keeps one agent per candidate child.
   Children rejected by the collision filter share an empty agent. */

#ifndef HAVOK_BOUNDED_PAIR_AGENT_H
#define HAVOK_BOUNDED_PAIR_AGENT_H

#include "pair_agent_allocation.h"
#include "havok_sized_reference.h"
#include <xmmintrin.h>

#ifndef k_havok_array_unowned_flag
#define k_havok_array_unowned_flag 0x80000000
#endif
#ifndef k_havok_array_capacity_mask
#define k_havok_array_capacity_mask 0x7fffffff
#endif

/* The tree agent pairs this child key with the agent that tests the child. */
struct s_havok_child_agent_entry
{
	long key;
	long value_4;  /* Copied along with the child key. */
	long agent;  /* Address of the child agent or the shared empty agent. */
};

/* The high bit of the capacity marks storage that the array does not own. */
struct s_havok_child_agent_array
{
	enum { _havok_memory_tag_array = 0x12 };

	s_havok_child_agent_entry *data;
	long size;
	unsigned long capacity_and_flags;

	s_havok_child_agent_array() : data(0), size(0), capacity_and_flags(k_havok_array_unowned_flag) {}
	~s_havok_child_agent_array()
	{
		if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
		{
			g_havok_block_allocator->release_block(data,
				(capacity_and_flags & k_havok_array_capacity_mask) * sizeof(s_havok_child_agent_entry),
				_havok_memory_tag_array);
		}
	}
};

/* The array returns its initial stack block on destruction, even if it has grown into another block. */
struct s_havok_stack_child_agents : s_havok_child_agent_array
{
	s_havok_child_agent_entry *stack_block;
	long stack_capacity;  /* Entries reserved in the original stack block. */

	s_havok_stack_child_agents(long capacity);
	~s_havok_stack_child_agents();
};

/* Selects ascending unsigned key order for the tree search. */
struct s_havok_child_key_order
{
};

/* Sorts keys[low] to keys[high], both included, in ascending order. */
void __cdecl havok_child_keys_sort_range(unsigned long *keys, int low, int high, s_havok_child_key_order order);

/* The part of the agent that is destroyed after the child array is freed. It is a class of its own to match
   the original's code. The constructor does not set the reference count. */
class c_havok_tree_agent_base : public c_sized_reference_base
{
public:
	c_havok_tree_agent_base(long manager)
		: c_sized_reference_base(c_havok_referenced_object::preserve_reference()), contact_manager(manager) {}

	/* Each child agent receives the pair's contact manager. */
	long contact_manager;
};

struct s_havok_tree_type_view;
struct s_havok_tree_body_view;
struct s_havok_tree_filter_context;

/* The pair owns the child agents and remembers the search bounds in the tree frame. */
class c_havok_bounded_pair_agent : public c_havok_tree_agent_base
{
public:
	enum { _havok_memory_tag_pair_agent = 0x1a };
	REFERENCED_NEW_WITH_RELEASE(_havok_memory_tag_pair_agent, s_havok_pair_agent_block, havok_pair_agent_free_block)

	s_havok_child_agent_array elements;
	/* Both corners start at the largest float to force the first search. With reuse enabled, an overlap
	   query skips the search if neither corner has moved more than half the tolerance on any axis. */
	__m128 minimum;
	__m128 maximum;

	c_havok_bounded_pair_agent(long manager);
	~c_havok_bounded_pair_agent();
	/* Releases the agent of each child, then destroys this agent. */
	void havok_tree_agent_cleanup();

	/* Keeps the child keys and creates, refreshes or releases their agents when the collision filter changes. */
	void havok_tree_agent_update_filter(
		s_havok_tree_type_view **other, s_havok_tree_body_view const *tree_body,
		s_havok_tree_filter_context const *context);

	/* These two calls unwrap the tree before updating the filter, one for each body order. */
	void havok_reversed_welder_update_filter(
		s_havok_tree_body_view const *wrapper_body, s_havok_tree_type_view **other,
		s_havok_tree_filter_context const *context);
	void havok_welder_update_filter(
		s_havok_tree_type_view **other, s_havok_tree_body_view const *wrapper_body,
		s_havok_tree_filter_context const *context);

#if GAME_BUILD
	/* The port calls these seven entries through the agent's virtual table. They follow the destructor
	   in the original table. havok_tree_agent.cpp defines them. The tree comes second. */
	virtual void get_penetrations(
		void const *other_body, void const *tree_body, void const *input, void *collector);
	virtual void get_closest_points(
		void const *other_body, void const *tree_body, void const *input, void *collector);
	/* The optional start collector receives contacts at the initial position. */
	virtual void linear_cast(
		void const *other_body, void const *tree_body, void const *input, void *collector,
		void *start_collector);
	virtual void process_collision(
		void const *other_body, void const *tree_body, void const *input,
		struct s_havok_collision_output *collector);
	virtual void cleanup();
	virtual void is_swapped(bool *result);
	/* This entry casts both arguments back to the types used by havok_tree_agent_update_filter. */
	virtual void update_filter(
		s_havok_tree_body_view const *other_body, s_havok_tree_type_view **tree_body,
		s_havok_tree_filter_context const *context);
#endif
};

#endif
