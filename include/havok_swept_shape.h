// A swept shape wraps a convex child and uses its radius. Contact queries can extend
// the child along the body's motion over one time step.
#ifndef HAVOK_SWEPT_SHAPE_H
#define HAVOK_SWEPT_SHAPE_H
#include "counted_reference_objects.h"
#include "havok_referenced_objects.h"
#include <xmmintrin.h>
#include <stddef.h>

struct s_havok_swept_shape_type;
struct s_havok_swept_bounds
{
	__m128 minimum;
	__m128 maximum;
};

struct s_havok_swept_ray_result
{
	float values[4];
};

struct s_havok_body_key_placement
{
	long key;
	long placement;
};

struct s_havok_swept_ray_body
{
	long field_0;
	s_havok_body_key_placement range;
};

struct s_havok_swept_cast_answer
{
	bool value;
};

struct s_havok_swept_ray_hit
{
	__m128 point;
	long shape_key;
	long hit_fraction;
};

struct s_havok_sweep_body_rotation
{
	char pad_0[0x20];
	__m128 rotation[3];
};

struct s_havok_sweep_ray_body
{
	long field_0;
	long key;
	s_havok_sweep_body_rotation *motion;
};

class c_havok_sweep_hit_collector
{
public:
	virtual void add(s_havok_sweep_ray_body const *body, s_havok_swept_ray_hit const *hit) {}

	long early_out_fraction;
};

class c_havok_swept_cast_view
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
	virtual s_havok_swept_cast_answer find_point(void const *query, __m128 *out) const { s_havok_swept_cast_answer found = { false }; return found; }
};

// The two distance fields specify the speed threshold and the amount to subtract from it.
struct s_havok_swept_shape_description
{
	long user_value;
	float radius;
	class c_havok_sweep_radius_base *child;
	float distance;
	float second_distance;
};

// This base has the same layout as c_havok_shape_base.
class c_havok_sweep_shape_base : public c_reference_object
{
public:
	long user_value;

	c_havok_sweep_shape_base() { user_value = 0; }
	c_havok_sweep_shape_base(s_havok_swept_shape_description const &info) { user_value = info.user_value; }
};

class c_havok_sweep_radius_base : public c_havok_sweep_shape_base
{
public:
	float radius;

	c_havok_sweep_radius_base(s_havok_swept_shape_description const &info) : c_havok_sweep_shape_base(info)
	{
		radius = info.radius;
	}
	c_havok_sweep_radius_base(float radius_)
	{
		radius = radius_;
	}
};

class c_havok_swept_shape : public c_havok_sweep_radius_base
{
public:
	REFERENCED_SIZED_DELETE(0x22)

	virtual ~c_havok_swept_shape();
	virtual void *v3();
	virtual long shape_kind() const { return 0x17; }
	virtual void get_bounds(void *transform, float tolerance, s_havok_swept_bounds *out);
	virtual float reach(__m128 const *direction) const
	{
		__m128 vertex;
		get_support(direction, &vertex);
		__m128 d = _mm_mul_ps(vertex, *direction);
		float dot;
		_mm_store_ss(&dot, _mm_add_ss(_mm_shuffle_ps(d, d, 0xaa), _mm_add_ss(_mm_shuffle_ps(d, d, 0x55), d)));
		return dot + radius;
	}
	virtual s_havok_swept_ray_result cast_ray(long a, long b);

	// The collector supplies the initial hit fraction. On a hit, the body supplies the shape key
	// and the rotation that converts the returned vector to world space.
	virtual void collect_hit(void const *query, s_havok_sweep_ray_body const *body, c_havok_sweep_hit_collector *collector) const
	{
		s_havok_swept_ray_hit hit;
		hit.hit_fraction = collector->early_out_fraction;
		if (((c_havok_swept_cast_view const *)this)->find_point(query, &hit.point).value)
		{
			__m128 const point = hit.point;
			hit.shape_key = body->key;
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
	virtual void slot_16(long a, const s_havok_swept_ray_body *input, long c);

	// Contact queries set this offset in the child's local frame.
	__m128 sweep_offset;
	// The two squares store the speed threshold squared and the reduced threshold squared.
	float distance_squared;
	float distance;
	float second_distance;
	float shortfall_squared;
	c_havok_sweep_radius_base *child;
	long owner_body;

	c_havok_swept_shape(long wrapped_shape, void *owner, float speed_threshold);
	c_havok_swept_shape(s_havok_swept_shape_description const &info);
};

typedef char assert_c_2dbfc0_field_10[(offsetof(c_havok_swept_shape, sweep_offset) == 0x10) ? 1 : -1];
typedef char assert_c_2dbfc0_child[(offsetof(c_havok_swept_shape, child) == 0x30) ? 1 : -1];
typedef char assert_c_2dbfc0_field_34[(offsetof(c_havok_swept_shape, owner_body) == 0x34) ? 1 : -1];
typedef char assert_c_2dbfc0_size[(sizeof(c_havok_swept_shape) == 0x40) ? 1 : -1];

#endif
