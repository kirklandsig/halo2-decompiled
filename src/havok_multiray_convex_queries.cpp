// @flags /O2 /GL- /GX
// These queries cast a multiray shape against a convex shape without keeping an agent.
// Both body orders share the same ray tests.
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_reversed_cast.h"
#include "havok_timer_marks.h"
#include "havok_multiray_convex_queries.h"
#include "havok_pair_linear_cast.h"

extern __declspec(align(16)) const float g_havok_interpolation_ones[4];

struct c_query_transform
{
	__m128 axes[3];
	__m128 position;
	void inverse_product(const c_query_transform *a, const c_query_transform *b);

	__m128 apply(__m128 const &point) const
	{
		__m128 z = _mm_add_ps(_mm_mul_ps(axes[2], _mm_shuffle_ps(point, point, _MM_SHUFFLE(2, 2, 2, 2))), position);
		__m128 y = _mm_mul_ps(axes[1], _mm_shuffle_ps(point, point, _MM_SHUFFLE(1, 1, 1, 1)));
		__m128 x = _mm_mul_ps(axes[0], _mm_shuffle_ps(point, point, _MM_SHUFFLE(0, 0, 0, 0)));
		return _mm_add_ps(_mm_add_ps(x, y), z);
	}

	__m128 rotate(__m128 const &direction) const
	{
		__m128 z = _mm_mul_ps(axes[2], _mm_shuffle_ps(direction, direction, _MM_SHUFFLE(2, 2, 2, 2)));
		__m128 y = _mm_mul_ps(axes[1], _mm_shuffle_ps(direction, direction, _MM_SHUFFLE(1, 1, 1, 1)));
		__m128 x = _mm_mul_ps(axes[0], _mm_shuffle_ps(direction, direction, _MM_SHUFFLE(0, 0, 0, 0)));
		return _mm_add_ps(_mm_add_ps(x, y), z);
	}
};

struct s_havok_multiray_query_placement
{
	__m128 field_0;
	__m128 field_10;
	c_query_transform transform;
};

// The fourth component of the starting point holds the ray length.
struct s_havok_multiray_query_ray
{
	__m128 from;
	__m128 to;
};

struct s_havok_multiray_query_shape
{
	char unknown0[0x10];
	s_havok_multiray_query_ray const *rays;
	long ray_count;
};

// The convex shape takes both endpoints in its local frame.
struct s_havok_multiray_query_cast_input
{
	__m128 from;
	__m128 to;
	long field_20;
	long filter;
};

struct s_havok_multiray_query_cast_output
{
	__m128 normal;
	char unknown10[0x14 - 0x10];
	float fraction;
};

// The cast returns the hit flag through a hidden result pointer.
class c_havok_multiray_query_ray_hit
{
public:
	c_havok_multiray_query_ray_hit() {}

	char value;
	char unknown1[3];
};

class c_havok_multiray_query_convex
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
	virtual c_havok_multiray_query_ray_hit cast_ray(s_havok_multiray_query_cast_input const *ray, s_havok_multiray_query_cast_output *output) const
	{
		return c_havok_multiray_query_ray_hit();
	}
};

struct s_havok_multiray_query_body
{
	void const *shape;
	long key;
	s_havok_multiray_query_placement const *placement;
	s_havok_multiray_query_body const *parent;
};

// The point and normal use world coordinates. The fourth point component holds the signed
// distance from the ray end, which is negative for a hit before the end.
struct s_havok_multiray_query_contact
{
	__m128 point;
	__m128 normal;
	s_havok_multiray_query_body const *a;
	s_havok_multiray_query_body const *b;
};

class c_havok_multiray_query_collector
{
public:
	virtual void slot_0() {}
	virtual void add_hit(s_havok_multiray_query_contact const *hit) {}
};

// The collector receives one contact per ray that hits the convex shape.
// @retail 0x2f8c20
void __cdecl havok_multiray_convex_closest_points(void const *multiray_body_arg, void const *convex_body_arg, void const *input, void *collector_arg)
{
	s_havok_multiray_query_body const *multiray_body = (s_havok_multiray_query_body const *)multiray_body_arg;
	s_havok_multiray_query_body const *convex_body = (s_havok_multiray_query_body const *)convex_body_arg;
	c_havok_multiray_query_collector *collector = (c_havok_multiray_query_collector *)collector_arg;
	havok_timer_try_append("TtmultiRay-cvx");
	s_havok_multiray_query_shape const *shape = (s_havok_multiray_query_shape const *)multiray_body->shape;
	c_havok_multiray_query_convex const *convex = (c_havok_multiray_query_convex const *)convex_body->shape;
	c_query_transform multiray_in_convex;
	multiray_in_convex.inverse_product(&convex_body->placement->transform, &multiray_body->placement->transform);
	long const ray_count = shape->ray_count;
	s_havok_multiray_query_ray const *ray = shape->rays;
	s_havok_multiray_query_contact hit;
	hit.a = multiray_body;
	hit.b = convex_body;
	s_havok_multiray_query_cast_input input_ray;
	input_ray.filter = 0;
	for (long remaining_rays = ray_count; remaining_rays > 0; remaining_rays--)
	{
		input_ray.from = multiray_in_convex.apply(ray->from);
		input_ray.to = multiray_in_convex.apply(ray->to);
		s_havok_multiray_query_cast_output output;
		output.fraction = 1.0f;
		c_havok_multiray_query_ray_hit const result = convex->cast_ray(&input_ray, &output);
		if (result.value)
		{
			float const fraction = output.fraction;
			__m128 const fraction_splat = _mm_set_ps1(fraction);
			__m128 const local_hit_point = _mm_add_ps(
				_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_havok_interpolation_ones, fraction_splat), input_ray.from),
				_mm_mul_ps(fraction_splat, input_ray.to));
			hit.point = convex_body->placement->transform.apply(local_hit_point);
			hit.point.m128_f32[3] = (fraction - 1.0f) * ray->from.m128_f32[3];
			hit.normal = convex_body->placement->transform.rotate(output.normal);
			collector->add_hit(&hit);
		}
		ray++;
	}
	havok_timer_try_append("Et");
}

// The collector flips each hit back into the caller's body order.
// @retail 0x2f8e90
void __cdecl havok_convex_multiray_closest_points(void const *convex_body, void const *multiray_body, void const *input, void *collector)
{
	c_havok_reversed_point_collector reversed_collector(collector);
	havok_multiray_convex_closest_points(multiray_body, convex_body, input, &reversed_collector);
}

// Swapping the bodies reverses the cast direction. Both collectors restore body order.
// Starting contacts scale the original displacement by signed separation.
// @retail 0x2f8ef0
void __cdecl havok_convex_multiray_linear_cast(void const *convex_body, void const *multiray_body, void const *input, void *collector, void *start_collector)
{
	s_havok_swapped_cast_query const *query = (s_havok_swapped_cast_query const *)input;
	s_havok_swapped_cast_query reversed_query;
	havok_pair_reverse_cast_query(&reversed_query, query);
	c_havok_reversed_cast_collector reversed_collector(query->direction, collector);
	if (start_collector)
	{
		c_havok_reversed_cast_collector reversed_start_collector(query->direction, start_collector);
		havok_pair_linear_cast(multiray_body, convex_body, &reversed_query, &reversed_collector, &reversed_start_collector);
	}
	else
	{
		havok_pair_linear_cast(multiray_body, convex_body, &reversed_query, &reversed_collector, 0);
	}
}
