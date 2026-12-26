// @flags /O2 /GL-
// Point impulses and angular impulses change a body's velocity immediately. The other two operations
// apply accumulated force, gravity, torque and damping, either alone or while writing a solver record.
// The body stores angular velocity in world coordinates. Its inverse moments act along the body axes.
#include "havok_matrix_transpose.h"
#include "havok_diagonal_motion.h"
#include <xmmintrin.h>

inline __m128 havok_diagonal_motion_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_havok_splat_x);
}

struct s_havok_body_velocity_vector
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

// This view of s_havok_motion_output gives the axes a matrix transpose operation.
// The solver receives linear velocity in world coordinates and angular velocity in body coordinates.
struct s_havok_diagonal_solver_state
{
	char kind;
	char metadata[0xb];
	char axes_already_local;
	char unknownd[3];
	__m128 linear_velocity;
	__m128 angular_velocity;
	__m128 inverse_inertia;
	__m128 centre;
	c_havok_transposed_matrix axes;
};
CHECK_SIZE(s_havok_diagonal_solver_state, sizeof(s_havok_motion_output));
CHECK_OFFSET(s_havok_diagonal_solver_state, axes, offsetof(s_havok_motion_output, axes));

// This view of c_havok_diagonal_inertia_motion groups the velocity operations used by the methods below.
class c_havok_diagonal_body_dynamics
{
public:
	char unknown0[0x14];
	float linear_damping;
	float angular_damping;
	char unknown1c[0x10];
	float inverse_mass;
	char rotation[0x10];
	s_havok_body_velocity_vector linear_velocity;
	s_havok_body_velocity_vector angular_velocity;
	char previous_centre_and_sweep[0x10];
	__m128 centre;
	__m128 axes[3];
	char translation_and_saved_velocities[0x30];
	__m128 inverse_inertia;
	__m128 force;
	__m128 torque;

	void havok_diagonal_motion_apply_point_impulse(__m128 const *impulse, __m128 const *point);
	void havok_diagonal_motion_apply_angular_impulse(__m128 const *impulse);
	void havok_diagonal_motion_integrate_forces(s_havok_motion_step const *step, __m128 const *gravity);
	s_havok_diagonal_solver_state *havok_diagonal_motion_write_solver_record(s_havok_motion_step const *step, __m128 const *gravity, s_havok_diagonal_solver_state *out);
};

// Apply an impulse at a world point to change both linear and angular velocity.
// The linear change is the impulse times inverse mass. The arm runs from the center of mass
// to the point. The shuffles take the cross product of the arm and the impulse to get the
// angular impulse. Inverse inertia acts in body coordinates. The resulting change in angular
// velocity returns to world coordinates.
// @retail 0x31ae70
void c_havok_diagonal_body_dynamics::havok_diagonal_motion_apply_point_impulse(__m128 const *impulse, __m128 const *point)
{
	linear_velocity.add_product(havok_diagonal_motion_splat(inverse_mass), *impulse);
	__m128 const arm = _mm_sub_ps(*point, centre);
	__m128 const impulse_vector = *impulse;
	__m128 const angular_impulse = _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(arm, arm, _MM_SHUFFLE(3, 0, 2, 1)),
			_mm_shuffle_ps(impulse_vector, impulse_vector, _MM_SHUFFLE(3, 1, 0, 2))),
		_mm_mul_ps(_mm_shuffle_ps(arm, arm, _MM_SHUFFLE(3, 1, 0, 2)),
			_mm_shuffle_ps(impulse_vector, impulse_vector, _MM_SHUFFLE(3, 0, 2, 1))));
	__m128 row0 = axes[0];
	__m128 row1 = axes[1];
	__m128 row2 = axes[2];
	__m128 row3 = row2;
	_MM_TRANSPOSE4_PS(row0, row1, row2, row3);
	__m128 const local = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row0, _mm_shuffle_ps(angular_impulse, angular_impulse, k_havok_splat_x)),
		_mm_mul_ps(row1, _mm_shuffle_ps(angular_impulse, angular_impulse, k_havok_splat_y))),
		_mm_mul_ps(row2, _mm_shuffle_ps(angular_impulse, angular_impulse, k_havok_splat_z)));
	__m128 const scaled = _mm_mul_ps(inverse_inertia, local);
	__m128 const turn = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(_mm_load_ps(axes[0].m128_f32), _mm_shuffle_ps(scaled, scaled, k_havok_splat_x)),
		_mm_mul_ps(_mm_load_ps(axes[1].m128_f32), _mm_shuffle_ps(scaled, scaled, k_havok_splat_y))),
		_mm_mul_ps(_mm_load_ps(axes[2].m128_f32), _mm_shuffle_ps(scaled, scaled, k_havok_splat_z)));
	angular_velocity.add(turn);
}

// Changes angular velocity in response to a world-space impulse. The transposed axes rotate the impulse
// into body coordinates so each inverse moment acts along its own axis.
// The body axes rotate the resulting change back into world coordinates.
// @retail 0x31af90
void c_havok_diagonal_body_dynamics::havok_diagonal_motion_apply_angular_impulse(__m128 const *impulse)
{
	__m128 row0 = axes[0];
	__m128 row1 = axes[1];
	__m128 row2 = axes[2];
	__m128 row3 = row2;
	_MM_TRANSPOSE4_PS(row0, row1, row2, row3);
	__m128 const angular_impulse = *impulse;
	__m128 const local = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row0, _mm_shuffle_ps(angular_impulse, angular_impulse, k_havok_splat_x)),
		_mm_mul_ps(row1, _mm_shuffle_ps(angular_impulse, angular_impulse, k_havok_splat_y))),
		_mm_mul_ps(row2, _mm_shuffle_ps(angular_impulse, angular_impulse, k_havok_splat_z)));
	__m128 const scaled = _mm_mul_ps(inverse_inertia, local);
	__m128 const turn = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(_mm_load_ps(axes[0].m128_f32), _mm_shuffle_ps(scaled, scaled, k_havok_splat_x)),
		_mm_mul_ps(_mm_load_ps(axes[1].m128_f32), _mm_shuffle_ps(scaled, scaled, k_havok_splat_y))),
		_mm_mul_ps(_mm_load_ps(axes[2].m128_f32), _mm_shuffle_ps(scaled, scaled, k_havok_splat_z)));
	angular_velocity.add(turn);
}

