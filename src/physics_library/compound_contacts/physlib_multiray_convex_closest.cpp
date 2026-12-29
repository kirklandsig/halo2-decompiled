// @flags /O2 /GL-
// The multiray agent casts each ray in the convex shape's local frame and reports hits in world space.
#include "physlib_timer_marks.h"
#include "physlib_multiray_shape.h"
#include "physlib_closest_hit_collector.h"
#include "physlib_query_transform.h"
#include <xmmintrin.h>

extern __declspec(align(16)) const float g_physlib_interpolation_ones[4] = {1.0f, 1.0f, 1.0f, 1.0f};

// The cast returns the hit flag through a hidden result pointer.
class c_physlib_multiray_agent_ray_hit
{
public:
	c_physlib_multiray_agent_ray_hit() {}

	char value;
	char unknown1[3];
};

// Only cast_ray is called here. The preceding entries mark its position in c_convex_shape.
class c_physlib_multiray_agent_convex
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
	virtual c_physlib_multiray_agent_ray_hit cast_ray(s_physlib_multiray_cast_input const *input, s_physlib_multiray_cast_output *ray_output) const
	{
		c_physlib_multiray_agent_ray_hit result;
		result.value = false;
		return result;
	}
};

struct s_physlib_multiray_agent_body
{
	void const *shape;
	long key;
	s_physlib_query_placement const *motion;
};

struct s_physlib_multiray_agent_contact
{
	__m128 position;
	__m128 normal;
	s_physlib_multiray_agent_body const *first;
	s_physlib_multiray_agent_body const *second;
};

class c_physlib_multiray_agent_collector
{
public:
	virtual void destroy() {}
	virtual void add_contact(s_physlib_multiray_agent_contact const *contact) {}
};

#include "physlib_multiray_agent_views.h"

// Reports one world contact per ray that hits the convex shape. The fourth component of the
// position holds the signed distance from the ray end. Hits before the end are negative.
// The timer covers the whole set of rays.
// @retail 0x2f89b0
void c_physlib_multiray_closest_view::physlib_multiray_convex_agent_closest(
	s_physlib_multiray_agent_body const *ray_body, s_physlib_multiray_agent_body const *convex_body,
	void const *input, c_physlib_multiray_agent_collector *collector)
{
	physlib_timer_try_append("TtmultiRay-cvx");
	s_physlib_multiray_shape const *rays = (s_physlib_multiray_shape const *)ray_body->shape;
	c_physlib_multiray_agent_convex const *convex = (c_physlib_multiray_agent_convex const *)convex_body->shape;
	c_query_transform multiray_in_convex;
	multiray_in_convex.inverse_product(&convex_body->motion->transform, &ray_body->motion->transform);
	int const count = rays->ray_count;
	s_physlib_segment const *current_ray = rays->rays;
	s_physlib_multiray_agent_contact touch;
	touch.first = ray_body;
	touch.second = convex_body;
	s_physlib_multiray_cast_input ray;
	ray.filter = 0;
	for (int i = count; i > 0; i--)
	{
		ray.from = multiray_in_convex.apply(current_ray->start);
		ray.to = multiray_in_convex.apply(current_ray->end);
		s_physlib_multiray_cast_output output;
		output.fraction = 1.0f;
		c_physlib_multiray_agent_ray_hit hit = convex->cast_ray(&ray, &output);
		if (hit.value)
		{
			float const fraction = output.fraction;
			__m128 const fraction_splat = _mm_set1_ps(fraction);
			__m128 const local_hit_point = _mm_add_ps(
				_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_physlib_interpolation_ones, fraction_splat), ray.from),
				_mm_mul_ps(fraction_splat, ray.to));
			touch.position = convex_body->motion->transform.apply(local_hit_point);
			touch.position.m128_f32[s_physlib_closest_hit::k_physlib_hit_distance_lane] =
				(fraction - 1.0f) * current_ray->start.m128_f32[k_physlib_ray_length_lane];
			touch.normal = convex_body->motion->transform.rotate(output.normal);
			collector->add_contact(&touch);
		}
		current_ray++;
	}
	physlib_timer_try_append("Et");
}
