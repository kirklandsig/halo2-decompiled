// @flags /O2 /GL-
// Sphere motion applies forces, gravity, torque and damping before the solver runs.
// The same inverse inertia applies on every axis, so the solver can use the identity frame.
#include "sphere_motion.h"
#include <xmmintrin.h>

inline __m128 physlib_sphere_solver_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_physlib_splat_x);
}

// Updates the sphere's velocities, writes its solver state and returns the next output slot.
// The step consumes the accumulated force and torque. Damping can stop motion but cannot reverse it.
// The fourth component of the inverse inertia vector holds inverse mass.
// @retail 0x319df0
void *c_motion_solver_view::write_state(s_physlib_motion_step const *step, __m128 const *gravity, s_physlib_motion_output *out)
{
	float const delta_time = step->delta_time;
	linear_velocity.add_product(physlib_sphere_solver_splat(delta_time * inverse_mass), force);
	linear_velocity.add_product(physlib_sphere_solver_splat(delta_time), *gravity);
	float linear_scale = 1.0f - delta_time * linear_damping;
	if (0.0f > linear_scale)
	{
		linear_scale = 0.0f;
	}
	linear_velocity.scale(physlib_sphere_solver_splat(linear_scale));
	__m128 const zero = _mm_setzero_ps();
	force = zero;
	angular_velocity.add_product(physlib_sphere_solver_splat(delta_time * inverse_inertia), torque);
	torque = zero;
	float angular_scale = 1.0f - delta_time * angular_damping;
	if (0.0f > angular_scale)
	{
		angular_scale = 0.0f;
	}
	angular_velocity.scale(physlib_sphere_solver_splat(angular_scale));

	// The solver uses the sphere's world velocities directly because its inertia is the same on every axis.
	out->kind = k_physlib_solver_body_kind;
	out->inverse_inertia = _mm_set1_ps(inverse_inertia);
	out->inverse_inertia.m128_f32[3] = inverse_mass;
	out->centre = centre;
	out->angular_velocity = angular_velocity.value;
	out->linear_velocity = linear_velocity.value;
	out->axes.rows[0] = zero;
	out->axes.rows[1] = zero;
	out->axes.rows[2] = zero;
	out->axes.set_diagonal_one();
	out->uses_world_angular_axes = 1;
	return out + 1;
}
