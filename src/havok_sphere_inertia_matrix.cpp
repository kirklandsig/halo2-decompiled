// @flags /O2 /GL-
#include "sphere_motion.h"
// Havok (third-party physics library): a diagonal 3x3 matrix holding the
// reciprocal of the value at +0x10.
#include <xmmintrin.h>

// @retail 0x319a20
void c_havok_sphere_motion::inertia(__m128 *rows) const
{
	float inverse = 1.0f / mass;
	rows[0] = _mm_setzero_ps();
	rows[1] = _mm_setzero_ps();
	rows[2] = _mm_setzero_ps();
	rows[0].m128_f32[0] = inverse;
	rows[1].m128_f32[1] = inverse;
	rows[2].m128_f32[2] = inverse;
}

void c_havok_sphere_motion::get_inverse_inertia(__m128 *out) const
{
	c_havok_sphere_motion::inertia(out);
}
