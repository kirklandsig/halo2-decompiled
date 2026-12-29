/* In the physics library, a collision agent answers the collision queries of one pair of bodies. The agents here pair a
   shape with a tree of child shapes. The tree search selects candidate children. The agents keep an agent for each
   candidate and pass the queries on to it.
   c_bounded_pair_queries takes the tree as the second body. The reversed agents get it as the first body, put
   it second for the query and restore the original order in the results. */

#ifndef BOUNDED_PAIR_QUERIES_H
#define BOUNDED_PAIR_QUERIES_H

#include "physlib_bounded_pair_agent.h"
#include "physlib_pair_order.h"
#include "physlib_agent_queries.h"
#include "layout_checks.h"

/* The query methods expect the array pointer and count at the same offsets as in c_physlib_part_agent_list. */
CHECK_LAYOUT(offsetof(c_physlib_bounded_pair_agent, elements) == offsetof(c_physlib_part_agent_list, children.data));
CHECK_LAYOUT(offsetof(c_physlib_bounded_pair_agent, elements) + offsetof(s_physlib_child_agent_array, size) ==
	offsetof(c_physlib_part_agent_list, children.size));
CHECK_SIZE(s_physlib_child_agent_entry, sizeof(s_physlib_part_agent_entry));

/* Runs the queries of an agent whose second body holds the tree. Its base, the bounded pair agent, keeps the
   child agents and remembers the bounds of its last search. A query reports each hit to collector, an object of
   the caller's, while process_collision appends contacts to the list in collision_output.
   The ordinary agent for two MOPP shapes derives from this class (a MOPP stores a collision tree as a sequence of
   commands), and so do the reversed agents below and the convex welder, an agent for a tree inside a wrapper shape.
   The methods call the code through query views, which read the same child list by the layouts checked above. */
class __declspec(novtable) c_bounded_pair_queries : public c_physlib_bounded_pair_agent
{
public:
	c_bounded_pair_queries(long manager) : c_physlib_bounded_pair_agent(manager) {}

	/* Reports overlapping children of the tree to collector, which can stop the search after any child. */
	virtual void get_penetrations(void const *other_body, void const *tree_body, void const *input, void *collector)
	{
		((c_physlib_tree_penetration_query *)this)->physlib_tree_agent_penetrations(other_body, tree_body, input,
			collector);
	}

	/* Reports the closest points between the other body and the candidate children. */
	virtual void get_closest_points(void const *other_body, void const *tree_body, void const *input,
		void *collector)
	{
		((c_physlib_tree_closest_points *)this)->physlib_tree_agent_closest_points(other_body, tree_body, input,
			collector);
	}

	/* Sweeps the moving shape against the candidate children of the tree and sends hits along
	   the path to collector. The optional start_collector receives contacts within tolerance
	   at the start of the sweep. */
	virtual void linear_cast(void const *other_body, void const *tree_body, void const *input,
		void *collector, void *start_collector)
	{
		((c_physlib_tree_linear_cast *)this)->physlib_tree_agent_linear_cast(other_body, tree_body, input,
			collector, start_collector);
	}

	/* Appends the child agents' contacts with the other body. It refreshes the child list
	   unless it can reuse the previous search. */
	virtual void process_collision(void const *other_body, void const *tree_body, void const *input,
		s_physlib_collision_output *collision_output)
	{
		((c_physlib_tree_contact_view *)this)->physlib_tree_agent_collect_contacts(other_body, tree_body, input,
			collision_output);
	}

	/* Releases the child agents, then deletes this agent. */
	virtual void cleanup() { physlib_tree_agent_cleanup(); }

	/* Tells whether the agent exchanges the two bodies. This one does not. */
	virtual void is_swapped(bool *result) { *result = false; }

