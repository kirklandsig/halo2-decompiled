// @flags /O2 /GL-
// The physics library finds a corner of one box that faces a given face of another.
// A small nudge favors the corner nearer the other box's center when two or more
// corners reach equally far or nearly equally far toward the face.
#include "physlib_box_contact_candidate.h"
#include "sphere_box_contact.h"
#include "physlib_convex_pair.h"

#define k_physlib_box_face_tie_nudge 1e-5f

static __declspec(align(16)) const unsigned long g_physlib_vector_sign_mask[4] =
{
	k_physlib_float_sign_mask, k_physlib_float_sign_mask,
	k_physlib_float_sign_mask, k_physlib_float_sign_mask
};

// Copies a float into all four components of a vector.
inline __m128 physlib_box_face_broadcast_side(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_physlib_splat_x);
}

// Places a point by a transform.
inline __m128 physlib_box_face_transform_point(c_query_transform const *transform, __m128 const *point)
{
	__m128 const p = *point;
	__m128 const z = _mm_add_ps(_mm_mul_ps(transform->axes[2], _mm_shuffle_ps(p, p, k_physlib_splat_z)), transform->position);
	__m128 const y = _mm_mul_ps(transform->axes[1], _mm_shuffle_ps(p, p, k_physlib_splat_y));
	__m128 const x = _mm_mul_ps(transform->axes[0], _mm_shuffle_ps(p, p, k_physlib_splat_x));
	return _mm_add_ps(_mm_add_ps(x, y), z);
}

// The corner found, in the frames of both boxes, and the face that it faces. This is a view of
// s_physlib_box_contact_candidate.
// Axes zero through two name faces on the first box and three through five on the second.
// face_sign is 1 or -1, the sign of the offset from the first center to the second along the face axis.
struct s_physlib_box_face_candidate
{
	__m128 first_point;
	__m128 second_point;
	char unknown20[0x10];
	float face_sign;
	char unknown34[4];
	unsigned short axis;
};

// Copies the first component of a vector into all four.
inline __m128 physlib_box_face_splat_first(__m128 const single)
{
	return _mm_shuffle_ps(single, single, k_physlib_splat_x);
}

// Selects the corner of the second box facing a given face of the first and locates it in both frames. The
// signs of the face's axis in the second box's frame pick the corner; the nudge of 0.00001 decides where a
// component is nearly zero. The reference signs_ref is there to match the original's code.
// @retail 0x306b90
void c_physlib_box_face_support::physlib_box_first_face_support(s_physlib_box_face_candidate *face, int axis) const
{
	face->axis = (unsigned short)axis;
	__m128 &corner = face->second_point;
	__m128 axis_direction;
	axis_direction.m128_f32[0] = transform.axes[0].m128_f32[axis];
	axis_direction.m128_f32[3] = 0.0f;
	axis_direction.m128_f32[1] = transform.axes[1].m128_f32[axis];
	axis_direction.m128_f32[2] = transform.axes[2].m128_f32[axis];
	if (first_frame_center_offset.m128_f32[axis] < 0.0f)
	{
		face->face_sign = -1.0f;
		corner = second_extents;
	}
	else
	{
		face->face_sign = 1.0f;
		corner = _mm_xor_ps(second_extents, *(__m128 const *)g_physlib_vector_sign_mask);
	}
	float const side_value = face->face_sign;
	__m128 const zero = _mm_set_ss(0.0f);
	__m128 const positive_nudge = _mm_set_ss(k_physlib_box_face_tie_nudge);
	__m128 const positive = _mm_cmpgt_ps(second_frame_center_offset, physlib_box_face_splat_first(zero));
	__m128 const negative_nudge = {-k_physlib_box_face_tie_nudge, -k_physlib_box_face_tie_nudge, -k_physlib_box_face_tie_nudge, 0.0f};
	__m128 const nudge = _mm_or_ps(_mm_and_ps(positive, physlib_box_face_splat_first(positive_nudge)),
		_mm_andnot_ps(positive, negative_nudge));
	__m128 signs = _mm_add_ps(axis_direction, _mm_mul_ps(physlib_box_face_broadcast_side(side_value), nudge));
	__m128 &signs_ref = signs;
	signs_ref = _mm_and_ps(signs_ref, *(__m128 const *)g_physlib_vector_sign_mask);
	corner = _mm_xor_ps(corner, signs);
	face->first_point = physlib_box_face_transform_point(&transform, &face->second_point);
}

