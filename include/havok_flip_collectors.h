#ifndef HAVOK_FLIP_COLLECTORS_H
#define HAVOK_FLIP_COLLECTORS_H
// Havok (third-party physics library): the collectors a query reports to,
// and the "flip" collectors that pass on what a query of two bodies taken the
// other way round finds, seen from the original side.
#include "havok_referenced_objects.h"
#include <float.h>
#include <xmmintrin.h>

struct s_havok_child_query_body;
struct s_havok_sphere_capsule_body;

// a point found between two bodies: its position (w = distance), its normal
// (pointing from the second body to the first) and the two bodies
struct s_havok_collision_point
{
	__m128 position;
	__m128 normal;
	s_havok_child_query_body const *body_a;
	s_havok_child_query_body const *body_b;
};

// collects pairs of bodies found overlapping (retail table 0x455580)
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

// collects points found between two bodies (retail table 0x453b70)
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

// passes a pair on with its two bodies swapped (retail table 0x412980)
class c_havok_flip_body_pair_collector : public c_havok_collision_body_pair_collector
{
public:
	c_havok_flip_body_pair_collector(c_havok_collision_body_pair_collector *collector_) : collector(collector_) {}
	c_havok_flip_body_pair_collector(void *collector_) : collector((c_havok_collision_body_pair_collector *)collector_) {}
	c_havok_flip_body_pair_collector(long collector_) : collector((c_havok_collision_body_pair_collector *)collector_) {}
	virtual void add(s_havok_child_query_body const *a, s_havok_child_query_body const *b);

	c_havok_collision_body_pair_collector *collector;
};

// passes a point on seen from the other body (retail table 0x412970)
class c_havok_flip_point_collector : public c_havok_collision_point_collector
{
public:
	c_havok_flip_point_collector(c_havok_collision_point_collector *collector_) : collector(collector_) {}
	c_havok_flip_point_collector(void *collector_) : collector((c_havok_collision_point_collector *)collector_) {}
	virtual void add(s_havok_collision_point const *point);

	c_havok_collision_point_collector *collector;
};

// the same for a point found casting along a direction (retail table 0x412978)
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
