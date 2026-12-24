#ifndef HAVOK_BOUNDING_VOLUME_AGENTS_H
#define HAVOK_BOUNDING_VOLUME_AGENTS_H
// Havok (third-party physics library): the agent for a shape with a bounding
// volume (shape type 0x11). It keeps an agent for the bounding volume and,
// while that volume overlaps the other side, one for the shape inside it.
#include "havok_wrapper_agents.h"
#include "havok_timer_marks.h"

// a shape inside a bounding volume: the volume at +0xc, the shape at +0x10
struct s_havok_bounding_volume_shape
{
	char prefix[0xc];
	void const *bounding_volume;
	void const *child;
};

// records only that some pair was found (retail table 0x4129cc)
class c_havok_flag_body_pair_collector : public c_havok_collision_body_pair_collector
{
public:
	c_havok_flag_body_pair_collector() { early_out = false; }
	virtual void add(s_havok_child_query_body const *a, s_havok_child_query_body const *b);
};

// the position (w = distance) and normal of a point
struct s_havok_point_contact
{
	__m128 position;
	__m128 normal;
};

// keeps the closest point found (retail table 0x4129d4)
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

// retail table 0x4129dc
class c_havok_bounding_volume_agent : public c_wrapper_pair_base
{
	typedef c_wrapper_pair_base c_havok_agent_base;
public:
	c_havok_bounding_volume_agent(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *manager);
	virtual void get_penetrations(s_havok_child_query_body const *a, void const *b, void const *input, void *collector);
	virtual void get_closest_points(s_havok_child_query_body const *a, void const *b, void const *input, void *collector);
	virtual void linear_cast(s_havok_child_query_body const *a, void const *b, void const *input, void *collector, void *start_collector);
	virtual void process_collision(s_havok_child_query_body const *a, void const *b, void const *input, void *collector);
	// tells both agents, then destroys itself (retail 0x2e6d40)
	virtual void cleanup();
	// retail slot 0x2fe820
	virtual void is_symmetric(bool *result);
	virtual void update_filter(s_havok_child_query_body const *a, void const *b, void const *input);

	c_havok_child_agent *bounding_agent;
	c_havok_child_agent *child_agent;
};

// the same with the bounded shape as the second body (retail table 0x412a30)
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
	// retail slot havok_pair_agent_is_symmetric
	virtual void is_symmetric(bool *result);
	virtual void update_filter(s_havok_child_query_body const *a, void const *b, void const *input);
};

c_havok_bounding_volume_agent *__cdecl havok_bounding_volume_agent_create(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *manager);
void __cdecl havok_bounding_volume_query_linear_cast(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *collector, void *start_collector);
void __cdecl havok_bounding_volume_query_closest_points(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *collector);
void __cdecl havok_bounding_volume_query_penetrations(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *collector);
void __cdecl havok_bounding_volume_query_penetrations_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, c_havok_collision_body_pair_collector *collector);
void __cdecl havok_bounding_volume_query_closest_points_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, c_havok_collision_point_collector *collector);
void __cdecl havok_bounding_volume_query_linear_cast_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_linear_cast_query const *input, c_havok_collision_point_collector *collector, c_havok_collision_point_collector *start_collector);
c_havok_bounding_volume_agent *__cdecl havok_bounding_volume_agent_create_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *manager);
#endif
