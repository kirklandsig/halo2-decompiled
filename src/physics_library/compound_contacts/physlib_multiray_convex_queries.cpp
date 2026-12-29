// @flags /O2 /GL- /GX
// Collision queries between a multiray shape (a set of line segments) and a convex shape, without keeping an agent.
// The closest point queries test each ray where it stands and report its hit. Both body orders share these ray tests.
// The linear cast moves the convex body along a path and finds where it meets the rays.
#include "physlib_agent_queries.h"
#include "physlib_reversed_collectors.h"
#include "physlib_reversed_cast.h"
#include "physlib_timer_marks.h"
#include "physlib_multiray_convex_queries.h"
#include "physlib_pair_linear_cast.h"
#include "physlib_query_transform.h"
#include "physlib_multiray_shape.h"
#include "physlib_closest_hit_collector.h"

extern __declspec(align(16)) const float g_physlib_interpolation_ones[4];

// The fourth component of the starting point holds the ray length.
struct s_physlib_multiray_query_ray
{
	__m128 from;
	__m128 to;
};

struct s_physlib_multiray_query_shape
{
	char unknown0[0x10];
	s_physlib_multiray_query_ray const *rays;
	long ray_count;
};

struct s_physlib_multiray_query_cast_output
{
	__m128 normal;
	long key;
	float fraction;
};

// The cast returns the hit flag through a hidden result pointer.
class c_physlib_multiray_query_ray_hit
{
public:
	c_physlib_multiray_query_ray_hit() {}

	char value;
	char unknown1[3];
};

// Only cast_ray is called here. The preceding entries mark its position in c_convex_shape.
class c_physlib_multiray_query_convex
{
public:
	virtual void destroy() {}
	virtual void copy_name() {}
	virtual void set_name() {}
	virtual void get_type_descriptor() {}
	virtual void add_referenced_object() {}
	virtual void shape_kind() {}
	virtual void get_bounds() {}
	virtual void reach() {}
	virtual c_physlib_multiray_query_ray_hit cast_ray(s_physlib_multiray_cast_input const *ray, s_physlib_multiray_query_cast_output *output) const
	{
		return c_physlib_multiray_query_ray_hit();
	}
};

struct s_physlib_multiray_query_body
{
	void const *shape;
	long key;
	s_physlib_query_placement const *placement;
	s_physlib_multiray_query_body const *parent;
};

// The point and normal use world coordinates. The fourth point component holds the signed
// distance from the ray end, which is negative for a hit before the end.
struct s_physlib_multiray_query_contact
{
	__m128 point;
	__m128 normal;
	s_physlib_multiray_query_body const *first;
	s_physlib_multiray_query_body const *second;
};

class c_physlib_multiray_query_collector
{
public:
	virtual void destroy() {}
	virtual void add_hit(s_physlib_multiray_query_contact const *hit) {}
};

// Reports one world contact to the collector for each ray that hits the convex shape.
// Casts each ray in the convex shape's local frame and ignores input.
// @retail 0x2f8c20
void __cdecl physlib_multiray_convex_closest_points(void const *multiray_body_arg, void const *convex_body_arg, void const *input, void *collector_arg)
{
	s_physlib_multiray_query_body const *multiray_body = (s_physlib_multiray_query_body const *)multiray_body_arg;
	s_physlib_multiray_query_body const *convex_body = (s_physlib_multiray_query_body const *)convex_body_arg;
	c_physlib_multiray_query_collector *collector = (c_physlib_multiray_query_collector *)collector_arg;
	physlib_timer_try_append("TtmultiRay-cvx");
	s_physlib_multiray_query_shape const *shape = (s_physlib_multiray_query_shape const *)multiray_body->shape;
	c_physlib_multiray_query_convex const *convex = (c_physlib_multiray_query_convex const *)convex_body->shape;
	c_query_transform multiray_in_convex;
	multiray_in_convex.inverse_product(&convex_body->placement->transform, &multiray_body->placement->transform);
	long const ray_count = shape->ray_count;
	s_physlib_multiray_query_ray const *ray = shape->rays;
	s_physlib_multiray_query_contact hit;
	hit.first = multiray_body;
	hit.second = convex_body;
	s_physlib_multiray_cast_input input_ray;
	input_ray.filter = 0;
	for (long remaining_rays = ray_count; remaining_rays > 0; remaining_rays--)
	{
		input_ray.from = multiray_in_convex.apply(ray->from);
		input_ray.to = multiray_in_convex.apply(ray->to);
		s_physlib_multiray_query_cast_output output;
		output.fraction = 1.0f;
		c_physlib_multiray_query_ray_hit const result = convex->cast_ray(&input_ray, &output);
		if (result.value)
		{
			float const fraction = output.fraction;
			__m128 const fraction_splat = _mm_set_ps1(fraction);
			__m128 const local_hit_point = _mm_add_ps(
				_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_physlib_interpolation_ones, fraction_splat), input_ray.from),
				_mm_mul_ps(fraction_splat, input_ray.to));
			hit.point = convex_body->placement->transform.apply(local_hit_point);
			hit.point.m128_f32[s_physlib_closest_hit::k_physlib_hit_distance_lane] =
				(fraction - 1.0f) * ray->from.m128_f32[k_physlib_ray_length_lane];
			hit.normal = convex_body->placement->transform.rotate(output.normal);
			collector->add_hit(&hit);
		}
		ray++;
	}
	physlib_timer_try_append("Et");
}

// Finds contacts with the convex body first by sending the rays through the same test.
// The collector flips each hit back into the caller's body order.
// @retail 0x2f8e90
void __cdecl physlib_convex_multiray_closest_points(void const *convex_body, void const *multiray_body, void const *input, void *collector)
{
	c_physlib_reversed_point_collector reversed_collector(collector);
	physlib_multiray_convex_closest_points(multiray_body, convex_body, input, &reversed_collector);
}

// Casts a convex body against a multiray by moving the multiray along the reverse path.
// Both collectors restore body order and add a multiple of the original displacement to the hit point.
// The multiplier is the hit fraction for a sweep and the signed separation for a starting contact.
// @retail 0x2f8ef0
void __cdecl physlib_convex_multiray_linear_cast(void const *convex_body, void const *multiray_body, void const *input, void *collector, void *start_collector)
{
	s_physlib_swapped_cast_query const *query = (s_physlib_swapped_cast_query const *)input;
	s_physlib_swapped_cast_query reversed_query;
	physlib_pair_reverse_cast_query(&reversed_query, query);
	c_physlib_flip_cast_collector reversed_collector(query->displacement, collector);
	if (start_collector)
	{
		c_physlib_flip_cast_collector reversed_start_collector(query->displacement, start_collector);
		physlib_pair_linear_cast(multiray_body, convex_body, &reversed_query, &reversed_collector, &reversed_start_collector);
	}
	else
	{
		physlib_pair_linear_cast(multiray_body, convex_body, &reversed_query, &reversed_collector, 0);
	}
}
