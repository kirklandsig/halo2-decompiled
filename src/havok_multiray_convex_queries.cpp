// @flags /O2 /GL- /GX
// Havok (third-party physics library): a query of a shape made of rays
// against a convex shape: each ray taken into the convex shape's frame and
// cast against it, and each hit passed on in world space; and queries between
// the two sides of a pair passed on to the function that runs them, with the
// sides changed.
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_reversed_cast.h"
#include "havok_timer_marks.h"

void __cdecl havok_pair_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);

extern __declspec(align(16)) const float g_havok_interpolation_ones[4];

// three axes and a position (0x2da4d0)
struct c_query_transform
{
	__m128 axes[3];
	__m128 position;
	void inverse_product(const c_query_transform *a, const c_query_transform *b);

	// a point placed by the transform
	__m128 apply(__m128 const &p) const
	{
		__m128 z = _mm_add_ps(_mm_mul_ps(axes[2], _mm_shuffle_ps(p, p, 0xaa)), position);
		__m128 y = _mm_mul_ps(axes[1], _mm_shuffle_ps(p, p, 0x55));
		__m128 x = _mm_mul_ps(axes[0], _mm_shuffle_ps(p, p, 0x00));
		return _mm_add_ps(_mm_add_ps(x, y), z);
	}

	// a direction turned by the transform
	__m128 rotate(__m128 const &d) const
	{
		__m128 z = _mm_mul_ps(axes[2], _mm_shuffle_ps(d, d, 0xaa));
		__m128 y = _mm_mul_ps(axes[1], _mm_shuffle_ps(d, d, 0x55));
		__m128 x = _mm_mul_ps(axes[0], _mm_shuffle_ps(d, d, 0x00));
		return _mm_add_ps(_mm_add_ps(x, y), z);
	}
};

// where a body sits: two vectors, then its transform
struct s_havok_multiray_query_placement
{
	__m128 field_0;
	__m128 field_10;
	c_query_transform transform;
};

// a ray: its two ends, its length in the first end's fourth lane
struct s_havok_multiray_query_ray
{
	__m128 from;
	__m128 to;
};

// a shape made of rays
struct s_havok_multiray_query_shape
{
	char unknown0[0x10];
	s_havok_multiray_query_ray const *rays;
	long ray_count;
};

// a ray as a convex shape takes it
struct s_havok_multiray_query_cast_input
{
	__m128 from;
	__m128 to;
	long field_20;
	long filter;
};

// what a ray cast found: the normal, and how far along the ray
struct s_havok_multiray_query_cast_output
{
	__m128 normal;
	char unknown10[0x14 - 0x10];
	float fraction;
};

// whether a ray hit, given back through a hidden pointer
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
	virtual c_havok_multiray_query_ray_hit cast_ray(s_havok_multiray_query_cast_input const *ray, s_havok_multiray_query_cast_output *output) const { return c_havok_multiray_query_ray_hit(); }
};

struct s_havok_multiray_query_body
{
	void const *shape;
	long key;
	s_havok_multiray_query_placement const *placement;
	s_havok_multiray_query_body const *parent;
};

// a hit in world space: its point, with its distance in the fourth lane, its
// normal, and the two sides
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

// Casts each ray of a shape against a convex shape and passes on the hits without keeping an agent.
// @retail 0x2f8c20
void __cdecl havok_multiray_convex_closest_points(void const *a_, void const *b_, void const *input, void *collector_)
{
	s_havok_multiray_query_body const *a = (s_havok_multiray_query_body const *)a_;
	s_havok_multiray_query_body const *b = (s_havok_multiray_query_body const *)b_;
	c_havok_multiray_query_collector *collector = (c_havok_multiray_query_collector *)collector_;
	havok_timer_try_append("TtmultiRay-cvx");
	s_havok_multiray_query_shape const *shape = (s_havok_multiray_query_shape const *)a->shape;
	c_havok_multiray_query_convex const *convex = (c_havok_multiray_query_convex const *)b->shape;
	c_query_transform a_in_b;
	a_in_b.inverse_product(&b->placement->transform, &a->placement->transform);
	long const ray_count = shape->ray_count;
	s_havok_multiray_query_ray const *ray = shape->rays;
	s_havok_multiray_query_contact hit;
	hit.a = a;
	hit.b = b;
	s_havok_multiray_query_cast_input input_ray;
	input_ray.filter = 0;
	for (long i = ray_count; i > 0; i--)
	{
		input_ray.from = a_in_b.apply(ray->from);
		input_ray.to = a_in_b.apply(ray->to);
		s_havok_multiray_query_cast_output output;
		output.fraction = 1.0f;
		c_havok_multiray_query_ray_hit const result = convex->cast_ray(&input_ray, &output);
		if (result.value)
		{
			float const fraction = output.fraction;
			__m128 const along = _mm_set_ps1(fraction);
			__m128 const point = _mm_add_ps(_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_havok_interpolation_ones, along), input_ray.from), _mm_mul_ps(along, input_ray.to));
			hit.point = b->placement->transform.apply(point);
			hit.point.m128_f32[3] = (fraction - 1.0f) * ray->from.m128_f32[3];
			hit.normal = b->placement->transform.rotate(output.normal);
			collector->add_hit(&hit);
		}
		ray++;
	}
	havok_timer_try_append("Et");
}

// the query with the two sides the other way round, its hits passed on as seen from the other side
// @retail 0x2f8e90
void __cdecl havok_convex_multiray_closest_points(void const *a, void const *b, void const *input, void *collector)
{
	c_havok_reversed_point_collector flipped(collector);
	havok_multiray_convex_closest_points(b, a, input, &flipped);
}

// the query with the two sides the other way round: its direction turned
// around, and each collector wrapped in one that turns its results back
// @retail 0x2f8ef0
void __cdecl havok_convex_multiray_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector)
{
	s_havok_swapped_cast_query const *query = (s_havok_swapped_cast_query const *)input;
	s_havok_swapped_cast_query swapped;
	havok_pair_reverse_cast_query(&swapped, query);
	c_havok_reversed_cast_collector first(query->direction, collector);
	if (second_collector)
	{
		c_havok_reversed_cast_collector second(query->direction, second_collector);
		havok_pair_linear_cast(b, a, &swapped, &first, &second);
	}
	else
	{
		havok_pair_linear_cast(b, a, &swapped, &first, 0);
	}
}
