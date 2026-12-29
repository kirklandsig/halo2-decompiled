/* The collision agent for a pair of bodies whose second shape is a tree. An agent is the object that answers
   the collision queries of one pair and finds its contacts. A tree is a shape with many child shapes, which
   it finds by searching a box. Start at c_physlib_bounded_pair_agent.
   The agent caches its last search box and keeps one agent per candidate child.
   Children rejected by the collision filter share an empty agent.
   Each key identifies a child shape in the tree. Queries report hits to collectors.
   Collision updates append contacts to a shared list. */

#ifndef PHYSLIB_BOUNDED_PAIR_AGENT_H
#define PHYSLIB_BOUNDED_PAIR_AGENT_H

#include "pair_agent_allocation.h"
#include "physlib_sized_reference.h"
#include "physics_allocator.h"
#include "physlib_virtual_methods.h"
#include <xmmintrin.h>

/* The tree agent keeps each candidate child's key and agent address here. It stores the address as a long.
   Penetration queries call the agent through s_physlib_overlap_agent_entry. The other queries use
   s_physlib_part_agent_entry. */
struct s_physlib_child_agent_entry
{
	long key;
	long unused_word;  /* No code here sets or reads it. Copies of the whole entry carry it along. */
	long agent;  /* Address of the child agent or the shared empty agent. */
};

/* The high bit of the capacity marks storage that the array does not own. */
struct s_physlib_child_agent_array
{
	s_physlib_child_agent_entry *data;
	long size;
	unsigned long capacity_and_flags;

	s_physlib_child_agent_array() : data(0), size(0), capacity_and_flags(k_physlib_array_unowned_flag) {}
	~s_physlib_child_agent_array()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			g_physlib_block_allocator->release_block(data,
				(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(s_physlib_child_agent_entry),
				k_physlib_array_block_tag);
		}
	}
};

/* A temporary array on the allocator's stack, in which an update builds the new list of child agents.
   The array returns its initial stack block on destruction, even if it has grown into another block. */
struct s_physlib_stack_child_agents : s_physlib_child_agent_array
{
	s_physlib_child_agent_entry *stack_block;
	long stack_capacity;  /* Entries reserved in the original stack block. */

	s_physlib_stack_child_agents(long capacity);
	~s_physlib_stack_child_agents();
};

/* An empty argument of the key sort below. The sort only passes it on and always puts the unsigned keys in
   ascending order. The merge of the new keys with the old agents needs that order. */
struct s_physlib_child_key_order
{
};

/* Sorts keys[low] to keys[high], both included, in ascending order. */
void __cdecl physlib_child_keys_sort_range(unsigned long *keys, int low, int high, s_physlib_child_key_order order);

/* The base of the tree agent and of the capsule pair agent. It holds the reference header and the pair's contact
   manager, as c_physlib_pair_agent_with_contact_manager in pair_agent_base.h does for other agents. It is a class of
   its own to match the original's code. In the tree agent it is destroyed after the child array is freed. The
   constructor does not set the reference count. */
class c_physlib_agent_with_contact_manager : public c_sized_reference_base
{
public:
	c_physlib_agent_with_contact_manager(long manager)
		: c_sized_reference_base(c_physlib_referenced_object::preserve_reference()), contact_manager(manager) {}

	/* Each child agent receives the pair's contact manager. */
	long contact_manager;
};

struct s_physlib_tree_type_view;
struct s_physlib_tree_body_view;
struct s_physlib_tree_filter_context;

/* The pair owns the child agents and remembers the search bounds in the tree frame. */
class c_physlib_bounded_pair_agent : public c_physlib_agent_with_contact_manager
{
public:
	PHYSLIB_REFERENCED_NEW(k_physlib_pair_agent_memory_class)

	s_physlib_child_agent_array elements;
	/* Both corners start at the largest float to force the first search. With reuse enabled, an overlap
	   query skips the search if neither corner has moved more than half the tolerance on any axis. */
	__m128 minimum;
	__m128 maximum;

	c_physlib_bounded_pair_agent(long manager);
	~c_physlib_bounded_pair_agent();
	/* Releases the agent of each child, then destroys this agent. */
	void physlib_tree_agent_cleanup();

	/* Keeps the child keys and creates, refreshes or releases their agents when the collision filter changes.
	   Here and in the two calls below, other points to the first field of the other body.
	   That field holds the shape pointer. */
	void physlib_tree_agent_update_filter(
		s_physlib_tree_type_view **other, s_physlib_tree_body_view const *tree_body,
		s_physlib_tree_filter_context const *context);

	/* Update the child agents after a filter change by unwrapping the tree. A welder is the collision
	   agent for a wrapped tree. The reversed call takes the wrapper first and the other takes it second. */
	void physlib_reversed_welder_update_filter(
		s_physlib_tree_body_view const *wrapper_body, s_physlib_tree_type_view **other,
		s_physlib_tree_filter_context const *context);
	void physlib_welder_update_filter(
		s_physlib_tree_type_view **other, s_physlib_tree_body_view const *wrapper_body,
		s_physlib_tree_filter_context const *context);

	PHYSLIB_AGENT_METHODS /* the tree is the second body */
};

#endif
