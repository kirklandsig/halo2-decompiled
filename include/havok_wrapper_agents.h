#ifndef HAVOK_WRAPPER_AGENTS_H
#define HAVOK_WRAPPER_AGENTS_H
// Havok (third-party physics library): the agent for a shape that wraps a
// child shape (shape type 0x14). It keeps one agent, made for the wrapped
// child against the other side, and passes every query on to it with the
// wrapped side replaced by its child at the same key and placement.
#include "havok_multisphere_agents.h"
#include "havok_agent_table.h"
#include "pair_agent_base.h"

// The wrapper pairs share 0x2f4380. It tears down the reference before
// releasing the sized block with tag 0x1a. Their constructors name this
// base c_havok_agent_base.
class c_wrapper_pair_base : public c_havok_pair_agent_base
{
public:
	explicit c_wrapper_pair_base(void *manager) : c_havok_pair_agent_base(count_untouched), contact_manager(manager) {}
	void *contact_manager;
};

// retail table 0x412988
class c_havok_wrapper_agent : public c_wrapper_pair_base
{
	typedef c_wrapper_pair_base c_havok_agent_base;
public:
	c_havok_wrapper_agent(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *manager);
	virtual void get_penetrations(s_havok_child_query_body const *a, void const *b, void const *input, void *collector);
	virtual void get_closest_points(s_havok_child_query_body const *a, void const *b, void const *input, void *collector);
	virtual void linear_cast(s_havok_child_query_body const *a, void const *b, void const *input, void *collector, void *start_collector);
	virtual void process_collision(s_havok_child_query_body const *a, void const *b, void const *input, void *collector);
	// tells the child agent, then destroys itself (retail slot havok_transform_agent_cleanup)
	virtual void cleanup();
	// whether this is the kind used with the two bodies the other way round
	// (retail slot 0x2fe820)
	virtual void is_symmetric(bool *result);
	virtual void update_filter(s_havok_child_query_body const *a, void const *b, void const *input);

	c_havok_child_agent *agent;
};

// the same with the wrapping shape as the second body (retail table 0x4129a8)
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
	// retail slot havok_pair_agent_is_symmetric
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
