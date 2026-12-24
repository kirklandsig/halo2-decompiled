// Collision queries report overlapping pairs or contact points to collectors.
// When a query swaps the two bodies, a flip collector restores the caller's order.
#ifndef HAVOK_FLIP_COLLECTORS_H
#define HAVOK_FLIP_COLLECTORS_H
#include "havok_referenced_objects.h"
#include <float.h>
#include <xmmintrin.h>

struct s_havok_child_query_body;
struct s_havok_sphere_capsule_body;

// The fourth position component holds the signed separation for closest points or the path fraction
// for a cast hit. The normal points from body B to body A.
struct s_havok_collision_point
{
	__m128 position;
	__m128 normal;
	s_havok_child_query_body const *body_a;
	s_havok_child_query_body const *body_b;
};

// An overlap collector can stop the search after a pair. Its virtual table is at 0x455580.
class c_havok_collision_body_pair_collector
{
public:
	static void operator delete(void *block)
	{
		g_havok_block_allocator->release_block(block, sizeof(c_havok_collision_body_pair_collector), 0x1a);
	}
	c_havok_collision_body_pair_collector() : early_out(false) {}
	virtual ~c_havok_collision_body_pair_collector() {}
	virtual void add(s_havok_child_query_body const *a, s_havok_child_query_body const *b) = 0;
	void add_pair(s_havok_sphere_capsule_body const *a, s_havok_sphere_capsule_body const *b)
	{
		add((s_havok_child_query_body const *)a, (s_havok_child_query_body const *)b);
	}

	union { bool early_out; bool can_stop_early; };
};

// A point collector can shorten the search by lowering its limit. Its virtual table is at 0x453b70.
class c_havok_collision_point_collector
{
public:
	static void operator delete(void *block)
	{
		g_havok_block_allocator->release_block(block, sizeof(c_havok_collision_point_collector), 0x1a);
	}
	c_havok_collision_point_collector() : early_out(FLT_MAX) {}
	virtual ~c_havok_collision_point_collector() {}
	virtual void add(s_havok_collision_point const *point) = 0;

	float early_out;
};

// This collector reverses each pair before forwarding it. Its virtual table is at 0x412980.
class c_havok_flip_body_pair_collector : public c_havok_collision_body_pair_collector
{
public:
	c_havok_flip_body_pair_collector(c_havok_collision_body_pair_collector *collector_) : collector(collector_) {}
	c_havok_flip_body_pair_collector(void *collector_) : collector((c_havok_collision_body_pair_collector *)collector_) {}
	c_havok_flip_body_pair_collector(long collector_) : collector((c_havok_collision_body_pair_collector *)collector_) {}
	virtual void add(s_havok_child_query_body const *a, s_havok_child_query_body const *b);

	c_havok_collision_body_pair_collector *collector;
};

// This collector moves the point along the normal and reverses the normal. Its virtual table is at 0x412970.
class c_havok_flip_point_collector : public c_havok_collision_point_collector
{
public:
	c_havok_flip_point_collector(c_havok_collision_point_collector *collector_) : collector(collector_) {}
	c_havok_flip_point_collector(void *collector_) : collector((c_havok_collision_point_collector *)collector_) {}
	virtual void add(s_havok_collision_point const *point);

	c_havok_collision_point_collector *collector;
};

// For a cast, the point moves along the cast direction. The virtual table is at 0x412978.
class c_havok_flip_cast_collector : public c_havok_collision_point_collector
{
public:
	c_havok_flip_cast_collector(__m128 const &direction_, c_havok_collision_point_collector *collector_)
		: direction(direction_), collector(collector_)
	{
	}
	c_havok_flip_cast_collector(__m128 const &direction_, void *collector_)
		: direction(direction_), collector((c_havok_collision_point_collector *)collector_)
	{
	}
	c_havok_flip_cast_collector(__m128 const &direction_, long collector_)
		: direction(direction_), collector((c_havok_collision_point_collector *)collector_)
	{
	}
	virtual void add(s_havok_collision_point const *point);

	__m128 direction;
	c_havok_collision_point_collector *collector;
};
#endif
