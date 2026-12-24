// @flags /O2 /GL-
// Havok (third-party physics library): queries of a set of spheres against a
// triangle: the triangle's corners and the spheres' centres taken out of
// their frames, and the pair passed on as soon as one sphere comes within
// the triangle's radius.
#include "havok_multisphere_triangle.h"
#include "havok_agent_queries.h"
#include "havok_triangle_distance.h"

void __cdecl havok_triangle_prepare_barycentric_terms(__m128 const *corners, float *out);

// a triangle with a radius
struct s_havok_multisphere_overlap_triangle
{
	char unknown0[0xc];
	float radius;
	__m128 corners[3];
};

// a set of spheres: each centre, with its radius in the fourth term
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

// where a body sits: two vectors, then its transform
struct s_havok_multisphere_overlap_placement
{
	__m128 field_0;
	__m128 field_10;
	s_havok_multisphere_overlap_transform transform;
};

// one side of a query: a shape, a key, where it sits, and its parent side
struct s_havok_multisphere_overlap_body
{
	void const *shape;
	long key;
	s_havok_multisphere_overlap_placement const *placement;
	s_havok_multisphere_overlap_body const *parent;
};

// told of each pair found touching
class c_havok_multisphere_overlap_collector
{
public:
	virtual void slot_0() {}
	virtual void slot_1(s_havok_multisphere_overlap_body const *a, s_havok_multisphere_overlap_body const *b) {}
};

// a point taken out of a frame
inline void havok_multisphere_overlap_place_point(__m128 &out, s_havok_multisphere_overlap_transform const *frame, __m128 const &p)
{
	out = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(frame->axes[0], _mm_shuffle_ps(p, p, 0x00)),
		_mm_mul_ps(frame->axes[1], _mm_shuffle_ps(p, p, 0x55))),
		_mm_add_ps(_mm_mul_ps(frame->axes[2], _mm_shuffle_ps(p, p, 0xaa)), frame->position));
}

// points taken out of a frame
__forceinline void havok_multisphere_overlap_place_points(__m128 *out, s_havok_multisphere_overlap_transform const *frame, __m128 const *in, int count)
{
	for (int i = count - 1; i >= 0; i--)
	{
		havok_multisphere_overlap_place_point(*out, frame, *in);
		out++;
		in++;
	}
}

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

// the same query with the terms for the triangle's plane worked out first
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
