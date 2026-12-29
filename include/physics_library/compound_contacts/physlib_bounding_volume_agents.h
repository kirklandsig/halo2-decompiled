/* A bounding volume screens queries against the shape inside it. An overlap test stops at the volume.
   Closest points, contacts and casts test the inner shape only after the volume is hit. */

#ifndef PHYSLIB_BOUNDING_VOLUME_AGENTS_H
#define PHYSLIB_BOUNDING_VOLUME_AGENTS_H

#include "physlib_wrapper_agents.h"
#include "physlib_timer_marks.h"

/* Agents need only the two shape pointers of c_pair_shape in paired_shape.h. */
struct s_physlib_bounding_volume_shape
{
	char shape_base[0xc];
	void const *bounding_volume;
	void const *inner_shape;
};

/* The first pair sets early_out to request a stop. The collector ignores the bodies themselves. */
class c_physlib_flag_body_pair_collector : public c_physlib_collision_body_pair_collector
{
public:
	c_physlib_flag_body_pair_collector() { early_out = false; }
	virtual void add(s_physlib_child_query_body const *, s_physlib_child_query_body const *);
};

/* The cast collector saves the position and normal. The fourth component of position holds the
   separation at the start or the fraction of the path travelled for a hit along the way. */
struct s_physlib_point_contact
{
	__m128 position;
	__m128 normal;
};

/* Saves the first hit and replaces it only if the fourth position component is smaller.
   Each saved hit sets early_out to that component to limit the search.
   The bounding cast sends both starting contacts and hits along the path to this collector. */
class c_physlib_closest_point_collector : public c_physlib_collision_point_collector
{
public:
	enum { k_physlib_hit_distance_or_fraction_lane = 3 };

	c_physlib_closest_point_collector() : has_hit(false)
	{
		hit.position.m128_f32[k_physlib_hit_distance_or_fraction_lane] = FLT_MAX;
		early_out = FLT_MAX;
	}
	virtual void add(s_physlib_collision_point const *point)
	{
		if (!has_hit ||
			point->position.m128_f32[k_physlib_hit_distance_or_fraction_lane] <
				hit.position.m128_f32[k_physlib_hit_distance_or_fraction_lane])
		{
			has_hit = true;
			hit.position = point->position;
			hit.normal = point->normal;
			early_out = point->position.m128_f32[k_physlib_hit_distance_or_fraction_lane];
		}
	}

	bool has_hit;
	s_physlib_point_contact hit;
};

/* Handles a pair whose first body carries a bounding volume and the shape inside it. */
class c_physlib_bounding_volume_agent : public c_wrapper_pair_base
{
	typedef c_wrapper_pair_base c_physlib_agent_base;
public:
	c_physlib_bounding_volume_agent(s_physlib_child_query_body const *bounded_body,
		s_physlib_child_query_body const *other_body, s_physlib_dispatch *const *input, void *manager);

	/* Reports the bounding pair even if the inner shape misses. */
	virtual void get_penetrations(
		s_physlib_child_query_body const *bounded_body, void const *other_body, void const *input,
		void *collector);
	virtual void get_closest_points(
		s_physlib_child_query_body const *bounded_body, void const *other_body, void const *input,
		void *collector);

	/* Check the volume both at the start and along the path before casting the inner shape. */
	virtual void linear_cast(
		s_physlib_child_query_body const *bounded_body, void const *other_body, void const *input,
		void *collector, void *start_collector);
	virtual void process_collision(
		s_physlib_child_query_body const *bounded_body, void const *other_body, void const *input,
		void *collision_output);
	/* Releases the bounding agent and any inner agent before deleting itself. */
	virtual void cleanup();
	/* Reports whether the agent swaps the two bodies. */
	virtual void is_swapped(bool *result);

	/* Refresh the outer agent and any existing inner agent. */
	virtual void update_filter(
		s_physlib_child_query_body const *bounded_body, void const *other_body, void const *input);

	c_physlib_child_agent *bounding_agent;
	/* The agent for the inner shape, or null while there is none.
	   Collision steps, closest-point queries and casts create this agent on the first bounding volume hit,
	   reuse it on further hits and release it when the volume misses. */
	c_physlib_child_agent *inner_agent;
};

