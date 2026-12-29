// @flags /O2 /GL-
// Changes the velocities of a body whose inertia is stored as three inverse moments, one per body axis.
// Point impulses and angular impulses act immediately. physlib_diagonal_motion_integrate_forces applies
// accumulated force, gravity, torque and damping. physlib_diagonal_motion_write_solver_record does the same
// and also writes the body's record for the constraint solver.
// The body stores angular velocity in world coordinates. Its inverse moments act along the body axes.
// Each inverse moment tells how much a unit angular impulse changes the spin about that axis.
// physlib_diagonal_motion_write_solver_record shows how the solver gets the updated velocities.
#include "physlib_matrix_transpose.h"
#include "physlib_diagonal_motion.h"
#include "physlib_shuffle_orders.h"
#include <xmmintrin.h>

// Copies a scale factor to all four lanes.
inline __m128 physlib_diagonal_motion_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_physlib_splat_x);
}

// One of the body's two velocities, with the steps of a velocity update.
struct s_physlib_body_velocity_vector
{
	__m128 value;

	void add_product(__m128 const &factor, __m128 const &vector)
	{
		value = _mm_add_ps(value, _mm_mul_ps(factor, vector));
	}
	void add(__m128 const &delta)
	{
		value = _mm_add_ps(value, delta);
	}
	void scale(__m128 const &factor)
	{
		value = _mm_mul_ps(factor, value);
	}
};

// This view of s_physlib_motion_output gives the axes a matrix transpose operation.
// A zero in uses_world_angular_axes tells the solver to use these axes to turn the angular terms of each
// constraint into body coordinates.
// The solver receives linear velocity in world coordinates and angular velocity in body coordinates.
struct s_physlib_diagonal_solver_state
{
	char kind;
	char unknown01[0xb];
	char uses_world_angular_axes;
	char padding_before_velocities[3];
	__m128 linear_velocity;
	__m128 angular_velocity;
	__m128 inverse_inertia;
	__m128 centre;
	union
	{
		c_physlib_transposed_matrix axes;
		s_physlib_solver_axes solver_axes;
	};
};
CHECK_SIZE(s_physlib_diagonal_solver_state, sizeof(s_physlib_motion_output));
CHECK_OFFSET(s_physlib_diagonal_solver_state, axes, offsetof(s_physlib_motion_output, axes));

// This view of c_physlib_diagonal_inertia_motion groups the velocity operations used by the methods below.
class c_physlib_diagonal_body_dynamics
{
public:
	char header_through_scalar_inverse_inertia[0x14];
	float linear_damping;
	float angular_damping;
	char padding_and_local_centre_xyz[0x10];
	float inverse_mass;
	char rotation[0x10];
	s_physlib_body_velocity_vector linear_velocity;
	s_physlib_body_velocity_vector angular_velocity;
	char previous_centre_and_sweep[0x10];
	__m128 centre;
	__m128 axes[k_physlib_motion_axis_count];
	char translation_and_saved_velocities[0x30];
	__m128 inverse_inertia;
	__m128 force;
	__m128 torque;

	void physlib_diagonal_motion_apply_point_impulse(__m128 const *impulse, __m128 const *point);
	void physlib_diagonal_motion_apply_angular_impulse(__m128 const *impulse);
	void physlib_diagonal_motion_integrate_forces(s_physlib_motion_step const *step, __m128 const *gravity);
	s_physlib_diagonal_solver_state *physlib_diagonal_motion_write_solver_record(s_physlib_motion_step const *step, __m128 const *gravity, s_physlib_diagonal_solver_state *out);
};

