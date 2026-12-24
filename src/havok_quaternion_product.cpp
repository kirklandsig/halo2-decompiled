// @flags /O2 /GL-
// Havok (third-party physics library): the product of two rotations held as
// quaternions.
#include <xmmintrin.h>

// the cross product of two vectors' first three terms
inline __m128 havok_quaternion_vector_cross(__m128 const &a, __m128 const &b)
{
	__m128 b_yzx = _mm_shuffle_ps(b, b, 0xc9);
	__m128 b_zxy = _mm_shuffle_ps(b, b, 0xd2);
	__m128 a_zxy = _mm_shuffle_ps(a, a, 0xd2);
	__m128 a_yzx = _mm_shuffle_ps(a, a, 0xc9);
	__m128 second = _mm_mul_ps(a_zxy, b_yzx);
	return _mm_sub_ps(_mm_mul_ps(a_yzx, b_zxy), second);
}

// all four terms set to one value
inline __m128 havok_quaternion_broadcast_scalar(float value)
{
	__m128 single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

class c_havok_rotation_quaternion
{
public:
	__m128 vector;

	// this = a * b
	void havok_quaternion_multiply(c_havok_rotation_quaternion const &a, c_havok_rotation_quaternion const &b);
};

// Sets this quaternion to the product of two others.
// @retail 0x319300
void c_havok_rotation_quaternion::havok_quaternion_multiply(c_havok_rotation_quaternion const &a, c_havok_rotation_quaternion const &b)
{
	vector = havok_quaternion_vector_cross(a.vector, b.vector);
	vector = _mm_add_ps(vector, _mm_mul_ps(havok_quaternion_broadcast_scalar(a.vector.m128_f32[3]), b.vector));
	vector = _mm_add_ps(vector, _mm_mul_ps(havok_quaternion_broadcast_scalar(b.vector.m128_f32[3]), a.vector));
	__m128 products = _mm_mul_ps(a.vector, b.vector);
	float dot;
	_mm_store_ss(&dot, _mm_add_ss(_mm_shuffle_ps(products, products, 0xaa),
		_mm_add_ss(_mm_shuffle_ps(products, products, 0x55), products)));
#if GAME_BUILD
	/* retail multiplies the two scalar parts on its float unit and takes the dot product from the unrounded product:
	   one rounding, at the store (port/README.md, "Host differences") */
	vector.m128_f32[3] = (float)((double)a.vector.m128_f32[3] * b.vector.m128_f32[3] - dot);
#else
	vector.m128_f32[3] = a.vector.m128_f32[3] * b.vector.m128_f32[3] - dot;
#endif
}
