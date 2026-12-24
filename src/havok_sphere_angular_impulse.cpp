// @flags /O2 /GL-
// A sphere scales angular impulses by its inverse inertia and accumulates forces for the next step.
#include "sphere_motion.h"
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
