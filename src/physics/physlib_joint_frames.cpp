// @flags /O2 /arch:SSE /Gr
// Joint frames locate the pivot on each body and define the directions the joint can move.
// The extra indirection through parameter addresses matches the original code.
#include "base_definitions.h"
#include "physlib_constraint_builders.h"
#include "physlib_components.h"
#include "physlib_joint_solver.h"
#include <math.h>

PRIVATE __forceinline void physlib_vector_normalize(__m128 *vector)
{
	__m128 value = *vector;
	__m128 squares = _mm_mul_ps(value, value);
	__m128 norm_squared = _mm_add_ss(_mm_shuffle_ps(squares, squares, k_physlib_splat_z),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, k_physlib_splat_y), squares));
	// One Newton step refines the reciprocal length estimated from the three spatial components.
	__m128 estimate = _mm_rsqrt_ss(norm_squared);
	__m128 correction = _mm_sub_ss(_mm_set_ss(3.0f), _mm_mul_ss(_mm_mul_ss(norm_squared, estimate), estimate));
	__m128 inverse_length = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), estimate), correction);
	*vector = _mm_mul_ps(_mm_shuffle_ps(inverse_length, inverse_length, k_physlib_splat_x), value);
}

// Stores each body's pivot and normalizes its plane and twist axes. Only their directions matter.
// @retail 0x1ce700
void s_physlib_ragdoll_frames::physlib_ragdoll_frames_initialize(c_physlib_rigid_body_view *first_body,
	c_physlib_rigid_body_view *second_body, __m128 const *anchor_a, __m128 const *anchor_b, __m128 const *plane_a,
	__m128 const *plane_b, __m128 const *twist_a, __m128 const *twist_b)
{
	c_physlib_rigid_body_view *const *body_b_address = &second_body;
	body_a = first_body;
	body_b = *body_b_address;
	pivot_a = *anchor_a;
	pivot_b = *anchor_b;
	plane_axis_a = *plane_a;
	physlib_vector_normalize(&plane_axis_a);
	plane_axis_b = *plane_b;
	physlib_vector_normalize(&plane_axis_b);
	twist_axis_a = *twist_a;
	physlib_vector_normalize(&twist_axis_a);
	twist_axis_b = *twist_b;
	physlib_vector_normalize(&twist_axis_b);
}

PRIVATE __forceinline __m128 physlib_vector_cross_product(__m128 left, __m128 right)
{
	__m128 reverse = _mm_mul_ps(_mm_shuffle_ps(left, left, k_joint_shuffle_zxy),
		_mm_shuffle_ps(right, right, k_joint_shuffle_yzx));
	__m128 forward = _mm_mul_ps(_mm_shuffle_ps(left, left, k_joint_shuffle_yzx),
		_mm_shuffle_ps(right, right, k_joint_shuffle_zxy));
	return _mm_sub_ps(forward, reverse);
}

// Stores both pivots and normalizes the axles and reference directions.
// The reference directions set the zero angle for the hinge limits.
// Crossing A's reference direction with its axle gives the perpendicular used to measure the angle.
// @retail 0x1ce2f0
void s_physlib_limited_hinge_frames::physlib_limited_hinge_frames_initialize(c_physlib_rigid_body_view *first_body, c_physlib_rigid_body_view *second_body,
	__m128 const *anchor_a, __m128 const *anchor_b, __m128 const *axis_a,
	__m128 const *axis_b, __m128 const *ref_a, __m128 const *ref_b)
{
	c_physlib_rigid_body_view *const *body_b_address = &second_body;
	body_a = first_body;
	body_b = *body_b_address;
	pivot_a = *anchor_a;
	pivot_b = *anchor_b;
	axle_a = *axis_a;
	axle_b = *axis_b;
	physlib_vector_normalize(&axle_a);
	physlib_vector_normalize(&axle_b);
	reference_a = *ref_a;
	physlib_vector_normalize(&reference_a);
	__m128 const *const *reference_address = &ref_b;
	reference_b = **reference_address;
	physlib_vector_normalize(&reference_b);
	perpendicular_a = physlib_vector_cross_product(reference_a, axle_a);
}

