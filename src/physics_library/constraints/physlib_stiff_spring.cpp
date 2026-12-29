// Fills in the description of a stiff spring, a joint that holds two anchors on two rigid bodies a rest length apart.
// The rest length starts as the distance between the anchors in world space. The component joint builder
// (physlib_component_constraints.cpp) calls this function and then substitutes the model's rest length.
#include "physlib_shuffle_orders.h"
#include "base_definitions.h"
#include "physlib_components.h"
#include "physlib_query_transform.h"
#include "physlib_constraint_builders.h"
// @flags /O2 /arch:SSE /Gr

// Store the pivots in body coordinates and measure their initial distance in world space.
// The shuffles select the squared y and z differences. Adding them to the squared x difference
// gives the squared distance in three dimensions. The fourth lane has no spatial coordinate.
// The component joint builder replaces that distance with the physics model's rest length.
// @retail 0x1ce8d0
void s_physlib_spring_anchors::physlib_spring_anchors_initialize(c_physlib_rigid_body_view *first_body, c_physlib_rigid_body_view *second_body, const __m128 *first_pivot, const __m128 *second_pivot)
{
	// Written this way to match the original's code.
	c_physlib_rigid_body_view *const *second_body_slot = &second_body;
	body_a = first_body;
	body_b = *second_body_slot;
	pivot_a = *first_pivot;
	pivot_b = *second_pivot;

	c_transformed_point world_a, world_b;
	world_a.transform(&first_body->m_motion->m_transform, first_pivot);
	world_b.transform(&(*second_body_slot)->m_motion->m_transform, second_pivot);
	__m128 delta = _mm_sub_ps(world_a.value, world_b.value);
	delta = _mm_mul_ps(delta, delta);
	__m128 xy_squared = _mm_add_ss(_mm_shuffle_ps(delta, delta, k_shuffle_splat_y), delta);
	delta = _mm_add_ss(_mm_shuffle_ps(delta, delta, k_shuffle_splat_z), xy_squared);
	delta = _mm_sqrt_ss(delta);
	real distance;
	_mm_store_ss(&distance, delta);
	rest_length = distance;
}
