// @flags /O2 /arch:SSE /Gr
// Joint frames locate the pivot on each body and define the directions the joint can move.
// The extra indirection through parameter addresses matches the original code.
#include "base_definitions.h"
#include "havok_components.h"
#include <math.h>

PRIVATE __forceinline void havok_vector_normalize(__m128 *vector)
{
	__m128 value = *vector;
	__m128 squares = _mm_mul_ps(value, value);
	__m128 norm_squared = _mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares));
	// One Newton step refines the reciprocal length estimated from the three spatial components.
	__m128 estimate = _mm_rsqrt_ss(norm_squared);
	__m128 correction = _mm_sub_ss(_mm_set_ss(3.0f), _mm_mul_ss(_mm_mul_ss(norm_squared, estimate), estimate));
	__m128 inverse_length = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), estimate), correction);
	*vector = _mm_mul_ps(_mm_shuffle_ps(inverse_length, inverse_length, 0), value);
}

struct s_havok_ragdoll_frames
{
	hkRigidBody *body_a;
	hkRigidBody *body_b;
	__m128 pivot_a;
	__m128 pivot_b;
	__m128 plane_axis_a;
	__m128 plane_axis_b;
	__m128 twist_axis_a;
	__m128 twist_axis_b;
	void havok_ragdoll_frames_initialize(hkRigidBody *first_body, hkRigidBody *second_body,
		__m128 const *anchor_a, __m128 const *anchor_b, __m128 const *plane_a,
		__m128 const *plane_b, __m128 const *twist_a, __m128 const *twist_b);
};

// Each body supplies its own plane and twist axes. Only their directions matter.
// @retail 0x1ce700
void s_havok_ragdoll_frames::havok_ragdoll_frames_initialize(hkRigidBody *first_body, hkRigidBody *second_body,
	__m128 const *anchor_a, __m128 const *anchor_b, __m128 const *plane_a,
	__m128 const *plane_b, __m128 const *twist_a, __m128 const *twist_b)
{
	hkRigidBody *const *body_b_address = &second_body;
	body_a = first_body;
	body_b = *body_b_address;
	pivot_a = *anchor_a;
	pivot_b = *anchor_b;
	plane_axis_a = *plane_a;
	havok_vector_normalize(&plane_axis_a);
	plane_axis_b = *plane_b;
	havok_vector_normalize(&plane_axis_b);
	twist_axis_a = *twist_a;
	havok_vector_normalize(&twist_axis_a);
	twist_axis_b = *twist_b;
	havok_vector_normalize(&twist_axis_b);
}

struct s_havok_limited_hinge_frames
{
	hkRigidBody *body_a;
	hkRigidBody *body_b;
	__m128 pivot_a;
	__m128 pivot_b;
	__m128 axle_a;
	__m128 axle_b;
	__m128 perpendicular_a;
	__m128 reference_a;
	__m128 reference_b;
	void havok_limited_hinge_frames_initialize(hkRigidBody *first_body, hkRigidBody *second_body,
		__m128 const *anchor_a, __m128 const *anchor_b, __m128 const *axis_a,
		__m128 const *axis_b, __m128 const *ref_a, __m128 const *ref_b);
};

PRIVATE __forceinline __m128 havok_vector_cross_product(__m128 left, __m128 right)
{
	__m128 reverse = _mm_mul_ps(_mm_shuffle_ps(left, left, 0xd2), _mm_shuffle_ps(right, right, 0xc9));
	__m128 forward = _mm_mul_ps(_mm_shuffle_ps(left, left, 0xc9), _mm_shuffle_ps(right, right, 0xd2));
	return _mm_sub_ps(forward, reverse);
}

// The reference directions set the zero angle for the hinge limits.
// @retail 0x1ce2f0
void s_havok_limited_hinge_frames::havok_limited_hinge_frames_initialize(hkRigidBody *first_body, hkRigidBody *second_body,
	__m128 const *anchor_a, __m128 const *anchor_b, __m128 const *axis_a,
	__m128 const *axis_b, __m128 const *ref_a, __m128 const *ref_b)
{
	hkRigidBody *const *body_b_address = &second_body;
	body_a = first_body;
	body_b = *body_b_address;
	pivot_a = *anchor_a;
	pivot_b = *anchor_b;
	axle_a = *axis_a;
	axle_b = *axis_b;
	havok_vector_normalize(&axle_a);
	havok_vector_normalize(&axle_b);
	reference_a = *ref_a;
	havok_vector_normalize(&reference_a);
	__m128 const *const *reference_address = &ref_b;
	reference_b = **reference_address;
	havok_vector_normalize(&reference_b);
	perpendicular_a = havok_vector_cross_product(reference_a, axle_a);
}

