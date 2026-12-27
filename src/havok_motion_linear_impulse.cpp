// @flags /O2 /GL-
// A linear impulse changes the world linear velocity by the impulse times the inverse mass.

#include "motion_dispatch.h"
#include <xmmintrin.h>

// @retail 0x319910
void c_motion_dispatch::push_linear_change(const __m128 &impulse)
{
	__m128 factor = _mm_set_ss(inverse_mass);
	factor = _mm_shuffle_ps(factor, factor, k_havok_splat_x);
	world_linear_velocity = _mm_add_ps(world_linear_velocity, _mm_mul_ps(factor, impulse));
}