// Update linear and angular velocity for one step using force, gravity, torque and damping.
// Clear the force and any torque applied. A nonzero fourth component marks pending torque.
// Both damping factors stop at zero so damping cannot reverse the motion.
// @retail 0x31b1c0
void c_havok_diagonal_body_dynamics::havok_diagonal_motion_integrate_forces(s_havok_motion_step const *step, __m128 const *gravity)
{
	float const delta_time = step->delta_time;
	linear_velocity.add_product(havok_diagonal_motion_splat(delta_time * inverse_mass), force);
	linear_velocity.add_product(havok_diagonal_motion_splat(delta_time), *gravity);
	float linear_scale = 1.0f - delta_time * linear_damping;
	if (0.0f > linear_scale)
	{
		linear_scale = 0.0f;
	}
	linear_velocity.scale(havok_diagonal_motion_splat(linear_scale));
	__m128 const zero = _mm_setzero_ps();
	force = zero;
	if (torque.m128_f32[3] != 0.0f)
	{
		__m128 const impulse = _mm_mul_ps(havok_diagonal_motion_splat(step->delta_time), torque);
		havok_diagonal_motion_apply_angular_impulse(&impulse);
		torque = zero;
	}
	float angular_scale = 1.0f - delta_time * angular_damping;
	if (0.0f > angular_scale)
	{
		angular_scale = 0.0f;
	}
	angular_velocity.scale(havok_diagonal_motion_splat(angular_scale));
}

// This path applies the same force and damping step before writing the solver state.
// It returns the first free record after the body.
// @retail 0x31b300
s_havok_diagonal_solver_state *c_havok_diagonal_body_dynamics::havok_diagonal_motion_write_solver_record(s_havok_motion_step const *step, __m128 const *gravity, s_havok_diagonal_solver_state *out)
{
	float const delta_time = step->delta_time;
	linear_velocity.add_product(havok_diagonal_motion_splat(delta_time * inverse_mass), force);
	linear_velocity.add_product(havok_diagonal_motion_splat(delta_time), *gravity);
	float linear_scale = 1.0f - delta_time * linear_damping;
	if (0.0f > linear_scale)
	{
		linear_scale = 0.0f;
	}
	linear_velocity.scale(havok_diagonal_motion_splat(linear_scale));
	__m128 const zero = _mm_setzero_ps();
	force = zero;
	if (torque.m128_f32[3] != 0.0f)
	{
		__m128 const impulse = _mm_mul_ps(havok_diagonal_motion_splat(step->delta_time), torque);
		havok_diagonal_motion_apply_angular_impulse(&impulse);
		torque = zero;
	}
	float angular_scale = 1.0f - delta_time * angular_damping;
	if (0.0f > angular_scale)
	{
		angular_scale = 0.0f;
	}
	angular_velocity.scale(havok_diagonal_motion_splat(angular_scale));

	// The solver uses the same body axes as the three stored inverse moments.
	out->axes.set_transpose(*(c_havok_transposed_matrix const *)axes);
	out->kind = k_havok_solver_body_kind;
	out->inverse_inertia = inverse_inertia;
	out->linear_velocity = linear_velocity.value;
	out->centre = centre;
	__m128 const world_angular_velocity = angular_velocity.value;
	__m128 const *columns = (__m128 const *)out->axes.columns;
	out->angular_velocity = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(columns[0], _mm_shuffle_ps(world_angular_velocity, world_angular_velocity, k_havok_splat_x)),
		_mm_mul_ps(columns[1], _mm_shuffle_ps(world_angular_velocity, world_angular_velocity, k_havok_splat_y))),
		_mm_mul_ps(columns[2], _mm_shuffle_ps(world_angular_velocity, world_angular_velocity, k_havok_splat_z)));
	out->axes_already_local = 0;
	return out + 1;
}

void c_havok_diagonal_inertia_motion::apply_accumulated(float const *step, __m128 const *gravity)
{
	((c_havok_diagonal_body_dynamics *)this)->havok_diagonal_motion_integrate_forces((s_havok_motion_step const *)step, gravity);
}

void *c_havok_diagonal_inertia_motion::write_state(s_havok_motion_step const *step, __m128 const *gravity, s_havok_motion_output *out)
{
	return ((c_havok_diagonal_body_dynamics *)this)->havok_diagonal_motion_write_solver_record(
		step, gravity, (s_havok_diagonal_solver_state *)out);
}

void c_havok_diagonal_inertia_motion::apply_impulse_at(__m128 const &impulse, __m128 const &point)
{
	((c_havok_diagonal_body_dynamics *)this)->havok_diagonal_motion_apply_point_impulse(&impulse, &point);
}

void c_havok_diagonal_inertia_motion::push_angular_change(__m128 const &impulse)
{
	((c_havok_diagonal_body_dynamics *)this)->havok_diagonal_motion_apply_angular_impulse(&impulse);
}
