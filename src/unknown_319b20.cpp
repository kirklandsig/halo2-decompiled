// @flags /O2 /GL-
#include "sphere_motion.h"
// Havok (third-party physics library): an impulse applied to a body at a
// point: its velocity changed by the impulse over its mass, and its turning
// velocity by the turn the impulse gives about its position.
#include <xmmintrin.h>

// a vector of four copies of a float
inline __m128 splat_319b20(float value)
{
	__m128 single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

// the cross product of two vectors
inline __m128 cross_319b20(__m128 const &a, __m128 const &b)
{
	return _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(a, a, 0xc9), _mm_shuffle_ps(b, b, 0xd2)),
		_mm_mul_ps(_mm_shuffle_ps(a, a, 0xd2), _mm_shuffle_ps(b, b, 0xc9)));
}

// @retail 0x319b20
void class_311890::apply_impulse_at(const __m128 &impulse, const __m128 &point)
{
	velocity.add_product(splat_319b20(inverse_mass), impulse);
	__m128 const arm = _mm_sub_ps(point, position);
	turning_velocity.add_product(splat_319b20(inverse_inertia), cross_319b20(arm, impulse));
}
