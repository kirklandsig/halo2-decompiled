/* The physics library tests the child of a single-child wrapper (type 0x14) against the other body.
   A pair agent handles collision tests for two shapes. The wrapper's agent keeps the child's
   agent for later tests. The single queries below select a handler for each test.
   The child keeps the wrapper's placement and shape key. The key identifies the wrapper
   in its parent collection. A standalone wrapper has key -1.
   If only the second body is a wrapper, both kinds of test reverse the pair and restore
   the original order for the caller.
   If both bodies are wrappers, both kinds of test unwrap the first body first. */

#ifndef PHYSLIB_WRAPPER_AGENTS_H
#define PHYSLIB_WRAPPER_AGENTS_H

#include "physlib_multisphere_agents.h"
#include "physlib_agent_table.h"
#include "pair_agent_base.h"

/* The base of the wrapper agents below and of the agents in physlib_bounding_volume_agents.h.
   It keeps the contact manager of the pair.
   Wrapper agents share the deleting destructor of c_physlib_empty_pair_agent.
   It runs the destructor of c_physlib_reference_base before releasing the block using its stored
   size and tag 0x1a. */
class c_wrapper_pair_base : public c_physlib_pair_agent_base
{
public:
	explicit c_wrapper_pair_base(
		void *manager) : c_physlib_pair_agent_base(count_untouched), contact_manager(manager) {}
	void *contact_manager;
};

/* When the wrapper comes first, the pair reuses one child agent for all queries and contacts. */
class c_physlib_wrapper_agent : public c_wrapper_pair_base
{
	typedef c_wrapper_pair_base c_physlib_agent_base;
public:
	c_physlib_wrapper_agent(
		s_physlib_child_query_body const *wrapped_body, s_physlib_child_query_body const *other_body,
		s_physlib_dispatch *const *input, void *manager);
	virtual void get_penetrations(
		s_physlib_child_query_body const *wrapped_body, void const *other_body, void const *input,
		void *collector);
	virtual void get_closest_points(
		s_physlib_child_query_body const *wrapped_body, void const *other_body, void const *input,
		void *collector);

	/* Sweep the wrapped child against the other body and report hits along the path.
	   start_collector receives contacts at the start. It may be null if the caller only needs
	   hits along the path. */
	virtual void linear_cast(
		s_physlib_child_query_body const *wrapped_body, void const *other_body, void const *input,
		void *collector, void *start_collector);

	/* Append contacts to the collision output. */
	virtual void process_collision(
		s_physlib_child_query_body const *wrapped_body, void const *other_body, void const *input,
		void *contact_output);

	/* Release the child agent before deleting this pair. */
	virtual void cleanup();

	/* Write false for a pair in the original order. */
	virtual void is_swapped(bool *result);

	/* Pass the new collision filter to the child agent. */
	virtual void update_filter(
		s_physlib_child_query_body const *wrapped_body, void const *other_body, void const *input);

	c_physlib_child_agent *agent;
};

/* When the wrapper comes second, reverse the path for casts and return hits in the caller's order.
   Only contacts added by this child have their normals reversed. */
class c_physlib_wrapper_agent_swapped : public c_physlib_wrapper_agent
{
public:
	c_physlib_wrapper_agent_swapped(
		s_physlib_child_query_body const *other_body, s_physlib_child_query_body const *wrapped_body,
		s_physlib_dispatch *const *input, void *manager)
		: c_physlib_wrapper_agent(wrapped_body, other_body, input, manager)
	{
	}
	virtual void get_penetrations(
		s_physlib_child_query_body const *other_body, void const *wrapped_body, void const *input,
		void *collector);
	virtual void get_closest_points(
		s_physlib_child_query_body const *other_body, void const *wrapped_body, void const *input,
		void *collector);

	/* Sweep the other body against the wrapped child and report hits along the path.
	   start_collector receives contacts at the start. It may be null if the caller only needs
	   hits along the path. */
	virtual void linear_cast(
		s_physlib_child_query_body const *other_body, void const *wrapped_body, void const *input,
		void *collector, void *start_collector);

	/* Append contacts to the collision output. */
	virtual void process_collision(
		s_physlib_child_query_body const *other_body, void const *wrapped_body, void const *input,
		void *contact_output);

	/* Write true for a reversed pair. */
	virtual void is_swapped(bool *result);

	/* Pass the new collision filter to the child agent. */
	virtual void update_filter(
		s_physlib_child_query_body const *other_body, void const *wrapped_body, void const *input);
};

/* Test the wrapped child against the other body and report overlapping body pairs.
   The closest point query below reports points and normals instead.
   Each query selects a handler from the two shape types without creating a pair agent. */
void __cdecl physlib_wrapped_child_query_penetrations(
	s_physlib_child_query_body const *wrapped_body, s_physlib_child_query_body const *other_body,
	s_physlib_dispatch *const *input, void *collector);
void __cdecl physlib_wrapped_child_query_closest_points(
	s_physlib_child_query_body const *wrapped_body, s_physlib_child_query_body const *other_body,
	s_physlib_dispatch *const *input, void *collector);

/* Moves the wrapped child along the path in the query and tests it against the other body on the way.
   collector receives the hits along the path and start_collector the contacts at its start.
   start_collector may be null.
   input points to the dispatcher field at the start of the full linear cast query. */
void __cdecl physlib_wrapped_child_query_linear_cast(
	s_physlib_child_query_body const *wrapped_body, s_physlib_child_query_body const *other_body,
	s_physlib_dispatch *const *input, void *collector, void *start_collector);

/* Create a pair agent that keeps the child agent for subsequent tests. */
c_physlib_wrapper_agent *__cdecl physlib_wrapped_child_agent_create(
	s_physlib_child_query_body const *wrapped_body, s_physlib_child_query_body const *other_body,
	s_physlib_dispatch *const *input, void *manager);

/* Test the first body against the child of the second body and report results in the caller's order.
   The overlap query swaps each pair back. The closest point query moves each point to the opposite
   surface and reverses its normal. The sweep reverses the path and converts hit positions back. */
void __cdecl physlib_wrapped_child_query_penetrations_swapped(
	s_physlib_child_query_body const *other_body, s_physlib_child_query_body const *wrapped_body,
	s_physlib_dispatch *const *input, c_physlib_collision_body_pair_collector *collector);
void __cdecl physlib_wrapped_child_query_closest_points_swapped(
	s_physlib_child_query_body const *other_body, s_physlib_child_query_body const *wrapped_body,
	s_physlib_dispatch *const *input, c_physlib_collision_point_collector *collector);
void __cdecl physlib_wrapped_child_query_linear_cast_swapped(
	s_physlib_child_query_body const *other_body, s_physlib_child_query_body const *wrapped_body,
	s_physlib_linear_cast_query const *input, c_physlib_collision_point_collector *collector,
	c_physlib_collision_point_collector *start_collector);

/* Create the pair agent for a wrapper supplied as the second body. */
c_physlib_wrapper_agent *__cdecl physlib_wrapped_child_agent_create_swapped(
	s_physlib_child_query_body const *other_body, s_physlib_child_query_body const *wrapped_body,
	s_physlib_dispatch *const *input, void *manager);

#endif
