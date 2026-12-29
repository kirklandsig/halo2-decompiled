// @flags /O2 /GL-
// Two ways to push a body that turns equally easily about any axis. An angular impulse, scaled by the inverse
// inertia, changes its spin at once. A force is added up for the next step.
// c_motion_solver_view is a view of c_physlib_sphere_motion with the force as a plain vector. The add_force of
// c_physlib_sphere_motion calls the one here.
#include "physlib_matrix_compare.h"
#include "sphere_motion.h"
#include <xmmintrin.h>

// Changes the angular velocity immediately. A sphere has the same inverse inertia about every axis.
// @retail 0x319bb0
void c_physlib_sphere_motion::apply_spin_impulse(const __m128 &angular_impulse)
{
	__m128 factor = _mm_set_ss(inverse_inertia);
	factor = _mm_shuffle_ps(factor, factor, k_physlib_splat_x);
	world_angular_velocity = _mm_add_ps(world_angular_velocity, _mm_mul_ps(factor, angular_impulse));
}

// Adds to the force that the next velocity update will apply.
// @retail 0x319bf0
void c_motion_solver_view::add_force(const __m128 &applied_force)
{
	force = _mm_add_ps(force, applied_force);
}
