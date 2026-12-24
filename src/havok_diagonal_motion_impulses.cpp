// @flags /O2 /GL-
#include "havok_diagonal_motion.h"
// Havok (third-party physics library): impulses on a body: one at a point,
// changing both velocities, and a turning one, changing the angular velocity
// through the inverse inertia held in the body's frame.
#include <xmmintrin.h>

// a vector of four copies of a float
inline __m128 havok_diagonal_motion_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

// a vector updated in place
struct s_havok_body_velocity_vector
{
	__m128 value;

	void add_product(__m128 const &a, __m128 const &b) { value = _mm_add_ps(value, _mm_mul_ps(a, b)); }
	void add(__m128 const &a) { value = _mm_add_ps(value, a); }
	void scale(__m128 const &a) { value = _mm_mul_ps(a, value); }
};

// the step's length in time
struct s_havok_velocity_step
{
	float delta_time;
};

// a 3x3 matrix set to the transpose of another (0x2da7a0)
class c_havok_transposed_matrix
{
public:
	float rows[3][4];

	void set_transpose(const c_havok_transposed_matrix &other);
};

// a body's state as the solver takes it: a kind (2), a flag, the linear
// velocity, the angular velocity in the body's frame, the inverse inertia,
// the centre and the transposed axes
struct s_havok_diagonal_solver_state
{
	char kind;
	char unknown1[0xb];
	char axes_already_local;
	char unknownd[3];
	__m128 linear_velocity;
	__m128 local_angular_velocity;
	__m128 inverse_inertia;
	__m128 centre;
	c_havok_transposed_matrix axes_transposed;
};

class c_havok_diagonal_body_dynamics
{
public:
	char unknown0[0x14];
	float linear_damping;
	float angular_damping;
	char unknown1c[0x10];
	float inverse_mass;
	char unknown30[0x10];
	s_havok_body_velocity_vector linear_velocity;
	s_havok_body_velocity_vector angular_velocity;
	char unknown60[0x10];
	__m128 centre;
	__m128 axes[3];
	char unknownb0[0x30];
	__m128 inverse_inertia;
	__m128 force;
	__m128 torque;

	void havok_diagonal_motion_apply_point_impulse(__m128 const *impulse, __m128 const *point);
	void havok_diagonal_motion_apply_angular_impulse(__m128 const *impulse);
	void havok_diagonal_motion_integrate_forces(s_havok_velocity_step const *step, __m128 const *gravity);
	s_havok_diagonal_solver_state *havok_diagonal_motion_write_solver_record(s_havok_velocity_step const *step, __m128 const *gravity, s_havok_diagonal_solver_state *out);
};