// Selects the corner of the first box facing a given face of the second and locates it in both frames, in the
// same way. The reference axis_bias_ref is there to match the original's code.
// @retail 0x306d00
void c_physlib_box_face_support::physlib_box_second_face_support(s_physlib_box_face_candidate *face, int axis) const
{
	face->axis = (unsigned short)(axis + k_physlib_box_second_face_axis_base);
	__m128 const axis_direction = transform.axes[axis];
	if (second_frame_center_offset.m128_f32[axis] < 0.0f)
	{
		face->face_sign = -1.0f;
		face->first_point = _mm_xor_ps(first_extents, *(__m128 const *)g_physlib_vector_sign_mask);
	}
	else
	{
		face->face_sign = 1.0f;
		face->first_point = first_extents;
	}
	__m128 const zero = _mm_set_ss(0.0f);
	__m128 const negative_nudge = _mm_set_ss(-k_physlib_box_face_tie_nudge);
	__m128 const positive = _mm_cmpgt_ps(first_frame_center_offset, physlib_box_face_splat_first(zero));
	__m128 const scale = _mm_set_ss(-face->face_sign);
	__m128 const positive_nudge = {k_physlib_box_face_tie_nudge, k_physlib_box_face_tie_nudge, k_physlib_box_face_tie_nudge, 0.0f};
	__m128 const nudge = _mm_or_ps(_mm_and_ps(positive, physlib_box_face_splat_first(negative_nudge)),
		_mm_andnot_ps(positive, positive_nudge));
	__m128 axis_bias = _mm_mul_ps(physlib_box_face_splat_first(scale), nudge);
	__m128 &axis_bias_ref = axis_bias;
	__m128 const signs = _mm_and_ps(_mm_add_ps(axis_direction, axis_bias_ref), *(__m128 const *)g_physlib_vector_sign_mask);
	__m128 const corner = _mm_xor_ps(face->first_point, signs);
	face->first_point = corner;
	// The corner in the second box's frame, by the inverse of the transform.
	__m128 const corner_offset = _mm_sub_ps(corner, transform.position);
	__m128 const column_0 = transform.axes[0];
	__m128 const column_1 = transform.axes[1];
	__m128 const column_2 = transform.axes[2];
	__m128 const xy_01 = _mm_shuffle_ps(column_0, column_1, k_pair_shuffle_xy_pair);
	__m128 const zw_01 = _mm_shuffle_ps(column_0, column_1, k_pair_shuffle_zw_pair);
	__m128 const xy_22 = _mm_shuffle_ps(column_2, column_2, k_pair_shuffle_xy_pair);
	__m128 const zw_22 = _mm_shuffle_ps(column_2, column_2, k_pair_shuffle_zw_pair);
	__m128 const row_0 = _mm_shuffle_ps(xy_01, xy_22, k_pair_shuffle_even_lanes);
	__m128 const row_1 = _mm_shuffle_ps(xy_01, xy_22, k_pair_shuffle_odd_lanes);
	__m128 const row_2 = _mm_shuffle_ps(zw_01, zw_22, k_pair_shuffle_even_lanes);
	face->second_point = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row_0, _mm_shuffle_ps(corner_offset, corner_offset, k_physlib_splat_x)),
		_mm_mul_ps(row_1, _mm_shuffle_ps(corner_offset, corner_offset, k_physlib_splat_y))),
		_mm_mul_ps(row_2, _mm_shuffle_ps(corner_offset, corner_offset, k_physlib_splat_z)));
}