// Apply an impulse at a world point to change both linear and angular velocity.
// The linear change is the impulse times inverse mass. The arm runs from the center of mass
// to the point. The shuffles take the cross product of the arm and the impulse to get the
// angular impulse. Inverse inertia acts in body coordinates. The resulting change in angular
// velocity returns to world coordinates.
// @retail 0x31ae70
void c_physlib_diagonal_body_dynamics::physlib_diagonal_motion_apply_point_impulse(__m128 const *impulse, __m128 const *point)
{
	linear_velocity.add_product(physlib_diagonal_motion_splat(inverse_mass), *impulse);
	__m128 const arm = _mm_sub_ps(*point, centre);
	__m128 const impulse_vector = *impulse;
	__m128 const angular_impulse = _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(arm, arm, k_shuffle_yzx),
			_mm_shuffle_ps(impulse_vector, impulse_vector, k_shuffle_zxy)),
		_mm_mul_ps(_mm_shuffle_ps(arm, arm, k_shuffle_zxy),
			_mm_shuffle_ps(impulse_vector, impulse_vector, k_shuffle_yzx)));
	// Transposing the body axes gives the rows that turn the impulse into body coordinates.
	__m128 row0 = axes[0];
	__m128 row1 = axes[1];
	__m128 row2 = axes[2];
	__m128 row3 = row2;
	_MM_TRANSPOSE4_PS(row0, row1, row2, row3);
	__m128 const local = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row0, _mm_shuffle_ps(angular_impulse, angular_impulse, k_physlib_splat_x)),
		_mm_mul_ps(row1, _mm_shuffle_ps(angular_impulse, angular_impulse, k_physlib_splat_y))),
		_mm_mul_ps(row2, _mm_shuffle_ps(angular_impulse, angular_impulse, k_physlib_splat_z)));
	__m128 const scaled = _mm_mul_ps(inverse_inertia, local);
	__m128 const turn = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(_mm_load_ps(axes[0].m128_f32), _mm_shuffle_ps(scaled, scaled, k_physlib_splat_x)),
		_mm_mul_ps(_mm_load_ps(axes[1].m128_f32), _mm_shuffle_ps(scaled, scaled, k_physlib_splat_y))),
		_mm_mul_ps(_mm_load_ps(axes[2].m128_f32), _mm_shuffle_ps(scaled, scaled, k_physlib_splat_z)));
	angular_velocity.add(turn);
}

// Changes angular velocity by an angular impulse in world coordinates. The transposed axes rotate the impulse
// into body coordinates so each inverse moment acts along its own axis.
// The body axes rotate the resulting change back into world coordinates.
// @retail 0x31af90
void c_physlib_diagonal_body_dynamics::physlib_diagonal_motion_apply_angular_impulse(__m128 const *impulse)
{
	__m128 row0 = axes[0];
	__m128 row1 = axes[1];
	__m128 row2 = axes[2];
	__m128 row3 = row2;
	_MM_TRANSPOSE4_PS(row0, row1, row2, row3);
	__m128 const angular_impulse = *impulse;
	__m128 const local = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row0, _mm_shuffle_ps(angular_impulse, angular_impulse, k_physlib_splat_x)),
		_mm_mul_ps(row1, _mm_shuffle_ps(angular_impulse, angular_impulse, k_physlib_splat_y))),
		_mm_mul_ps(row2, _mm_shuffle_ps(angular_impulse, angular_impulse, k_physlib_splat_z)));
	__m128 const scaled = _mm_mul_ps(inverse_inertia, local);
	__m128 const turn = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(_mm_load_ps(axes[0].m128_f32), _mm_shuffle_ps(scaled, scaled, k_physlib_splat_x)),
		_mm_mul_ps(_mm_load_ps(axes[1].m128_f32), _mm_shuffle_ps(scaled, scaled, k_physlib_splat_y))),
		_mm_mul_ps(_mm_load_ps(axes[2].m128_f32), _mm_shuffle_ps(scaled, scaled, k_physlib_splat_z)));
	angular_velocity.add(turn);
}

// Update linear and angular velocity for one step using force, gravity, torque and damping.
// Clear the force and any torque applied. A nonzero fourth component marks pending torque.
// Both damping factors stop at zero so damping cannot reverse the motion.
// @retail 0x31b1c0
void c_physlib_diagonal_body_dynamics::physlib_diagonal_motion_integrate_forces(s_physlib_motion_step const *step, __m128 const *gravity)
{
	float const delta_time = step->delta_time;
	linear_velocity.add_product(physlib_diagonal_motion_splat(delta_time * inverse_mass), force);
	linear_velocity.add_product(physlib_diagonal_motion_splat(delta_time), *gravity);
	float linear_scale = 1.0f - delta_time * linear_damping;
	if (0.0f > linear_scale)
	{
		linear_scale = 0.0f;
	}
	linear_velocity.scale(physlib_diagonal_motion_splat(linear_scale));
	__m128 const zero = _mm_setzero_ps();
	force = zero;
	if (torque.m128_f32[k_physlib_pending_torque_lane] != 0.0f)
	{
		__m128 const impulse = _mm_mul_ps(physlib_diagonal_motion_splat(step->delta_time), torque);
		physlib_diagonal_motion_apply_angular_impulse(&impulse);
		torque = zero;
	}
	float angular_scale = 1.0f - delta_time * angular_damping;
	if (0.0f > angular_scale)
	{
		angular_scale = 0.0f;
	}
	angular_velocity.scale(physlib_diagonal_motion_splat(angular_scale));
}

