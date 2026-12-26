// @flags /O2 /GL-
// The multiray agent casts each ray in the convex shape's local frame and reports hits in world space.
#include "havok_timer_marks.h"
#include <xmmintrin.h>

extern __declspec(align(16)) const float g_havok_interpolation_ones[4] = {1.0f, 1.0f, 1.0f, 1.0f};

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

// The fourth component of the start point holds the ray length.
struct s_havok_multiray_agent_ray
{
	__m128 start;
	__m128 end;
};

struct s_havok_multiray_agent_shape
{
	char unknown0[0x10];
	s_havok_multiray_agent_ray const *rays;
	int ray_count;
};

struct s_havok_multiray_agent_cast_input
{
	__m128 from;
	__m128 to;
	long field_20;
	long filter;
};

struct s_havok_multiray_agent_cast_output
{
	__m128 normal;
	float field_10;
	float fraction;
	char unknown18[8];
};

// The cast returns the hit flag through a hidden result pointer.
class c_havok_multiray_agent_ray_hit
{
public:
	c_havok_multiray_agent_ray_hit() {}

	char value;
	char unknown1[3];
};

class c_havok_multiray_agent_convex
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
	virtual c_havok_multiray_agent_ray_hit cast_ray(s_havok_multiray_agent_cast_input const *input, s_havok_multiray_agent_cast_output *ray_output) const
	{
		c_havok_multiray_agent_ray_hit result;
		result.value = false;
		return result;
	}
};

struct s_havok_multiray_agent_motion
{
	char unknown0[0x20];
	c_query_transform transform;
};

struct s_havok_multiray_agent_body
{
	void const *shape;
	long key;
	s_havok_multiray_agent_motion const *motion;
};

struct s_havok_multiray_agent_contact
{
	__m128 position;
	__m128 normal;
	s_havok_multiray_agent_body const *first;
	s_havok_multiray_agent_body const *second;
};

class c_havok_multiray_agent_collector
{
public:
	virtual void slot_0() {}
	virtual void add_contact(s_havok_multiray_agent_contact const *contact) {}
};

#include "ray_part_queries.h"

// The timer covers the whole set of rays. Each hit contributes a contact whose position stores
// the signed distance from the ray end in its fourth component. Hits before the end are negative.
// @retail 0x2f89b0
void c_havok_multiray_closest_view::havok_multiray_convex_agent_closest(s_havok_multiray_agent_body const *a, s_havok_multiray_agent_body const *b, void const *input, c_havok_multiray_agent_collector *collector)
{
	havok_timer_try_append("TtmultiRay-cvx");
	s_havok_multiray_agent_shape const *rays = (s_havok_multiray_agent_shape const *)a->shape;
	c_havok_multiray_agent_convex const *convex = (c_havok_multiray_agent_convex const *)b->shape;
	c_query_transform a_in_b;
	a_in_b.inverse_product(&b->motion->transform, &a->motion->transform);
	int const count = rays->ray_count;
	s_havok_multiray_agent_ray const *each = rays->rays;
	s_havok_multiray_agent_contact touch;
	touch.first = a;
	touch.second = b;
	s_havok_multiray_agent_cast_input ray;
	ray.filter = 0;
	for (int i = count; i > 0; i--)
	{
		ray.from = a_in_b.apply(each->start);
		ray.to = a_in_b.apply(each->end);
		s_havok_multiray_agent_cast_output output;
		output.fraction = 1.0f;
		c_havok_multiray_agent_ray_hit hit = convex->cast_ray(&ray, &output);
		if (hit.value)
		{
			float const fraction = output.fraction;
			__m128 const along = _mm_set1_ps(fraction);
			__m128 const point = _mm_add_ps(_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_havok_interpolation_ones, along), ray.from), _mm_mul_ps(along, ray.to));
			touch.position = b->motion->transform.apply(point);
			touch.position.m128_f32[3] = (fraction - 1.0f) * each->start.m128_f32[3];
			touch.normal = b->motion->transform.rotate(output.normal);
			collector->add_contact(&touch);
		}
		each++;
	}
	havok_timer_try_append("Et");
}