struct s_havok_hinge_frames
{
	hkRigidBody *body_a;
	hkRigidBody *body_b;
	__m128 pivot_a;
	__m128 pivot_b;
	__m128 axle_b;
	// The plain hinge description calls this first perpendicular axle_a.
	__m128 first_perpendicular_a;
	__m128 second_perpendicular_a;
	void havok_hinge_frames_initialize(hkRigidBody *first_body, hkRigidBody *second_body,
		__m128 const *anchor_a, __m128 const *anchor_b, __m128 const *axis_a, __m128 const *axis_b);
};

// The first body needs two directions perpendicular to its axle to constrain bending.
// @retail 0x1ce4f0
void s_havok_hinge_frames::havok_hinge_frames_initialize(hkRigidBody *first_body, hkRigidBody *second_body,
	__m128 const *anchor_a, __m128 const *anchor_b, __m128 const *axis_a, __m128 const *axis_b)
{
	hkRigidBody *const *body_b_address = &second_body;
	body_a = first_body;
	body_b = *body_b_address;
	pivot_a = *anchor_a;
	pivot_b = *anchor_b;
	__m128 axle_a = *axis_a;
	axle_b = *axis_b;
	havok_vector_normalize(&axle_a);
	havok_vector_normalize(&axle_b);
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
	havok_vector_normalize(&first_perpendicular_a);
	second_perpendicular_a = havok_vector_cross_product(axle_a, first_perpendicular_a);
}

struct s_havok_rotation_matrix
{
	hkRotation field_0;
	void havok_rotation_multiply(hkRotation const *left, hkRotation const *right);
};

struct s_havok_prismatic_frames
{
	hkRigidBody *body_a;
	hkRigidBody *body_b;
	__m128 pivot_a;
	__m128 pivot_b;
	__m128 axis_a;
	__m128 axis_b;
	__m128 perpendicular_b;
	s_havok_rotation_matrix relative_rotation;
	void havok_prismatic_frames_initialize(hkRigidBody *first_body, hkRigidBody *second_body,
		__m128 const *anchor_a, __m128 const *anchor_b, __m128 const *slide_a,
		__m128 const *slide_b, __m128 const *normal_a, __m128 const *normal_b);
};

// Multiplying frame A by the transpose of frame B gives the slider's relative rotation.
// @retail 0x1ce970
void s_havok_prismatic_frames::havok_prismatic_frames_initialize(hkRigidBody *first_body, hkRigidBody *second_body,
	__m128 const *anchor_a, __m128 const *anchor_b, __m128 const *slide_a,
	__m128 const *slide_b, __m128 const *normal_a, __m128 const *normal_b)
{
	hkRigidBody *const *body_b_address = &second_body;
	body_a = first_body;
	body_b = *body_b_address;
	pivot_a = *anchor_a;
	pivot_b = *anchor_b;
	axis_a = *slide_a;
	axis_b = *slide_b;
	havok_vector_normalize(&axis_a);
	havok_vector_normalize(&axis_b);
	__m128 perpendicular_a = *normal_a;
	perpendicular_b = *normal_b;
	havok_vector_normalize(&perpendicular_a);
	havok_vector_normalize(&perpendicular_b);
	__m128 binormal_b = havok_vector_cross_product(axis_b, perpendicular_b);
	hkRotation frame_a;
	hkRotation transpose_b;
	frame_a.m_col0.m_quad = _mm_load_ps((real const *)&axis_a);
	frame_a.m_col1.m_quad = perpendicular_a;
	frame_a.m_col2.m_quad = havok_vector_cross_product(axis_a, perpendicular_a);
	transpose_b.m_col0.set(((real *)&axis_b)[0], ((real *)&perpendicular_b)[0], ((real *)&binormal_b)[0]);
	transpose_b.m_col1.set(((real *)&axis_b)[1], ((real *)&perpendicular_b)[1], ((real *)&binormal_b)[1]);
	transpose_b.m_col2.set(((real *)&axis_b)[2], ((real *)&perpendicular_b)[2], ((real *)&binormal_b)[2]);
	relative_rotation.havok_rotation_multiply(&frame_a, &transpose_b);
}