// Updates the body's velocities, writes its solver record and returns the next free record.
// It applies the same force, gravity, torque and damping as physlib_diagonal_motion_integrate_forces.
// The record gives linear velocity in world coordinates and angular velocity in body coordinates.
// @retail 0x31b300
s_physlib_diagonal_solver_state *c_physlib_diagonal_body_dynamics::physlib_diagonal_motion_write_solver_record(s_physlib_motion_step const *step, __m128 const *gravity, s_physlib_diagonal_solver_state *out)
{
	float const delta_time = step->delta_time;
	linear_velocity.add_product(physlib_diagonal_motion_splat(delta_time * inverse_mass), force);
	linear_velocity.add_product(physlib_diagonal_motion_splat(delta_time), *gravity);
	float linear_scale = 1.0f - delta_time * linear_damping;
	if (0.0f > linear_scale)
	{
		linear_scale = 0.0f;
	}
	linear_velocity.scale(physlib_diagonal_motion_splat(linear_scale));
	__m128 const zero = _mm_setzero_ps();
	force = zero;
	if (torque.m128_f32[k_physlib_pending_torque_lane] != 0.0f)
	{
		__m128 const impulse = _mm_mul_ps(physlib_diagonal_motion_splat(step->delta_time), torque);
		physlib_diagonal_motion_apply_angular_impulse(&impulse);
		torque = zero;
	}
	float angular_scale = 1.0f - delta_time * angular_damping;
	if (0.0f > angular_scale)
	{
		angular_scale = 0.0f;
	}
	angular_velocity.scale(physlib_diagonal_motion_splat(angular_scale));

	// The solver uses the same body axes as the three stored inverse moments.
	// The transpose takes the three axis vectors as one matrix.
	out->axes.set_transpose(*(c_physlib_transposed_matrix const *)axes);
	out->kind = k_physlib_solver_body_kind;
	out->inverse_inertia = inverse_inertia;
	out->linear_velocity = linear_velocity.value;
	out->centre = centre;
	__m128 const world_angular_velocity = angular_velocity.value;
	// Each solver row holds a column of the world-to-body matrix.
	__m128 const *world_to_body_axes = out->solver_axes.rows;
	out->angular_velocity = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(world_to_body_axes[0], _mm_shuffle_ps(world_angular_velocity, world_angular_velocity, k_physlib_splat_x)),
		_mm_mul_ps(world_to_body_axes[1], _mm_shuffle_ps(world_angular_velocity, world_angular_velocity, k_physlib_splat_y))),
		_mm_mul_ps(world_to_body_axes[2], _mm_shuffle_ps(world_angular_velocity, world_angular_velocity, k_physlib_splat_z)));
	// The angular velocity and the inverse moments are in body coordinates, so the solver has to turn
	// the angular terms of each constraint into body coordinates before it uses them together.
	out->uses_world_angular_axes = 0;
	return out + 1;
}

// Updates the velocities for a step of *step seconds with the accumulated force and torque, gravity and damping.
// The step record consists of that one number, so the pointer serves as its address.
void c_physlib_diagonal_inertia_motion::apply_accumulated(float const *step, __m128 const *gravity)
{
	((c_physlib_diagonal_body_dynamics *)this)->physlib_diagonal_motion_integrate_forces((s_physlib_motion_step const *)step, gravity);
}

// Updates the body's velocities, writes the solver velocities and transposed axes,
// and returns the next free record. The update clears the force and any torque it applies.
void *c_physlib_diagonal_inertia_motion::write_state(s_physlib_motion_step const *step, __m128 const *gravity, s_physlib_motion_output *out)
{
	return ((c_physlib_diagonal_body_dynamics *)this)->physlib_diagonal_motion_write_solver_record(
		step, gravity, (s_physlib_diagonal_solver_state *)out);
}

// Applies the impulse at a world point through the velocity view of this motion.
void c_physlib_diagonal_inertia_motion::apply_impulse_at(__m128 const &impulse, __m128 const &point)
{
	((c_physlib_diagonal_body_dynamics *)this)->physlib_diagonal_motion_apply_point_impulse(&impulse, &point);
}

// Applies an angular impulse without changing linear velocity.
void c_physlib_diagonal_inertia_motion::apply_spin_impulse(__m128 const &impulse)
{
	((c_physlib_diagonal_body_dynamics *)this)->physlib_diagonal_motion_apply_angular_impulse(&impulse);
}
