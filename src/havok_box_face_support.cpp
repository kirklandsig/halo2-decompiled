// @flags /O2 /GL-
// Havok (third-party physics library): a box face picked by axis: its
// outward normal, nudged off the axis for a stable contact, and that normal
// placed by the box's transform.
#include <xmmintrin.h>

static __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4] = {0x80000000, 0x80000000, 0x80000000, 0x80000000};

// a value in all four terms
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

// a point placed by a transform
inline __m128 havok_box_face_transform_point(s_havok_relative_box_transform const *transform, __m128 const *point)
{
	__m128 const p = *point;
	__m128 const z = _mm_add_ps(_mm_mul_ps(transform->axes[2], _mm_shuffle_ps(p, p, 0xaa)), transform->position);
	__m128 const y = _mm_mul_ps(transform->axes[1], _mm_shuffle_ps(p, p, 0x55));
	__m128 const x = _mm_mul_ps(transform->axes[0], _mm_shuffle_ps(p, p, 0x00));
	return _mm_add_ps(_mm_add_ps(x, y), z);
}

// a face of one of two boxes: its normal in both frames, which side it lies
// on and which axis it is (0 to 2 for the first box, 3 to 5 for the second)
struct s_havok_box_face_candidate
{
	__m128 first_frame_normal;
	__m128 second_frame_normal;
	char unknown20[0x10];
	float side;
	char unknown34[4];
	unsigned short axis;
};

inline __m128 havok_box_face_splat_first(__m128 const single)
{
	return _mm_shuffle_ps(single, single, 0);
}

class c_havok_box_face_support
{
public:
	char unknown0[0x20];
	__m128 second_direction;
	__m128 first_direction;
	char unknown40[0x30];
	s_havok_relative_box_transform transform;
	__m128 first_frame_center_offset;
	__m128 second_frame_center_offset;

	void havok_box_first_face_support(s_havok_box_face_candidate *face, int axis) const;
	void havok_box_second_face_support(s_havok_box_face_candidate *face, int axis) const;
};

// Selects the corner of the second box facing a given face of the first and locates it in both frames.
// @retail 0x306b90
void c_havok_box_face_support::havok_box_first_face_support(s_havok_box_face_candidate *face, int axis) const
{
	face->axis = (unsigned short)axis;
	__m128 &normal = face->second_frame_normal;
	__m128 axis_direction;
	axis_direction.m128_f32[0] = transform.axes[0].m128_f32[axis];
	axis_direction.m128_f32[3] = 0.0f;
	axis_direction.m128_f32[1] = transform.axes[1].m128_f32[axis];
	axis_direction.m128_f32[2] = transform.axes[2].m128_f32[axis];
	if (first_frame_center_offset.m128_f32[axis] < 0.0f)
	{
		face->side = -1.0f;
		normal = first_direction;
	}
	else
	{
		face->side = 1.0f;
		normal = _mm_xor_ps(first_direction, *(__m128 const *)g_havok_vector_sign_mask);
	}
	float const side_value = face->side;
	__m128 const zero = _mm_set_ss(0.0f);
	__m128 const tiny = _mm_set_ss(1e-5f);
	__m128 const positive = _mm_cmpgt_ps(second_frame_center_offset, havok_box_face_splat_first(zero));
	__m128 const negative_tiny = {-1e-5f, -1e-5f, -1e-5f, 0.0f};
	__m128 const nudge = _mm_or_ps(_mm_and_ps(positive, havok_box_face_splat_first(tiny)), _mm_andnot_ps(positive, negative_tiny));
	__m128 signs = _mm_add_ps(axis_direction, _mm_mul_ps(havok_box_face_broadcast_side(side_value), nudge));
	__m128 &kept = signs;
	kept = _mm_and_ps(kept, *(__m128 const *)g_havok_vector_sign_mask);
	normal = _mm_xor_ps(normal, signs);
	face->first_frame_normal = havok_box_face_transform_point(&transform, &face->second_frame_normal);
}

// Selects the corner of the first box facing a given face of the second and locates it in both frames.
// @retail 0x306d00
void c_havok_box_face_support::havok_box_second_face_support(s_havok_box_face_candidate *face, int axis) const
{
	face->axis = (unsigned short)(axis + 3);
	__m128 const axis_direction = transform.axes[axis];
	if (second_frame_center_offset.m128_f32[axis] < 0.0f)
	{
		face->side = -1.0f;
		face->first_frame_normal = _mm_xor_ps(second_direction, *(__m128 const *)g_havok_vector_sign_mask);
	}
	else
	{
		face->side = 1.0f;
		face->first_frame_normal = second_direction;
	}
	__m128 const zero = _mm_set_ss(0.0f);
	__m128 const tiny = _mm_set_ss(-1e-5f);
	__m128 const positive = _mm_cmpgt_ps(first_frame_center_offset, havok_box_face_splat_first(zero));
	__m128 const scale = _mm_set_ss(-face->side);
	__m128 const positive_tiny = {1e-5f, 1e-5f, 1e-5f, 0.0f};
	__m128 const nudge = _mm_or_ps(_mm_and_ps(positive, havok_box_face_splat_first(tiny)), _mm_andnot_ps(positive, positive_tiny));
	__m128 push = _mm_mul_ps(havok_box_face_splat_first(scale), nudge);
	__m128 &push_kept = push;
	__m128 const signs = _mm_and_ps(_mm_add_ps(axis_direction, push_kept), *(__m128 const *)g_havok_vector_sign_mask);
	__m128 const normal = _mm_xor_ps(face->first_frame_normal, signs);
	face->first_frame_normal = normal;
	// the normal's point seen from the second frame
	__m128 const d = _mm_sub_ps(normal, transform.position);
	__m128 const c0 = transform.axes[0];
	__m128 const c1 = transform.axes[1];
	__m128 const c2 = transform.axes[2];
	__m128 const t0 = _mm_shuffle_ps(c0, c1, 0x44);
	__m128 const t2 = _mm_shuffle_ps(c0, c1, 0xee);
	__m128 const t1 = _mm_shuffle_ps(c2, c2, 0x44);
	__m128 const t3 = _mm_shuffle_ps(c2, c2, 0xee);
	__m128 const row_0 = _mm_shuffle_ps(t0, t1, 0x88);
	__m128 const row_1 = _mm_shuffle_ps(t0, t1, 0xdd);
	__m128 const row_2 = _mm_shuffle_ps(t2, t3, 0x88);
	face->second_frame_normal = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row_0, _mm_shuffle_ps(d, d, 0x00)),
		_mm_mul_ps(row_1, _mm_shuffle_ps(d, d, 0x55))),
		_mm_mul_ps(row_2, _mm_shuffle_ps(d, d, 0xaa)));
}
