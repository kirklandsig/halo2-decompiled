// @flags /O2 /GL-
// A sphere scales angular impulses by its inverse inertia and accumulates forces for the next step.
#include "sphere_motion.h"
#include <xmmintrin.h>

// @retail 0x319bb0
void c_havok_sphere_motion::push_angular_change(const __m128 &angular_impulse)
{
	__m128 factor = _mm_set_ss(inverse_inertia);
	factor = _mm_shuffle_ps(factor, factor, 0);
	world_angular_velocity = _mm_add_ps(world_angular_velocity, _mm_mul_ps(factor, angular_impulse));
}

// @retail 0x319bf0
void c_motion_solver_view::add_force(const __m128 &applied_force)
{
	force = _mm_add_ps(force, applied_force);
}
