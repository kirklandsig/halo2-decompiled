/* Collision queries report overlapping pairs or contact points to collectors.
   When a query swaps the two bodies, a flip collector restores the caller's order. */

#ifndef HAVOK_FLIP_COLLECTORS_H
#define HAVOK_FLIP_COLLECTORS_H
#include "havok_referenced_objects.h"
#include <float.h>
#include <xmmintrin.h>

struct s_havok_child_query_body;
struct s_havok_sphere_capsule_body;

/* The fourth position component holds the signed separation for closest points and initial contacts,
   or the path fraction for a sweep hit. The normal points from body B to body A. */
struct s_havok_collision_point
{
	__m128 position;
	__m128 normal;
	s_havok_child_query_body const *body_a;
	s_havok_child_query_body const *body_b;
};

/* An overlap collector sets early_out to stop the search after a pair. */
class c_havok_collision_body_pair_collector
{
public:
	static void operator delete(void *block)
	{
		g_havok_block_allocator->release_block(block, sizeof(c_havok_collision_body_pair_collector),
			k_havok_pair_agent_memory_class);
	}
	c_havok_collision_body_pair_collector() : early_out(false) {}
	virtual ~c_havok_collision_body_pair_collector() {}

	virtual void add(s_havok_child_query_body const *body_a, s_havok_child_query_body const *body_b) = 0;
	void add_pair(s_havok_sphere_capsule_body const *body_a, s_havok_sphere_capsule_body const *body_b)
	{
		add((s_havok_child_query_body const *)body_a, (s_havok_child_query_body const *)body_b);
	}

	bool early_out;
};

/* A point collector can shorten the search by lowering its distance or path fraction limit. */
class c_havok_collision_point_collector
{
public:
	static void operator delete(void *block)
	{
		g_havok_block_allocator->release_block(block, sizeof(c_havok_collision_point_collector),
			k_havok_pair_agent_memory_class);
	}
	c_havok_collision_point_collector() : early_out(FLT_MAX) {}
	virtual ~c_havok_collision_point_collector() {}

	/* Copy any hit to be kept. A flip collector passes the address of a temporary point. */
	virtual void add(s_havok_collision_point const *hit) = 0;

	float early_out; /* FLT_MAX until the collector sets a limit. */
};

/* Reverse each pair before forwarding it. This collector does not copy back the caller's stop flag. */
class c_havok_flip_body_pair_collector : public c_havok_collision_body_pair_collector
{
public:
	c_havok_flip_body_pair_collector(c_havok_collision_body_pair_collector *destination)
		: collector(destination) {}
	c_havok_flip_body_pair_collector(void *destination)
		: collector((c_havok_collision_body_pair_collector *)destination) {}
	c_havok_flip_body_pair_collector(long destination)
		: collector((c_havok_collision_body_pair_collector *)destination) {}

	virtual void add(s_havok_child_query_body const *body_a, s_havok_child_query_body const *body_b);

	c_havok_collision_body_pair_collector *collector;
};

/* Swap the two bodies of a closest point back before forwarding it. The reported point lies on body B of
   the swapped query. Move it along the normal to the other body, reverse the normal and copy back the
   caller's limit. */
class c_havok_flip_point_collector : public c_havok_collision_point_collector
{
public:
	c_havok_flip_point_collector(c_havok_collision_point_collector *destination)
		: collector(destination) {}
	c_havok_flip_point_collector(void *destination)
		: collector((c_havok_collision_point_collector *)destination) {}

	virtual void add(s_havok_collision_point const *hit);

	c_havok_collision_point_collector *collector;
};

/* Swap the two bodies of a cast hit back before forwarding it. The swapped query moves the other body
   along the reversed path. To undo that, add the original cast displacement times the fourth position
   component, reverse the normal and copy back the limit. Even the starting contact uses this calculation
   with its signed separation. */
class c_havok_flip_cast_collector : public c_havok_collision_point_collector
{
public:
	c_havok_flip_cast_collector(__m128 const &displacement, c_havok_collision_point_collector *destination)
		: displacement(displacement), collector(destination)
	{
	}
	c_havok_flip_cast_collector(__m128 const &displacement, void *destination)
		: displacement(displacement), collector((c_havok_collision_point_collector *)destination)
	{
	}
	c_havok_flip_cast_collector(__m128 const &displacement, long destination)
		: displacement(displacement), collector((c_havok_collision_point_collector *)destination)
	{
	}
	virtual void add(s_havok_collision_point const *hit);

	__m128 displacement; /* Full displacement in the original query. */
	c_havok_collision_point_collector *collector;
};

#endif
