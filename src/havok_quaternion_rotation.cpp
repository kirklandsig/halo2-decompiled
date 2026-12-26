// @flags /O2 /GL-
// Havok uses quaternions to find the rotation between two orientations, extract its axis
// and rotate vectors.

#include <xmmintrin.h>

extern __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4];
#define havok_quaternion_sign_mask g_havok_vector_sign_mask

inline __m128 havok_vector_from_one_number(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

struct s_havok_quaternion
{
	__m128 v;

	void havok_quaternion_get_difference(s_havok_quaternion const &a, s_havok_quaternion const &b);
	void havok_quaternion_get_axis(s_havok_quaternion &out) const;
};

struct s_havok_quaternion_rotated_vector
{
	__m128 v;

	void havok_quaternion_rotate_vector(s_havok_quaternion const &rotation, s_havok_quaternion_rotated_vector const &vector);
};

// For unit quaternions, a times the conjugate of b rotates from b to a.
// Its scalar part is the four-component dot product of a and b.
// The destination must be separate from both inputs.
// @retail 0x2db630
void s_havok_quaternion::havok_quaternion_get_difference(s_havok_quaternion const &a, s_havok_quaternion const &b)
{
	v = _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(b.v, b.v, 0xc9), _mm_shuffle_ps(a.v, a.v, 0xd2)),
		_mm_mul_ps(_mm_shuffle_ps(b.v, b.v, 0xd2), _mm_shuffle_ps(a.v, a.v, 0xc9)));
	v = _mm_add_ps(v, _mm_mul_ps(havok_vector_from_one_number(-a.v.m128_f32[3]), b.v));
	v = _mm_add_ps(v, _mm_mul_ps(havok_vector_from_one_number(b.v.m128_f32[3]), a.v));
	__m128 const product = _mm_mul_ps(a.v, b.v);
	__m128 sum = _mm_add_ps(_mm_shuffle_ps(product, product, 0x4e), product);
	sum = _mm_add_ps(sum, _mm_shuffle_ps(sum, sum, 0xb1));
	float scalar;
	_mm_store_ss(&scalar, sum);
	v.m128_f32[3] = scalar;
}

// The vector part must have nonzero length. The body drive skips this call for a negligible turn.
// Scale all four components by the inverse length of the vector part alone.
// A negative scalar reverses the sign of all four so the axis follows the shorter rotation.
// @retail 0x2db6f0
void s_havok_quaternion::havok_quaternion_get_axis(s_havok_quaternion &out) const
{
	out.v = v;
	__m128 const value = out.v;
	__m128 const squares = _mm_mul_ps(value, value);
	__m128 const sum = _mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares));
	__m128 const inverse = _mm_rsqrt_ss(sum);
	__m128 const correction = _mm_sub_ss(_mm_set_ss(3.0f), _mm_mul_ss(_mm_mul_ss(sum, inverse), inverse));
	__m128 const scale = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), inverse), correction);
	out.v = _mm_mul_ps(_mm_shuffle_ps(scale, scale, 0), out.v);
	if (v.m128_f32[3] < 0.0f)
	{
		out.v = _mm_xor_ps(out.v, *(__m128 const *)havok_quaternion_sign_mask);
	}
}

// For vector part q and scalar part w, the rotated vector is
// (2w^2 - 1) v + 2 (q . v) q + 2 w (q x v).
// @retail 0x2db7a0
void s_havok_quaternion_rotated_vector::havok_quaternion_rotate_vector(s_havok_quaternion const &rotation, s_havok_quaternion_rotated_vector const &vector)
{
	__m128 const b = vector.v;
	float const w = rotation.v.m128_f32[3];
#if GAME_BUILD
	/* The PC version evaluates the factor in double precision to match the original rounding
	   to float only after the subtraction. */
	v = _mm_mul_ps(havok_vector_from_one_number((float)((double)w * w * 2.0 - 1.0)), b);
#else
	v = _mm_mul_ps(havok_vector_from_one_number(w * w * 2.0f - 1.0f), b);
#endif
	__m128 axis = rotation.v;
	axis.m128_f32[3] = 0.0f;
	__m128 const product = _mm_mul_ps(axis, b);
	float dot;
	_mm_store_ss(&dot, _mm_add_ss(_mm_shuffle_ps(product, product, 0xaa),
		_mm_add_ss(_mm_shuffle_ps(product, product, 0x55), product)));
	__m128 const cross = _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(axis, axis, 0xc9), _mm_shuffle_ps(b, b, 0xd2)),
		_mm_mul_ps(_mm_shuffle_ps(axis, axis, 0xd2), _mm_shuffle_ps(b, b, 0xc9)));
	v = _mm_add_ps(v, _mm_mul_ps(havok_vector_from_one_number(dot * 2.0f), axis));
	v = _mm_add_ps(v, _mm_mul_ps(havok_vector_from_one_number(w * 2.0f), cross));
}
