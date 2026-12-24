// @flags /O2 /GL-
// Havok (third-party physics library): a query of a sphere against a
// triangle: the sphere's centre taken into the triangle's frame, and the pair
// passed on when the closest point of the triangle lies within their radii.
#include "havok_agent_queries.h"
#include "havok_triangle_distance.h"
#include "havok_timer_marks.h"
#include "havok_sphere_triangle.h"

void __cdecl havok_triangle_prepare_barycentric_terms(__m128 const *corners, float *out);

// a shape with a radius: a sphere, or a triangle whose corners follow
struct s_havok_sphere_triangle_overlap_shape
{
	char unknown0[0xc];
	float radius;
	__m128 corners[3];
};

struct s_havok_sphere_triangle_overlap_transform
{
	__m128 axes[3];
	__m128 position;
};

// where a body sits: two vectors, then its transform
struct s_havok_sphere_triangle_overlap_placement
{
	__m128 field_0;
	__m128 field_10;
	s_havok_sphere_triangle_overlap_transform transform;
};

// one side of a query: a shape, a key, where it sits, and its parent side
struct s_havok_sphere_triangle_overlap_body
{
	s_havok_sphere_triangle_overlap_shape const *shape;
	long key;
	s_havok_sphere_triangle_overlap_placement const *placement;
	s_havok_sphere_triangle_overlap_body const *parent;
};

// told of each pair found touching
class c_havok_sphere_triangle_overlap_collector
{
public:
	virtual void slot_0() {}
	virtual void slot_1(s_havok_sphere_triangle_overlap_body const *a, s_havok_sphere_triangle_overlap_body const *b) {}
};

// @retail 0x2f1560
void c_havok_sphere_triangle_agent::get_penetrations(void const *a_, void const *b_, void const *input, void *collector)
{
	s_havok_sphere_triangle_overlap_body const *a = (s_havok_sphere_triangle_overlap_body const *)a_;
	s_havok_sphere_triangle_overlap_body const *b = (s_havok_sphere_triangle_overlap_body const *)b_;
	havok_timer_try_append("TtSphereTriangle");
	s_havok_sphere_triangle_overlap_shape const *sphere = a->shape;
	s_havok_sphere_triangle_overlap_shape const *triangle = b->shape;
	s_havok_sphere_triangle_overlap_transform const *frame = &b->placement->transform;
	__m128 const d = _mm_sub_ps(a->placement->transform.position, frame->position);
	__m128 row0 = frame->axes[0];
	__m128 row1 = frame->axes[1];
	__m128 row2 = frame->axes[2];
	__m128 row3 = row2;
	_MM_TRANSPOSE4_PS(row0, row1, row2, row3);
	__m128 centre = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row0, _mm_shuffle_ps(d, d, 0x00)),
		_mm_mul_ps(row1, _mm_shuffle_ps(d, d, 0x55))),
		_mm_mul_ps(row2, _mm_shuffle_ps(d, d, 0xaa)));
	s_havok_point_triangle_distance closest;
	havok_triangle_get_point_distance(&centre, triangle->corners, terms, &closest);
	if (triangle->radius + sphere->radius > closest.distance)
	{
		((c_havok_sphere_triangle_overlap_collector *)collector)->slot_1(a, b);
	}
	havok_timer_try_append("Et");
}

// the same query with the terms for the triangle's plane worked out first
// @retail 0x2f1690
void __cdecl havok_sphere_triangle_penetrations(void const *a_, void const *b_, void const *input, void *collector)
{
	float terms[4];
	s_havok_sphere_triangle_overlap_body const *a = (s_havok_sphere_triangle_overlap_body const *)a_;
	s_havok_sphere_triangle_overlap_body const *b = (s_havok_sphere_triangle_overlap_body const *)b_;
	havok_timer_try_append("TtSphereTriangle");
	s_havok_sphere_triangle_overlap_shape const *sphere = a->shape;
	s_havok_sphere_triangle_overlap_shape const *triangle = b->shape;
	havok_triangle_prepare_barycentric_terms(triangle->corners, terms);
	s_havok_sphere_triangle_overlap_transform const *frame = &b->placement->transform;
	__m128 const d = _mm_sub_ps(a->placement->transform.position, frame->position);
	__m128 row0 = frame->axes[0];
	__m128 row1 = frame->axes[1];
	__m128 row2 = frame->axes[2];
	__m128 row3 = row2;
	_MM_TRANSPOSE4_PS(row0, row1, row2, row3);
	__m128 centre_in_frame = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row0, _mm_shuffle_ps(d, d, 0x00)),
		_mm_mul_ps(row1, _mm_shuffle_ps(d, d, 0x55))),
		_mm_mul_ps(row2, _mm_shuffle_ps(d, d, 0xaa)));
	s_havok_point_triangle_distance closest;
	havok_triangle_get_point_distance(&centre_in_frame, triangle->corners, terms, &closest);
	if (triangle->radius + sphere->radius > closest.distance)
	{
		((c_havok_sphere_triangle_overlap_collector *)collector)->slot_1(a, b);
	}
	havok_timer_try_append("Et");
}
