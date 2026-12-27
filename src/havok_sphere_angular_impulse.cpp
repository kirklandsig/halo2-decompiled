// @flags /O2 /GL-
// A sphere scales angular impulses by its inverse inertia. The motion solver accumulates forces for the next step.
#include "havok_matrix_compare.h"
#include "sphere_motion.h"
#include <xmmintrin.h>

// Changes the angular velocity immediately. A sphere has the same inverse inertia about every axis.
// @retail 0x319bb0
void c_havok_sphere_motion::push_angular_change(const __m128 &angular_impulse)
{
	__m128 factor = _mm_set_ss(inverse_inertia);
	factor = _mm_shuffle_ps(factor, factor, k_havok_splat_x);
	world_angular_velocity = _mm_add_ps(world_angular_velocity, _mm_mul_ps(factor, angular_impulse));
}

// Adds to the force that the next velocity update will apply.
// @retail 0x319bf0
void c_motion_solver_view::add_force(const __m128 &applied_force)
{
	force = _mm_add_ps(force, applied_force);
}
