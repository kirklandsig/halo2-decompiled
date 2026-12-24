// Havok collision agents for shape type 0x14 test the wrapper's single child against the other body.
// The child keeps the wrapper's placement and key. If the wrapper comes second, the symmetric
// agent reverses the pair for the test and restores the original order for the caller.

#ifndef HAVOK_WRAPPER_AGENTS_H
#define HAVOK_WRAPPER_AGENTS_H

#include "havok_multisphere_agents.h"
#include "havok_agent_table.h"
#include "pair_agent_base.h"

// Wrapper agents share the deleting destructor of c_havok_empty_pair_agent.
// It destroys the reference before releasing the block using its stored size and tag 0x1a.
class c_wrapper_pair_base : public c_havok_pair_agent_base
{
public:
	explicit c_wrapper_pair_base(void *manager) : c_havok_pair_agent_base(count_untouched), contact_manager(manager) {}
	void *contact_manager;
};

// The original table at 0x412988 handles pairs with the wrapper first.
class c_havok_wrapper_agent : public c_wrapper_pair_base
{
	typedef c_wrapper_pair_base c_havok_agent_base;
public:
	c_havok_wrapper_agent(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *manager);
	virtual void get_penetrations(s_havok_child_query_body const *a, void const *b, void const *input, void *collector);
	virtual void get_closest_points(s_havok_child_query_body const *a, void const *b, void const *input, void *collector);
	virtual void linear_cast(s_havok_child_query_body const *a, void const *b, void const *input, void *collector, void *start_collector);
	virtual void process_collision(s_havok_child_query_body const *a, void const *b, void const *input, void *collector);
	// The original table uses havok_transform_agent_cleanup to release the child agent first.
	virtual void cleanup();
	// This slot shares the code that returns false in c_havok_stream_writer::query.
	virtual void is_symmetric(bool *result);
	virtual void update_filter(s_havok_child_query_body const *a, void const *b, void const *input);

	c_havok_child_agent *agent;
};

// The original table at 0x4129a8 handles pairs with the wrapper second.
class c_havok_symmetric_wrapper_agent : public c_havok_wrapper_agent
{
public:
	c_havok_symmetric_wrapper_agent(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *manager)
		: c_havok_wrapper_agent(b, a, input, manager)
	{
	}
	virtual void get_penetrations(s_havok_child_query_body const *a, void const *b, void const *input, void *collector);
	virtual void get_closest_points(s_havok_child_query_body const *a, void const *b, void const *input, void *collector);
	virtual void linear_cast(s_havok_child_query_body const *a, void const *b, void const *input, void *collector, void *start_collector);
	virtual void process_collision(s_havok_child_query_body const *a, void const *b, void const *input, void *collector);
	// This slot uses havok_pair_agent_is_symmetric to report the reversed order.
	virtual void is_symmetric(bool *result);
	virtual void update_filter(s_havok_child_query_body const *a, void const *b, void const *input);
};

void __cdecl havok_wrapped_child_query_penetrations(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *collector);
void __cdecl havok_wrapped_child_query_closest_points(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *collector);
void __cdecl havok_wrapped_child_query_linear_cast(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *collector, void *start_collector);
c_havok_wrapper_agent *__cdecl havok_wrapped_child_agent_create(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *manager);
void __cdecl havok_wrapped_child_query_penetrations_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, c_havok_collision_body_pair_collector *collector);
void __cdecl havok_wrapped_child_query_closest_points_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, c_havok_collision_point_collector *collector);
void __cdecl havok_wrapped_child_query_linear_cast_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_linear_cast_query const *input, c_havok_collision_point_collector *collector, c_havok_collision_point_collector *start_collector);
c_havok_wrapper_agent *__cdecl havok_wrapped_child_agent_create_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *manager);
void __cdecl havok_wrapped_child_agent_register(s_havok_collision_dispatcher *table);
#endif
