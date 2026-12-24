// @flags /O2 /GL-
#include "sphere_motion.h"
// Havok (third-party physics library): accumulating vectors into a body's
// sums.
#include <xmmintrin.h>

// @retail 0x319bb0
void c_havok_sphere_motion::push_angular_change(const __m128 &vector)
{
	__m128 factor = _mm_set_ss(scale);
	factor = _mm_shuffle_ps(factor, factor, 0);
	scaled_sum = _mm_add_ps(scaled_sum, _mm_mul_ps(factor, vector));
}

// @retail 0x319bf0
void c_motion_solver_view::add(const __m128 &vector)
{
	sum = _mm_add_ps(sum, vector);
}
