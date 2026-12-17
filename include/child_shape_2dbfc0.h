#ifndef CHILD_SHAPE_2DBFC0_H
#define CHILD_SHAPE_2DBFC0_H
// Havok (third-party physics library): an object around a child object with
// a radius, which takes its radius from the child and keeps a distance and
// its square, and a second distance with the square of how far it falls
// short of the first.
#include "unknown_0a9f20.h"
#include "reference_counted_2d88a0.h"
#include <xmmintrin.h>
#include <stddef.h>

struct object_48027c;
struct aabb_2dbe10
{
	__m128 minimum;
	__m128 maximum;
};

struct s_2dbe90_result
{
	float values[4];
};

struct s_2dbe90_range
{
	long field_0;
	long field_4;
};

struct s_2dbe90_input
{
	long field_0;
	s_2dbe90_range range;
};

struct found_2df110_2dbfc0
{
	bool value;
};

struct hit_2df110_2dbfc0
{
	__m128 point;
	long field_10;
	long field_14;
};

struct motion_2df110_2dbfc0
{
	char pad_0[0x20];
	__m128 rotation[3];
};

struct body_2df110_2dbfc0
{
	long field_0;
	long field_4;
	motion_2df110_2dbfc0 *motion;
};

class collector_2df110_2dbfc0
{
public:
	virtual void add(body_2df110_2dbfc0 const *body, hit_2df110_2dbfc0 const *hit) {}

	long field_4;
};

class shape_2df110_2dbfc0
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual found_2df110_2dbfc0 find_point(void const *query, __m128 *out) const { found_2df110_2dbfc0 found = { false }; return found; }
};

// the description it is built from
struct info_2dbf10
{
	long user_value;
	float radius;
	class radius_base_2dbfc0 *child;
	float distance;
	float second_distance;
};

// Second copy of shape_2de750 on c_reference_a9f20; can be folded into one
// shared class later.
class shape_2de750_2dbfc0 : public c_reference_a9f20
{
public:
	long user_value;

	shape_2de750_2dbfc0() { user_value = 0; }
	shape_2de750_2dbfc0(info_2dbf10 const &info) { user_value = info.user_value; }
};

class radius_base_2dbfc0 : public shape_2de750_2dbfc0
{
public:
	float radius;

	radius_base_2dbfc0(info_2dbf10 const &info) : shape_2de750_2dbfc0(info)
	{
		radius = info.radius;
	}
	radius_base_2dbfc0(float radius_)
	{
		radius = radius_;
	}
};

class c_2dbfc0 : public radius_base_2dbfc0
{
public:
	REFERENCED_SIZED_DELETE(0x22)

	virtual ~c_2dbfc0();
	virtual void *v3();
	virtual long shape_kind() const { return 0x17; }
	virtual void get_bounds(void *transform, float tolerance, aabb_2dbe10 *out);
	virtual float reach(__m128 const *direction) const
	{
		__m128 vertex;
		get_support(direction, &vertex);
		__m128 d = _mm_mul_ps(vertex, *direction);
		float dot;
		_mm_store_ss(&dot, _mm_add_ss(_mm_shuffle_ps(d, d, 0xaa), _mm_add_ss(_mm_shuffle_ps(d, d, 0x55), d)));
		return dot + radius;
	}
	virtual s_2dbe90_result cast_ray(long a, long b);
	virtual void collect_hit(void const *query, body_2df110_2dbfc0 const *body, collector_2df110_2dbfc0 *collector) const
	{
		hit_2df110_2dbfc0 hit;
		hit.field_14 = collector->field_4;
		if (((shape_2df110_2dbfc0 const *)this)->find_point(query, &hit.point).value)
		{
			__m128 const point = hit.point;
			hit.field_10 = body->field_4;
			__m128 const *rotation = body->motion->rotation;
			hit.point = _mm_add_ps(_mm_add_ps(
				_mm_mul_ps(rotation[0], _mm_shuffle_ps(point, point, 0)),
				_mm_mul_ps(rotation[1], _mm_shuffle_ps(point, point, 0x55))),
				_mm_mul_ps(rotation[2], _mm_shuffle_ps(point, point, 0xaa)));
			collector->add(body, &hit);
		}
	}
	virtual long get_descriptor();
	virtual long get_vertices();
	virtual void get_support(__m128 const *direction, __m128 *out) const;
	virtual void support_batch(__m128 const *directions, int count, __m128 *out) const;
	virtual void get_first_vertex(__m128 *out) const;
	virtual long slot_15() const { return -1; }
	virtual void slot_16(long a, const s_2dbe90_input *input, long c);

	__m128 field_10;
	float distance_squared;
	float distance;
	float second_distance;
	float shortfall_squared;
	radius_base_2dbfc0 *child;
	long field_34;

	// the declaration game code calls (src/unknown_1d7390.cpp)
	c_2dbfc0(long arg_0, void *arg_1, float arg_2);
	c_2dbfc0(info_2dbf10 const &info);
};

typedef char assert_c_2dbfc0_field_10[(offsetof(c_2dbfc0, field_10) == 0x10) ? 1 : -1];
typedef char assert_c_2dbfc0_child[(offsetof(c_2dbfc0, child) == 0x30) ? 1 : -1];
typedef char assert_c_2dbfc0_field_34[(offsetof(c_2dbfc0, field_34) == 0x34) ? 1 : -1];
typedef char assert_c_2dbfc0_size[(sizeof(c_2dbfc0) == 0x40) ? 1 : -1];

#endif
