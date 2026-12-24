// @flags /O2 /GL-
// Sphere motion uses the same inertia about every axis, so only the diagonal entries are nonzero.
// The mass field here shares storage with inverse_inertia. Both queries put the reciprocal
// of that stored value on the diagonal.
#include "sphere_motion.h"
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