/* The bounded shape comes second. The agent swaps the bodies and returns hits in the caller's order.
   Casts reverse the path. Collision steps reverse only the normals of newly added contacts. */
class c_physlib_bounding_volume_agent_swapped : public c_physlib_bounding_volume_agent
{
public:
	c_physlib_bounding_volume_agent_swapped(s_physlib_child_query_body const *other_body,
		s_physlib_child_query_body const *bounded_body, s_physlib_dispatch *const *input, void *manager)
		: c_physlib_bounding_volume_agent(bounded_body, other_body, input, manager)
	{
	}
	virtual void get_penetrations(
		s_physlib_child_query_body const *other_body, void const *bounded_body, void const *input,
		void *collector);
	virtual void get_closest_points(
		s_physlib_child_query_body const *other_body, void const *bounded_body, void const *input,
		void *collector);
	virtual void linear_cast(
		s_physlib_child_query_body const *other_body, void const *bounded_body, void const *input,
		void *collector, void *start_collector);
	virtual void process_collision(
		s_physlib_child_query_body const *other_body, void const *bounded_body, void const *input,
		void *collision_output);
	virtual void is_swapped(bool *result);
	virtual void update_filter(
		s_physlib_child_query_body const *other_body, void const *bounded_body, void const *input);
};

/* Each factory returns a pair agent that initially has an agent for the bounding volume alone.
   It creates the agent for the inner shape when needed. The independent queries below use
   the same outer tests without keeping an agent. Swapped calls restore the original body order. */
c_physlib_bounding_volume_agent *__cdecl physlib_bounding_volume_agent_create(
	s_physlib_child_query_body const *bounded_body, s_physlib_child_query_body const *other_body,
	s_physlib_dispatch *const *input, void *manager);

/* Cast the inner shape only if the bounding volume hits the other body along the path or already
   touches it at the start. Pass the address of the dispatcher pointer at the start of the full
   linear cast query as input. start_collector may be null. */
void __cdecl physlib_bounding_volume_query_linear_cast(
	s_physlib_child_query_body const *bounded_body, s_physlib_child_query_body const *other_body,
	s_physlib_dispatch *const *input, void *collector, void *start_collector);

/* Find the closest points of the inner shape only if the other body overlaps the bounding volume. */
void __cdecl physlib_bounding_volume_query_closest_points(
	s_physlib_child_query_body const *bounded_body, s_physlib_child_query_body const *other_body,
	s_physlib_dispatch *const *input, void *collector);

/* Both penetration queries report only the bounding volume. */
void __cdecl physlib_bounding_volume_query_penetrations(
	s_physlib_child_query_body const *bounded_body, s_physlib_child_query_body const *other_body,
	s_physlib_dispatch *const *input, void *collector);
void __cdecl physlib_bounding_volume_query_penetrations_swapped(
	s_physlib_child_query_body const *other_body, s_physlib_child_query_body const *bounded_body,
	s_physlib_dispatch *const *input, c_physlib_collision_body_pair_collector *collector);

/* Find closest points or sweep the first shape against the second body's bounded shape.
   Both queries report hits in the caller's body order. The factory below creates an agent
   that accepts the same order. */
void __cdecl physlib_bounding_volume_query_closest_points_swapped(
	s_physlib_child_query_body const *other_body, s_physlib_child_query_body const *bounded_body,
	s_physlib_dispatch *const *input, c_physlib_collision_point_collector *collector);
void __cdecl physlib_bounding_volume_query_linear_cast_swapped(
	s_physlib_child_query_body const *other_body, s_physlib_child_query_body const *bounded_body,
	s_physlib_linear_cast_query const *input, c_physlib_collision_point_collector *collector,
	c_physlib_collision_point_collector *start_collector);
c_physlib_bounding_volume_agent *__cdecl physlib_bounding_volume_agent_create_swapped(
	s_physlib_child_query_body const *other_body, s_physlib_child_query_body const *bounded_body,
	s_physlib_dispatch *const *input, void *manager);

#endif
