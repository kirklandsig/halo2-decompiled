// @flags /O2 /GL-
// Sphere and triangle overlap tests work in the triangle's local frame.
// They report a pair only when the distance to the sphere's centre is less than the sum
// of the radii. Exact tangency and the contact tolerance do not count.
#include "havok_agent_queries.h"
#include "havok_triangle_distance.h"
#include "havok_timer_marks.h"
#include "havok_sphere_triangle.h"
#include "havok_sphere_triangle_penetrations.h"
#include "havok_triangle_distance_queries.h"

// Both shapes supply a radius. Only the triangle supplies corners.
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

struct s_havok_sphere_triangle_overlap_placement
{
	__m128 field_0;
	__m128 field_10;
	s_havok_sphere_triangle_overlap_transform transform;
};

struct s_havok_sphere_triangle_overlap_body
{
	s_havok_sphere_triangle_overlap_shape const *shape;
	long key;
	s_havok_sphere_triangle_overlap_placement const *placement;
	s_havok_sphere_triangle_overlap_body const *parent;
};

class c_havok_sphere_triangle_overlap_collector
{
public:
	virtual void slot_0() {}
	virtual void slot_1(s_havok_sphere_triangle_overlap_body const *a, s_havok_sphere_triangle_overlap_body const *b) {}
};

// The agent reuses the projection terms it computed when the pair formed.
// @retail 0x2f1560
void c_havok_sphere_triangle_agent::get_penetrations(void const *sphere_body, void const *triangle_body, void const *input, void *collector)
{
	s_havok_sphere_triangle_overlap_body const *a = (s_havok_sphere_triangle_overlap_body const *)sphere_body;
	s_havok_sphere_triangle_overlap_body const *b = (s_havok_sphere_triangle_overlap_body const *)triangle_body;
	havok_timer_try_append("TtSphereTriangle");
	s_havok_sphere_triangle_overlap_shape const *sphere = a->shape;
	s_havok_sphere_triangle_overlap_shape const *triangle = b->shape;
	s_havok_sphere_triangle_overlap_transform const *frame = &b->placement->transform;
	__m128 const world_offset = _mm_sub_ps(a->placement->transform.position, frame->position);
	__m128 row0 = frame->axes[0];
	__m128 row1 = frame->axes[1];
	__m128 row2 = frame->axes[2];
	__m128 row3 = row2;
	_MM_TRANSPOSE4_PS(row0, row1, row2, row3);
	__m128 centre_in_frame = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row0, _mm_shuffle_ps(world_offset, world_offset, 0x00)),
		_mm_mul_ps(row1, _mm_shuffle_ps(world_offset, world_offset, 0x55))),
		_mm_mul_ps(row2, _mm_shuffle_ps(world_offset, world_offset, 0xaa)));
	s_havok_point_triangle_distance closest;
	havok_triangle_get_point_distance(&centre_in_frame, triangle->corners, terms, &closest);
	if (triangle->radius + sphere->radius > closest.distance)
	{
		((c_havok_sphere_triangle_overlap_collector *)collector)->slot_1(a, b);
	}
	havok_timer_try_append("Et");
}

// Without an agent, each query computes the projection terms from the triangle corners.
// @retail 0x2f1690
void __cdecl havok_sphere_triangle_penetrations(void const *sphere_body, void const *triangle_body, void const *input, void *collector)
{
	float terms[4];
	s_havok_sphere_triangle_overlap_body const *a = (s_havok_sphere_triangle_overlap_body const *)sphere_body;
	s_havok_sphere_triangle_overlap_body const *b = (s_havok_sphere_triangle_overlap_body const *)triangle_body;
	havok_timer_try_append("TtSphereTriangle");
	s_havok_sphere_triangle_overlap_shape const *sphere = a->shape;
	s_havok_sphere_triangle_overlap_shape const *triangle = b->shape;
	havok_triangle_prepare_barycentric_terms(triangle->corners, terms);
	s_havok_sphere_triangle_overlap_transform const *frame = &b->placement->transform;
	__m128 const world_offset = _mm_sub_ps(a->placement->transform.position, frame->position);
	__m128 row0 = frame->axes[0];
	__m128 row1 = frame->axes[1];
	__m128 row2 = frame->axes[2];
	__m128 row3 = row2;
	_MM_TRANSPOSE4_PS(row0, row1, row2, row3);
	__m128 centre_in_frame = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row0, _mm_shuffle_ps(world_offset, world_offset, 0x00)),
		_mm_mul_ps(row1, _mm_shuffle_ps(world_offset, world_offset, 0x55))),
		_mm_mul_ps(row2, _mm_shuffle_ps(world_offset, world_offset, 0xaa)));
	s_havok_point_triangle_distance closest;
	havok_triangle_get_point_distance(&centre_in_frame, triangle->corners, terms, &closest);
	if (triangle->radius + sphere->radius > closest.distance)
	{
		((c_havok_sphere_triangle_overlap_collector *)collector)->slot_1(a, b);
	}
	havok_timer_try_append("Et");
}
