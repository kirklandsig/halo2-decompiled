// @flags /O2 /GL-
// A multisphere penetrates a triangle if any sphere's centre lies closer to the triangle than
// the sum of their radii. The collector receives the pair only once.

#include "havok_multisphere_triangle.h"
#include "havok_agent_queries.h"
#include "havok_triangle_distance.h"
#include "havok_multisphere_triangle_penetrations.h"
#include "havok_triangle_distance_queries.h"

struct s_havok_multisphere_overlap_triangle
{
	char unknown0[0xc];
	float radius;
	__m128 corners[3];
};

// The fourth component of each centre vector holds the sphere's radius.
struct s_havok_multisphere_overlap_shape
{
	char unknown0[0xc];
	long count;
	__m128 spheres[8];
};

struct s_havok_multisphere_overlap_transform
{
	__m128 axes[3];
	__m128 position;
};

struct s_havok_multisphere_overlap_placement
{
	__m128 field_0;
	__m128 field_10;
	s_havok_multisphere_overlap_transform transform;
};

// The key identifies the part of the parent body used in this query.
struct s_havok_multisphere_overlap_body
{
	void const *shape;
	long key;
	s_havok_multisphere_overlap_placement const *placement;
	s_havok_multisphere_overlap_body const *parent;
};

class c_havok_multisphere_overlap_collector
{
public:
	virtual void slot_0() {}
	virtual void slot_1(s_havok_multisphere_overlap_body const *a, s_havok_multisphere_overlap_body const *b) {}
};

// The transform places a local corner or sphere centre in world space.
inline void havok_multisphere_overlap_place_point(__m128 &out, s_havok_multisphere_overlap_transform const *frame, __m128 const &p)
{
	out = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(frame->axes[0], _mm_shuffle_ps(p, p, 0x00)),
		_mm_mul_ps(frame->axes[1], _mm_shuffle_ps(p, p, 0x55))),
		_mm_add_ps(_mm_mul_ps(frame->axes[2], _mm_shuffle_ps(p, p, 0xaa)), frame->position));
}

__forceinline void havok_multisphere_overlap_place_points(__m128 *out, s_havok_multisphere_overlap_transform const *frame, __m128 const *in, int count)
{
	for (int i = count - 1; i >= 0; i--)
	{
		havok_multisphere_overlap_place_point(*out, frame, *in);
		out++;
		in++;
	}
}

// The overlap test uses the agent's cached terms and excludes exact tangency.
// @retail 0x2f8330
void c_havok_multisphere_triangle_agent::get_penetrations(void const *a_, void const *b_, void const *input, void *collector)
{
	s_havok_multisphere_overlap_body const *a = (s_havok_multisphere_overlap_body const *)a_;
	s_havok_multisphere_overlap_body const *b = (s_havok_multisphere_overlap_body const *)b_;
	s_havok_multisphere_overlap_shape const *spheres = (s_havok_multisphere_overlap_shape const *)a->shape;
	s_havok_multisphere_overlap_triangle const *triangle = (s_havok_multisphere_overlap_triangle const *)b->shape;
	__m128 corners[3];
	__m128 *out = corners;
	__m128 const *corner = triangle->corners;
	s_havok_multisphere_overlap_transform const *frame = &b->placement->transform;
	for (int i = 0; i < 3; i++)
	{
		havok_multisphere_overlap_place_point(out[i], frame, corner[i]);
	}
	__m128 centres[8];
	__m128 const *const in = spheres->spheres;
	int const count = spheres->count;
	havok_multisphere_overlap_place_points(centres, &a->placement->transform, in, count);
	for (int i = 0; i < count; i++)
	{
		float const radii = triangle->radius + in[i].m128_f32[3];
		s_havok_point_triangle_distance closest;
		havok_triangle_get_point_distance(&centres[i], corners, terms, &closest);
		if (closest.distance < radii)
		{
			((c_havok_multisphere_overlap_collector *)collector)->slot_1(a, b);
			return;
		}
	}
}

// Without an agent, the query computes the terms from the local corners before testing the pair.
// @retail 0x2f84a0
void __cdecl havok_multisphere_triangle_penetrations(void const *a_, void const *b_, void const *input, void *collector)
{
	s_havok_multisphere_overlap_body const *a = (s_havok_multisphere_overlap_body const *)a_;
	s_havok_multisphere_overlap_body const *b = (s_havok_multisphere_overlap_body const *)b_;
	s_havok_multisphere_overlap_shape const *spheres = (s_havok_multisphere_overlap_shape const *)a->shape;
	s_havok_multisphere_overlap_triangle const *triangle = (s_havok_multisphere_overlap_triangle const *)b->shape;
	__m128 corners[3];
	__m128 *out = corners;
	__m128 const *corner = triangle->corners;
	s_havok_multisphere_overlap_transform const *frame = &b->placement->transform;
	for (int i = 0; i < 3; i++)
	{
		havok_multisphere_overlap_place_point(out[i], frame, corner[i]);
	}
	__m128 centres[8];
	__m128 const *const in = spheres->spheres;
	int const count = spheres->count;
	havok_multisphere_overlap_place_points(centres, &a->placement->transform, in, count);
	float terms[4];
	havok_triangle_prepare_barycentric_terms(triangle->corners, terms);
	for (int i = 0; i < count; i++)
	{
		float const radii = triangle->radius + in[i].m128_f32[3];
		s_havok_point_triangle_distance closest;
		havok_triangle_get_point_distance(&centres[i], corners, terms, &closest);
		if (closest.distance < radii)
		{
			((c_havok_multisphere_overlap_collector *)collector)->slot_1(a, b);
			return;
		}
	}
}