// Stores both pivots, B's axle and two directions perpendicular to A's axle.
// The solver constrains bending by keeping B's axle perpendicular to both directions.
// @retail 0x1ce4f0
void s_physlib_hinge_frames::physlib_hinge_frames_initialize(c_physlib_rigid_body_view *first_body,
	c_physlib_rigid_body_view *second_body,
	__m128 const *anchor_a, __m128 const *anchor_b, __m128 const *axis_a, __m128 const *axis_b)
{
	c_physlib_rigid_body_view *const *body_b_address = &second_body;
	body_a = first_body;
	body_b = *body_b_address;
	pivot_a = *anchor_a;
	pivot_b = *anchor_b;
	__m128 axle_a = *axis_a;
	axle_b = *axis_b;
	physlib_vector_normalize(&axle_a);
	physlib_vector_normalize(&axle_b);
	// The float views allow individual components to be compared and rearranged.
	real min_xy = fabsf(((real *)&axle_a)[0]);
	real abs_y = fabsf(((real *)&axle_a)[1]);
	real abs_z = fabsf(((real *)&axle_a)[2]);
	long zero_index = 0;
	long positive_index = 1;
	long negative_index = 2;

	// Dropping the smallest component keeps the perpendicular well away from zero.
	if (min_xy > abs_y)
	{
		positive_index = 0;
		zero_index = 1;
		min_xy = abs_y;
	}
	if (min_xy > abs_z)
	{
		negative_index = zero_index;
		zero_index = 2;
	}
	real *perpendicular = (real *)&first_perpendicular_a;
	perpendicular[zero_index] = 0.0f;
	perpendicular[positive_index] = ((real *)&axle_a)[negative_index];
	perpendicular[negative_index] = -((real *)&axle_a)[positive_index];
	physlib_vector_normalize(&first_perpendicular_a);
	second_perpendicular_a = physlib_vector_cross_product(axle_a, first_perpendicular_a);
}

// Stores the slider's pivots, travel axes, B's normal and the target orientation of B relative to A.
// Each travel axis and its supplied normal define a frame.
// Multiplying frame A by the transpose of frame B gives the slider's relative rotation.
// @retail 0x1ce970
void s_physlib_prismatic_frames::physlib_prismatic_frames_initialize(c_physlib_rigid_body_view *first_body,
	c_physlib_rigid_body_view *second_body, __m128 const *anchor_a, __m128 const *anchor_b, __m128 const *slide_a,
	__m128 const *slide_b, __m128 const *normal_a, __m128 const *normal_b)
{
	c_physlib_rigid_body_view *const *body_b_address = &second_body;
	body_a = first_body;
	body_b = *body_b_address;
	pivot_a = *anchor_a;
	pivot_b = *anchor_b;
	axis_a = *slide_a;
	axis_b = *slide_b;
	physlib_vector_normalize(&axis_a);
	physlib_vector_normalize(&axis_b);
	__m128 perpendicular_a = *normal_a;
	perpendicular_b = *normal_b;
	physlib_vector_normalize(&perpendicular_a);
	physlib_vector_normalize(&perpendicular_b);
	__m128 binormal_b = physlib_vector_cross_product(axis_b, perpendicular_b);
	s_physlib_rotation frame_a;
	s_physlib_rotation transpose_b;
	frame_a.m_col0.m_quad = _mm_load_ps((real const *)&axis_a);
	frame_a.m_col1.m_quad = perpendicular_a;
	frame_a.m_col2.m_quad = physlib_vector_cross_product(axis_a, perpendicular_a);
	// Each row of B becomes a column, assembled one component at a time.
	transpose_b.m_col0.set(((real *)&axis_b)[0], ((real *)&perpendicular_b)[0], ((real *)&binormal_b)[0]);
	transpose_b.m_col1.set(((real *)&axis_b)[1], ((real *)&perpendicular_b)[1], ((real *)&binormal_b)[1]);
	transpose_b.m_col2.set(((real *)&axis_b)[2], ((real *)&perpendicular_b)[2], ((real *)&binormal_b)[2]);
	relative_rotation.physlib_rotation_multiply(&frame_a, &transpose_b);
}
