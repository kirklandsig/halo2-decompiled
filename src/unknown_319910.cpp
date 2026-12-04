// @flags /O2 /GL-
#include "motion_dispatch.h"
// Havok (third-party physics library): adding a vector scaled by the value
// at +0x2c.
#include <xmmintrin.h>

// @retail 0x319910
void c_motion_dispatch::push_linear_change(const __m128 &vector)
{
	__m128 factor = _mm_set_ss(scale);
	factor = _mm_shuffle_ps(factor, factor, 0);
	sum = _mm_add_ps(sum, _mm_mul_ps(factor, vector));
}