// Changes both velocities of a body by an impulse applied at a world point.
// @retail 0x31ae70
void c_havok_diagonal_body_dynamics::havok_diagonal_motion_apply_point_impulse(__m128 const *impulse, __m128 const *point)
{
	linear_velocity.add_product(havok_diagonal_motion_splat(inverse_mass), *impulse);
	__m128 const arm = _mm_sub_ps(*point, centre);
	__m128 const p = *impulse;
	__m128 const torque = _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(arm, arm, 0xc9), _mm_shuffle_ps(p, p, 0xd2)),
		_mm_mul_ps(_mm_shuffle_ps(arm, arm, 0xd2), _mm_shuffle_ps(p, p, 0xc9)));
	__m128 row0 = axes[0];
	__m128 row1 = axes[1];
	__m128 row2 = axes[2];
	__m128 row3 = row2;
	_MM_TRANSPOSE4_PS(row0, row1, row2, row3);
	__m128 const local = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row0, _mm_shuffle_ps(torque, torque, 0x00)),
		_mm_mul_ps(row1, _mm_shuffle_ps(torque, torque, 0x55))),
		_mm_mul_ps(row2, _mm_shuffle_ps(torque, torque, 0xaa)));
	__m128 const scaled = _mm_mul_ps(inverse_inertia, local);
	__m128 const turn = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(_mm_load_ps(axes[0].m128_f32), _mm_shuffle_ps(scaled, scaled, 0x00)),
		_mm_mul_ps(_mm_load_ps(axes[1].m128_f32), _mm_shuffle_ps(scaled, scaled, 0x55))),
		_mm_mul_ps(_mm_load_ps(axes[2].m128_f32), _mm_shuffle_ps(scaled, scaled, 0xaa)));
	angular_velocity.add(turn);
}
// Changes the angular velocity by an angular impulse through the inverse inertia in body axes.
// @retail 0x31af90
void c_havok_diagonal_body_dynamics::havok_diagonal_motion_apply_angular_impulse(__m128 const *impulse)
{
	__m128 row0 = axes[0];
	__m128 row1 = axes[1];
	__m128 row2 = axes[2];
	__m128 row3 = row2;
	_MM_TRANSPOSE4_PS(row0, row1, row2, row3);
	__m128 const torque = *impulse;
	__m128 const local = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row0, _mm_shuffle_ps(torque, torque, 0x00)),
		_mm_mul_ps(row1, _mm_shuffle_ps(torque, torque, 0x55))),
		_mm_mul_ps(row2, _mm_shuffle_ps(torque, torque, 0xaa)));
	__m128 const scaled = _mm_mul_ps(inverse_inertia, local);
	__m128 const turn = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(_mm_load_ps(axes[0].m128_f32), _mm_shuffle_ps(scaled, scaled, 0x00)),
		_mm_mul_ps(_mm_load_ps(axes[1].m128_f32), _mm_shuffle_ps(scaled, scaled, 0x55))),
		_mm_mul_ps(_mm_load_ps(axes[2].m128_f32), _mm_shuffle_ps(scaled, scaled, 0xaa)));
	angular_velocity.add(turn);
}

// one time step of the velocities: the gathered force and gravity added to
// the linear velocity, the gathered torque applied as a turning impulse, and
// both velocities damped (never below zero)
// @retail 0x31b1c0
void c_havok_diagonal_body_dynamics::havok_diagonal_motion_integrate_forces(s_havok_velocity_step const *step, __m128 const *gravity)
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
// the same time step, then the body's state written out for the solver;
// gives back the space after it
// @retail 0x31b300
s_havok_diagonal_solver_state *c_havok_diagonal_body_dynamics::havok_diagonal_motion_write_solver_record(s_havok_velocity_step const *step, __m128 const *gravity, s_havok_diagonal_solver_state *out)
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
	out->axes_transposed.set_transpose(*(c_havok_transposed_matrix const *)axes);
	out->kind = 2;
	out->inverse_inertia = inverse_inertia;
	out->linear_velocity = linear_velocity.value;
	out->centre = centre;
	__m128 const w = angular_velocity.value;
	__m128 const *rows = (__m128 const *)out->axes_transposed.rows;
	out->local_angular_velocity = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(rows[0], _mm_shuffle_ps(w, w, 0x00)),
		_mm_mul_ps(rows[1], _mm_shuffle_ps(w, w, 0x55))),
		_mm_mul_ps(rows[2], _mm_shuffle_ps(w, w, 0xaa)));
	out->axes_already_local = 0;
	return out + 1;
}

void c_havok_diagonal_inertia_motion::apply_accumulated(float const *step, __m128 const *gravity)
{
	((c_havok_diagonal_body_dynamics *)this)->havok_diagonal_motion_integrate_forces((s_havok_velocity_step const *)step, gravity);
}

void *c_havok_diagonal_inertia_motion::write_state(s_havok_motion_step const *step, __m128 const *gravity, s_havok_motion_output *out)
{
	return ((c_havok_diagonal_body_dynamics *)this)->havok_diagonal_motion_write_solver_record((s_havok_velocity_step const *)step, gravity, (s_havok_diagonal_solver_state *)out);
}

void c_havok_diagonal_inertia_motion::apply_impulse_at(__m128 const &value, __m128 const &point)
{
	((c_havok_diagonal_body_dynamics *)this)->havok_diagonal_motion_apply_point_impulse(&value, &point);
}

void c_havok_diagonal_inertia_motion::push_angular_change(__m128 const &value)
{
	((c_havok_diagonal_body_dynamics *)this)->havok_diagonal_motion_apply_angular_impulse(&value);
}
