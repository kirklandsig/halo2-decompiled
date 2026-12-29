// @flags /O2 /GL-
// Sphere and triangle overlap tests work in the triangle's local frame.
// The triangle extends by its own radius in every direction. The tests report a pair only
// when the computed distance is less than the sum of both radii. They ignore the contact tolerance.
// If all three corner weights exceed -0.001, they use the distance to the plane even just beyond an edge.
#include "physlib_agent_queries.h"
#include "physlib_triangle_distance.h"
#include "physlib_timer_marks.h"
#include "physlib_sphere_triangle.h"
#include "physlib_sphere_triangle_penetrations.h"
#include "physlib_triangle_distance_queries.h"

// The receiver of overlapping pairs. This view of c_physlib_collision_body_pair_collector (physlib_flip_collectors.h)
// gives its add method the body type used here.
class c_physlib_sphere_triangle_overlap_collector
{
public:
	virtual void unused_destructor_slot() {}
	virtual void add_pair(s_physlib_sphere_triangle_test_body const *sphere_side,
		s_physlib_sphere_triangle_test_body const *triangle_side) {}
};

// Reports the pair if the sphere overlaps the rounded triangle.
// The test uses the barycentric terms that the agent computed once, in its constructor.
// They tell where on the triangle a point lies.
// @retail 0x2f1560
void c_physlib_sphere_triangle_agent::get_penetrations(void const *sphere_body, void const *triangle_body, void const *input, void *collector)
{
	// The dispatcher passes both bodies through the generic pair interface.
	s_physlib_sphere_triangle_test_body const *sphere_side = (s_physlib_sphere_triangle_test_body const *)sphere_body;
	s_physlib_sphere_triangle_test_body const *triangle_side =
		(s_physlib_sphere_triangle_test_body const *)triangle_body;
	physlib_timer_try_append("TtSphereTriangle");
	s_physlib_sphere_triangle_test_shape const *sphere = sphere_side->shape;
	s_physlib_sphere_triangle_test_shape const *triangle = triangle_side->shape;
	c_query_transform const *frame = &triangle_side->placement->transform;
	__m128 const world_offset = _mm_sub_ps(sphere_side->placement->transform.position, frame->position);
	__m128 row0 = frame->axes[0];
	__m128 row1 = frame->axes[1];
	__m128 row2 = frame->axes[2];
	// The transpose needs a fourth column. Only the first three coordinates matter.
	__m128 row3 = row2;
	_MM_TRANSPOSE4_PS(row0, row1, row2, row3);
	__m128 centre_in_frame = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row0, _mm_shuffle_ps(world_offset, world_offset, _MM_SHUFFLE(0, 0, 0, 0))),
		_mm_mul_ps(row1, _mm_shuffle_ps(world_offset, world_offset, _MM_SHUFFLE(1, 1, 1, 1)))),
		_mm_mul_ps(row2, _mm_shuffle_ps(world_offset, world_offset, _MM_SHUFFLE(2, 2, 2, 2))));
	s_physlib_point_triangle_distance closest;
	physlib_triangle_get_point_distance(&centre_in_frame, triangle->corners, terms, &closest);
	if (triangle->radius + sphere->radius > closest.distance)
	{
		((c_physlib_sphere_triangle_overlap_collector *)collector)->add_pair(sphere_side, triangle_side);
	}
	physlib_timer_try_append("Et");
}

// Reports a pair without an agent if the computed distance is less than the sum of the radii.
// The face margin can make a sphere tangent to an edge count as overlapping.
// With no agent to cache the barycentric terms, each query computes them from the triangle corners.
// @retail 0x2f1690
void __cdecl physlib_sphere_triangle_penetrations(void const *sphere_body, void const *triangle_body, void const *input, void *collector)
{
	float terms[k_physlib_triangle_term_count];
	// The dispatcher passes both bodies through the generic pair interface.
	s_physlib_sphere_triangle_test_body const *sphere_side = (s_physlib_sphere_triangle_test_body const *)sphere_body;
	s_physlib_sphere_triangle_test_body const *triangle_side =
		(s_physlib_sphere_triangle_test_body const *)triangle_body;
	physlib_timer_try_append("TtSphereTriangle");
	s_physlib_sphere_triangle_test_shape const *sphere = sphere_side->shape;
	s_physlib_sphere_triangle_test_shape const *triangle = triangle_side->shape;
	physlib_triangle_prepare_barycentric_terms(triangle->corners, terms);
	c_query_transform const *frame = &triangle_side->placement->transform;
	__m128 const world_offset = _mm_sub_ps(sphere_side->placement->transform.position, frame->position);
	__m128 row0 = frame->axes[0];
	__m128 row1 = frame->axes[1];
	__m128 row2 = frame->axes[2];
	// The transpose needs a fourth column. Only the first three coordinates matter.
	__m128 row3 = row2;
	_MM_TRANSPOSE4_PS(row0, row1, row2, row3);
	__m128 centre_in_frame = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row0, _mm_shuffle_ps(world_offset, world_offset, _MM_SHUFFLE(0, 0, 0, 0))),
		_mm_mul_ps(row1, _mm_shuffle_ps(world_offset, world_offset, _MM_SHUFFLE(1, 1, 1, 1)))),
		_mm_mul_ps(row2, _mm_shuffle_ps(world_offset, world_offset, _MM_SHUFFLE(2, 2, 2, 2))));
	s_physlib_point_triangle_distance closest;
	physlib_triangle_get_point_distance(&centre_in_frame, triangle->corners, terms, &closest);
	if (triangle->radius + sphere->radius > closest.distance)
	{
		((c_physlib_sphere_triangle_overlap_collector *)collector)->add_pair(sphere_side, triangle_side);
	}
	physlib_timer_try_append("Et");
}