	/* Checks each child against the changed collision filter. Accepted children get a new or refreshed agent,
	   rejected ones the shared empty agent. The child keys stay the same.
	   The parameter types are those of the reversed agent, which gets the tree first. Here it comes second. */
	virtual void update_filter(s_physlib_tree_body_view const *other_body, s_physlib_tree_type_view **tree_body,
		s_physlib_tree_filter_context const *context)
	{
		physlib_tree_agent_update_filter((s_physlib_tree_type_view **)other_body,
			(s_physlib_tree_body_view const *)tree_body, context);
	}
};

/* The agent for a pair whose first body holds the tree. It exchanges the bodies for the query and restores their
   order in the hits. */
class c_physlib_reversed_bounded_agent : public c_bounded_pair_queries
{
public:
	c_physlib_reversed_bounded_agent(long manager) : c_bounded_pair_queries(manager) {}

	virtual void get_penetrations(void const *tree_body, void const *other_body, void const *input,
		void *collector);
	virtual void get_closest_points(void const *tree_body, void const *other_body, void const *input,
		void *collector);
	virtual void linear_cast(void const *tree_body, void const *other_body, void const *input,
		void *collector, void *start_collector);
	virtual void process_collision(void const *tree_body, void const *other_body, void const *input,
		s_physlib_collision_output *collision_output);

	virtual void is_swapped(bool *result) { c_physlib_pair_order_query::physlib_pair_agent_is_swapped(result); }

	virtual void update_filter(s_physlib_tree_body_view const *tree_body, s_physlib_tree_type_view **other_body,
		s_physlib_tree_filter_context const *context);

protected:
	/* Forward to the ordinary agent after the reversed query has exchanged the bodies. */
	void physlib_tree_agent_penetrations(void const *other_body, void const *tree_body, void const *input,
		void *collector)
	{
		c_bounded_pair_queries::get_penetrations(other_body, tree_body, input, collector);
	}

	void physlib_tree_agent_closest_points(void const *other_body, void const *tree_body, void const *input,
		void *collector)
	{
		c_bounded_pair_queries::get_closest_points(other_body, tree_body, input, collector);
	}

	void physlib_tree_agent_linear_cast(void const *other_body, void const *tree_body, void const *input,
		void *collector, void *start_collector)
	{
		c_bounded_pair_queries::linear_cast(other_body, tree_body, input, collector, start_collector);
	}

	void physlib_tree_agent_collect_contacts(void const *other_body, void const *tree_body, void const *input,
		s_physlib_collision_output *collision_output)
	{
		c_bounded_pair_queries::process_collision(other_body, tree_body, input, collision_output);
	}
};

/* Searches the first of two MOPP shapes. The agent factory chooses this agent when the first tree has at least
   as many bytes of commands as the second.
   Queries without an agent always search the second tree. */
class c_physlib_mopp_pair_agent_swapped : public c_physlib_reversed_bounded_agent
{
public:
	c_physlib_mopp_pair_agent_swapped(long manager) : c_physlib_reversed_bounded_agent(manager) {}

	virtual void get_penetrations(void const *tree_body, void const *other_body, void const *input,
		void *collector);
	virtual void get_closest_points(void const *tree_body, void const *other_body, void const *input,
		void *collector);
	virtual void linear_cast(void const *tree_body, void const *other_body, void const *input,
		void *collector, void *start_collector);
};

/* The base of the reversed welders, the agents for a tree inside a wrapper shape. The wrapper comes first.
   When the collision filter changes, the agent reaches the tree through the wrapper. */
class __declspec(novtable) c_reversed_bounded_wrapper : public c_physlib_reversed_bounded_agent
{
public:
	c_reversed_bounded_wrapper(long manager) : c_physlib_reversed_bounded_agent(manager) {}

	virtual void update_filter(s_physlib_tree_body_view const *wrapper_body, s_physlib_tree_type_view **other_body,
		s_physlib_tree_filter_context const *context)
	{
		physlib_reversed_welder_update_filter(wrapper_body, other_body, context);
	}
};

#endif
