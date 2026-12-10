// @flags /O2 /GL-
#include "sphere_motion.h"
// Havok (third-party physics library): one time step of the velocities of a
// body whose inertia is the same about every axis, then its state written
// out for the solver.
#include <xmmintrin.h>

// a vector of four copies of a float
inline __m128 splat_319df0(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

// @retail 0x319df0
void *c_motion_solver_view::write_state(lane_a_motion_step const *step, __m128 const *gravity, lane_a_motion_output *out)
{
	float const delta_time = step->delta_time;
	linear_velocity.add_product(splat_319df0(delta_time * inverse_mass), force);
	linear_velocity.add_product(splat_319df0(delta_time), *gravity);
	float linear_scale = 1.0f - delta_time * linear_damping;
	if (0.0f > linear_scale)
	{
		linear_scale = 0.0f;
	}
	linear_velocity.scale(splat_319df0(linear_scale));
	__m128 const zero = _mm_setzero_ps();
	force = zero;
	angular_velocity.add_product(splat_319df0(delta_time * inverse_inertia), torque);
	torque = zero;
	float angular_scale = 1.0f - delta_time * angular_damping;
	if (0.0f > angular_scale)
	{
		angular_scale = 0.0f;
	}
	angular_velocity.scale(splat_319df0(angular_scale));
	out->kind = 2;
	out->inverse_inertia = _mm_set1_ps(inverse_inertia);
	out->inverse_inertia.m128_f32[3] = inverse_mass;
	out->centre = centre;
	out->angular_velocity = angular_velocity.value;
	out->linear_velocity = linear_velocity.value;
	out->axes.rows[0] = zero;
	out->axes.rows[1] = zero;
	out->axes.rows[2] = zero;
	out->axes.set_diagonal_one();
	out->flag_c = 1;
	return out + 1;
}
