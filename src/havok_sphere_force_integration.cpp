// @flags /O2 /GL-
// How forces change the velocities of a sphere, a body that turns equally easily about any axis.
// It accumulates forces and torques until the next step. The step applies gravity and damping
// and clears both accumulators. apply_accumulated only updates the velocities. An island without
// constraints uses it (havok_island_integrate). write_state makes the same update itself and also
// writes the new velocities into the record for the solver.
#include "havok_shuffle_orders.h"
#include "sphere_motion.h"
#include <xmmintrin.h>

// Copies a value to all four lanes.
inline __m128 havok_sphere_step_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_shuffle_splat_x);
}

// Returns the larger of the two.
inline float havok_sphere_damping_maximum(float a, float b)
{
	return a > b ? a : b;
}

// Returns the cross product of two vectors.
inline __m128 havok_sphere_force_cross(__m128 const &a, __m128 const &b)
{
	return _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(a, a, k_shuffle_yzx), _mm_shuffle_ps(b, b, k_shuffle_zxy)),
		_mm_mul_ps(_mm_shuffle_ps(a, a, k_shuffle_zxy), _mm_shuffle_ps(b, b, k_shuffle_yzx)));
}

// Adds a force that acts at a point of the world. It turns the sphere only if its line of action misses the
// centre of mass.
// @retail 0x319c20
void c_havok_sphere_motion::add_force_at(const __m128 &applied_force, const __m128 &point)
{
	force = _mm_add_ps(force, applied_force);
	__m128 const &centre_of_mass = position;
	add_point_torque(havok_sphere_force_cross(_mm_sub_ps(point, centre_of_mass), applied_force));
}

// Adds to the torque for the next step. It also sets the mark for waiting torque, even when the torque is zero.
// Diagonal motion tests that mark. The sphere's velocity updates apply the torque without a test.
// @retail 0x319ca0
void c_havok_sphere_motion::add_torque(const __m128 &added_torque)
{
	torque = _mm_add_ps(torque, added_torque);
	torque.components[k_havok_pending_torque_lane] = 1.0f;
}

// Changes the linear velocity by the force and gravity and the angular velocity by the torque, damps both and
// clears the force and the torque for the next step.
// Clamping each damping factor at zero prevents damping from reversing the velocity.
// @retail 0x319cd0
void c_havok_sphere_motion::apply_accumulated(float const *step, __m128 const *gravity)
{
	float const delta_time = *step;
	linear_velocity.add_product(havok_sphere_step_splat(delta_time * inverse_mass), force);
	linear_velocity.add_product(havok_sphere_step_splat(delta_time), *gravity);
	linear_velocity.scale(havok_sphere_step_splat(havok_sphere_damping_maximum(0.0f, 1.0f - delta_time * linear_damping)));
	force = _mm_setzero_ps();
	angular_velocity.add_product(havok_sphere_step_splat(delta_time * inverse_inertia), torque);
	torque = _mm_setzero_ps();
	angular_velocity.scale(havok_sphere_step_splat(havok_sphere_damping_maximum(0.0f, 1.0f - delta_time * angular_damping)));
}

// Adds the torque that add_force_at calculates from the force and its point of application.
inline void c_havok_sphere_motion::add_point_torque(__m128 const &added_torque)
{
	c_havok_sphere_motion::add_torque(added_torque);
}

// Adds a force for the next step. Both this method and write_state use the solver's view
// of the same record, where force and torque are plain vectors.
void c_havok_sphere_motion::add_force(__m128 const &vector)
{
	((c_motion_solver_view *)this)->add_force(vector);
}

// Applies the accumulated forces, writes this sphere's solver state and returns the next output slot.
void *c_havok_sphere_motion::write_state(s_havok_motion_step const *step, __m128 const *gravity, s_havok_motion_output *out)
{
	return ((c_motion_solver_view *)this)->write_state(step, gravity, out);
}
