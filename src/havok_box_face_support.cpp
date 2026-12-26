// @flags /O2 /GL-
// Havok (third-party physics library): finds the corner of one box that reaches furthest toward a given face
// of another. Where several corners reach equally far, a small nudge picks the one nearest to the other box's
// centre.
#include <xmmintrin.h>

#define k_havok_box_second_face_axis_base 3
#define k_havok_box_face_tie_nudge 1e-5f

static __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4] = {0x80000000, 0x80000000, 0x80000000, 0x80000000};

// Copies a float into all four components of a vector.
inline __m128 havok_box_face_broadcast_side(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

struct s_havok_relative_box_transform
{
	__m128 axes[3];
	__m128 position;
};

// Places a point by a transform.
inline __m128 havok_box_face_transform_point(s_havok_relative_box_transform const *transform, __m128 const *point)
{
	__m128 const p = *point;
	__m128 const z = _mm_add_ps(_mm_mul_ps(transform->axes[2], _mm_shuffle_ps(p, p, 0xaa)), transform->position);
	__m128 const y = _mm_mul_ps(transform->axes[1], _mm_shuffle_ps(p, p, 0x55));
	__m128 const x = _mm_mul_ps(transform->axes[0], _mm_shuffle_ps(p, p, 0x00));
	return _mm_add_ps(_mm_add_ps(x, y), z);
}

// Axes zero through two name faces on the first box and three through five on the second.
struct s_havok_box_face_candidate
{
	__m128 first_point;
	__m128 second_point;
	char unknown20[0x10];
	float face_sign;
	char unknown34[4];
	unsigned short axis;
};

// Copies the first component of a vector into all four.
inline __m128 havok_box_face_splat_first(__m128 const single)
{
	return _mm_shuffle_ps(single, single, 0);
}

// The transform maps points from the second box into the first and both offsets run from the first centre to the second.
class c_havok_box_face_support
{
public:
	char unknown0[0x20];
	__m128 first_extents;
	__m128 second_extents;
	char unknown40[0x30];
	s_havok_relative_box_transform transform;
	__m128 first_frame_center_offset;
	__m128 second_frame_center_offset;

	void havok_box_first_face_support(s_havok_box_face_candidate *face, int axis) const;
	void havok_box_second_face_support(s_havok_box_face_candidate *face, int axis) const;
};

// Selects the corner of the second box facing a given face of the first and locates it in both frames. The
// signs of the face's axis in the second box's frame pick the corner; the nudge of 0.00001 decides where a
// component is nearly zero. The reference signs_ref is there to match the original's code.
// @retail 0x306b90
void c_havok_box_face_support::havok_box_first_face_support(s_havok_box_face_candidate *face, int axis) const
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
		corner = _mm_xor_ps(second_extents, *(__m128 const *)g_havok_vector_sign_mask);
	}
	float const side_value = face->face_sign;
	__m128 const zero = _mm_set_ss(0.0f);
	__m128 const positive_nudge = _mm_set_ss(k_havok_box_face_tie_nudge);
	__m128 const positive = _mm_cmpgt_ps(second_frame_center_offset, havok_box_face_splat_first(zero));
	__m128 const negative_nudge = {-k_havok_box_face_tie_nudge, -k_havok_box_face_tie_nudge, -k_havok_box_face_tie_nudge, 0.0f};
	__m128 const nudge = _mm_or_ps(_mm_and_ps(positive, havok_box_face_splat_first(positive_nudge)),
		_mm_andnot_ps(positive, negative_nudge));
	__m128 signs = _mm_add_ps(axis_direction, _mm_mul_ps(havok_box_face_broadcast_side(side_value), nudge));
	__m128 &signs_ref = signs;
	signs_ref = _mm_and_ps(signs_ref, *(__m128 const *)g_havok_vector_sign_mask);
	corner = _mm_xor_ps(corner, signs);
	face->first_point = havok_box_face_transform_point(&transform, &face->second_point);
}

// Selects the corner of the first box facing a given face of the second and locates it in both frames, in the
// same way. The reference axis_bias_ref is there to match the original's code.
// @retail 0x306d00
void c_havok_box_face_support::havok_box_second_face_support(s_havok_box_face_candidate *face, int axis) const
{
	face->axis = (unsigned short)(axis + k_havok_box_second_face_axis_base);
	__m128 const axis_direction = transform.axes[axis];
	if (second_frame_center_offset.m128_f32[axis] < 0.0f)
	{
		face->face_sign = -1.0f;
		face->first_point = _mm_xor_ps(first_extents, *(__m128 const *)g_havok_vector_sign_mask);
	}
	else
	{
		face->face_sign = 1.0f;
		face->first_point = first_extents;
	}
	__m128 const zero = _mm_set_ss(0.0f);
	__m128 const negative_nudge = _mm_set_ss(-k_havok_box_face_tie_nudge);
	__m128 const positive = _mm_cmpgt_ps(first_frame_center_offset, havok_box_face_splat_first(zero));
	__m128 const scale = _mm_set_ss(-face->face_sign);
	__m128 const positive_nudge = {k_havok_box_face_tie_nudge, k_havok_box_face_tie_nudge, k_havok_box_face_tie_nudge, 0.0f};
	__m128 const nudge = _mm_or_ps(_mm_and_ps(positive, havok_box_face_splat_first(negative_nudge)),
		_mm_andnot_ps(positive, positive_nudge));
	__m128 axis_bias = _mm_mul_ps(havok_box_face_splat_first(scale), nudge);
	__m128 &axis_bias_ref = axis_bias;
	__m128 const signs = _mm_and_ps(_mm_add_ps(axis_direction, axis_bias_ref), *(__m128 const *)g_havok_vector_sign_mask);
	__m128 const corner = _mm_xor_ps(face->first_point, signs);
	face->first_point = corner;
	// The corner in the second box's frame, by the inverse of the transform.
	__m128 const corner_offset = _mm_sub_ps(corner, transform.position);
	__m128 const column_0 = transform.axes[0];
	__m128 const column_1 = transform.axes[1];
	__m128 const column_2 = transform.axes[2];
	__m128 const xy_01 = _mm_shuffle_ps(column_0, column_1, 0x44);
	__m128 const zw_01 = _mm_shuffle_ps(column_0, column_1, 0xee);
	__m128 const xy_22 = _mm_shuffle_ps(column_2, column_2, 0x44);
	__m128 const zw_22 = _mm_shuffle_ps(column_2, column_2, 0xee);
	__m128 const row_0 = _mm_shuffle_ps(xy_01, xy_22, 0x88);
	__m128 const row_1 = _mm_shuffle_ps(xy_01, xy_22, 0xdd);
	__m128 const row_2 = _mm_shuffle_ps(zw_01, zw_22, 0x88);
	face->second_point = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row_0, _mm_shuffle_ps(corner_offset, corner_offset, 0x00)),
		_mm_mul_ps(row_1, _mm_shuffle_ps(corner_offset, corner_offset, 0x55))),
		_mm_mul_ps(row_2, _mm_shuffle_ps(corner_offset, corner_offset, 0xaa)));
}
