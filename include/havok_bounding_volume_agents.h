#ifndef HAVOK_BOUNDING_VOLUME_AGENTS_H
#define HAVOK_BOUNDING_VOLUME_AGENTS_H
// Havok (third-party physics library): the agents and queries for a shape inside a bounding volume (shape
// type 0x11). An agent keeps a child agent for the bounding volume and, while that volume is hit, another one
// for the shape inside it.
#include "havok_wrapper_agents.h"
#include "havok_timer_marks.h"

// a bounding volume and the shape inside it
struct s_havok_bounding_volume_shape
{
	char prefix[0xc];
	void const *bounding_volume;
	void const *child;
};

// Records only that some pair was found, by setting early_out.
class c_havok_flag_body_pair_collector : public c_havok_collision_body_pair_collector
{
public:
	c_havok_flag_body_pair_collector() { early_out = false; }
	virtual void add(s_havok_child_query_body const *a, s_havok_child_query_body const *b);
};

// a point found between two bodies: its position, with the distance in the fourth component, and its normal
struct s_havok_point_contact
{
	__m128 position;
	__m128 normal;
};

// Keeps the closest point found. early_out is its distance.
class c_havok_closest_point_collector : public c_havok_collision_point_collector
{
public:
	c_havok_closest_point_collector() : has_hit(false)
	{
		hit.position.m128_f32[3] = FLT_MAX;
		early_out = FLT_MAX;
	}
	virtual void add(s_havok_collision_point const *point)
	{
		if (!has_hit || point->position.m128_f32[3] < hit.position.m128_f32[3])
		{
			has_hit = true;
			hit.position = point->position;
			hit.normal = point->normal;
			early_out = point->position.m128_f32[3];
		}
	}

	bool has_hit;
	s_havok_point_contact hit;
};

// The agent of a pair whose first shape is the one inside a bounding volume.
class c_havok_bounding_volume_agent : public c_wrapper_pair_base
{
	typedef c_wrapper_pair_base c_havok_agent_base;
public:
	c_havok_bounding_volume_agent(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *manager);
	virtual void get_penetrations(s_havok_child_query_body const *a, void const *b, void const *input, void *collector);
	virtual void get_closest_points(s_havok_child_query_body const *a, void const *b, void const *input, void *collector);
	virtual void linear_cast(s_havok_child_query_body const *a, void const *b, void const *input, void *collector, void *start_collector);
	virtual void process_collision(s_havok_child_query_body const *a, void const *b, void const *input, void *collector);
	// cleans up both child agents, then deletes itself
	virtual void cleanup();
	// whether this is the kind used with the two bodies the other way round
	virtual void is_symmetric(bool *result);
	virtual void update_filter(s_havok_child_query_body const *a, void const *b, void const *input);

	c_havok_child_agent *bounding_agent;
	// null until the bounding volume is hit, and again once it is no longer hit
	c_havok_child_agent *child_agent;
};

// The agent of a pair whose second shape is the one inside a bounding volume. It swaps the two bodies when it
// is built and in every query, and turns the results back.
class c_havok_symmetric_bounding_volume_agent : public c_havok_bounding_volume_agent
{
public:
	c_havok_symmetric_bounding_volume_agent(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *manager)
		: c_havok_bounding_volume_agent(b, a, input, manager)
	{
	}
	virtual void get_penetrations(s_havok_child_query_body const *a, void const *b, void const *input, void *collector);
	virtual void get_closest_points(s_havok_child_query_body const *a, void const *b, void const *input, void *collector);
	virtual void linear_cast(s_havok_child_query_body const *a, void const *b, void const *input, void *collector, void *start_collector);
	virtual void process_collision(s_havok_child_query_body const *a, void const *b, void const *input, void *collector);
	virtual void is_symmetric(bool *result);
	virtual void update_filter(s_havok_child_query_body const *a, void const *b, void const *input);
};

// What the collision dispatcher calls: the two create functions make an agent, and the queries serve a pair
// that has none. The swapped functions take the bounded shape as the second body.
c_havok_bounding_volume_agent *__cdecl havok_bounding_volume_agent_create(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *manager);
void __cdecl havok_bounding_volume_query_linear_cast(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *collector, void *start_collector);
void __cdecl havok_bounding_volume_query_closest_points(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *collector);
void __cdecl havok_bounding_volume_query_penetrations(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *collector);
void __cdecl havok_bounding_volume_query_penetrations_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, c_havok_collision_body_pair_collector *collector);
void __cdecl havok_bounding_volume_query_closest_points_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, c_havok_collision_point_collector *collector);
void __cdecl havok_bounding_volume_query_linear_cast_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_linear_cast_query const *input, c_havok_collision_point_collector *collector, c_havok_collision_point_collector *start_collector);
c_havok_bounding_volume_agent *__cdecl havok_bounding_volume_agent_create_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *manager);

#endif
