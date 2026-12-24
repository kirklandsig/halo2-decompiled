// Both motion types store diagonal inertia in body coordinates and save velocities for sweep interpolation.
// They differ in which velocities they keep after the solver step.
#ifndef HAVOK_DIAGONAL_MOTION_H
#define HAVOK_DIAGONAL_MOTION_H
#include "havok_motion_integration.h"
#include "motion_dispatch.h"
#include <stddef.h>

// The first three entries hold inverse moments about the body axes. The fourth holds inverse mass.
struct s_havok_inverse_mass_properties
{
	float values[4];
	float &operator[](int index) { return values[index]; }
	float const &operator[](int index) const { return values[index]; }

	s_havok_inverse_mass_properties()
	{
		values[0] = 1.0f;
		values[1] = 1.0f;
		values[2] = 1.0f;
		values[3] = 1.0f;
	}
};

// The mean velocities drive the sweep. The next velocities describe the end of the step.
struct s_havok_solver_motion_result
{
	char unknown00[0x10];
	__m128 next_linear;
	__m128 next_angular;
	char unknown30[0x10];
	union { __m128 linear_velocity; __m128 linear; };
	union { __m128 angular_velocity; __m128 angular; };
	char unknown60[0x20];
};

typedef char assert_diagonal_solver_stride[(sizeof(s_havok_solver_motion_result) == 0x80) ? 1 : -1];

class c_havok_diagonal_inertia_motion : public c_havok_motion_dispatch_base
{
public:
	c_havok_diagonal_inertia_motion(void const *position, void const *orientation);
	OBJECT_NEW_3114B0
	union { __m128 saved_linear; __m128 saved_40; };
	union { __m128 saved_angular; __m128 saved_50; };
	s_havok_inverse_mass_properties diagonal;
	union { __m128 accumulated_force; __m128 force; };
	union { __m128 accumulated_torque; __m128 torque; };

	virtual void integrate(s_havok_motion_step const *step);
	virtual void apply_accumulated(float const *step, __m128 const *gravity);
	virtual void *write_state(s_havok_motion_step const *step, __m128 const *gravity, s_havok_motion_output *out);
	virtual void const *read_state(s_havok_motion_step const *step, float scale, s_havok_sphere_solver_result const *result);
	virtual long output_size() { return c_motion_dispatch::output_size(); }
	virtual long kind() { return 4; }
	virtual void set_mass(float value);
	virtual void havok_motion_set_inverse_mass(float value);
	virtual void inertia(__m128 *out) const;
	virtual void get_inverse_inertia(__m128 *out) const;
	virtual void set_inertia(float const *rows);
	virtual void set_inverse_inertia(s_havok_inverse_inertia_diagonal const *info);
	virtual void inertia_world(__m128 *out) const;
	virtual void inverse_inertia_world(__m128 *out) const;
	virtual void apply_impulse_at(__m128 const &value, __m128 const &point);
	virtual void push_angular_change(__m128 const &value);
	virtual void push_at(__m128 const &value, __m128 const &point);
	virtual void add_force(__m128 const &value);
	virtual void add_torque(__m128 const &value);
	virtual void interpolate(float fraction, float step_length);

	s_havok_solver_motion_result const *havok_diagonal_motion_apply_solution(float const *step, float scale, s_havok_solver_motion_result const *result);
	void set_inertia_diagonal(hkRotation const &value);
	void set_inverse_diagonal(hkRotation const &value);
	void set_inverse(float value) { havok_motion_set_inverse_mass(value); }

protected:
	MOTION_STEP_319F70
};

// This motion converts the mean angular velocity from body to world coordinates and keeps the mean
// velocities after the step.
class c_havok_mean_velocity_motion : public c_havok_diagonal_inertia_motion
{
public:
	c_havok_mean_velocity_motion(void const *position, void const *orientation);
	using c_motion_dispatch::operator delete;

	virtual void const *read_state(s_havok_motion_step const *step, float scale, s_havok_sphere_solver_result const *result);
	s_havok_solver_motion_result const *havok_mean_velocity_motion_advance(float const *step, float scale, s_havok_solver_motion_result const *result);
	virtual long kind();
};

typedef char assert_motion_31ad80_size[(sizeof(c_havok_diagonal_inertia_motion) == 0x110) ? 1 : -1];
typedef char assert_motion_31ad80_saved[(offsetof(c_havok_diagonal_inertia_motion,saved_linear) == 0xc0) ? 1 : -1];
typedef char assert_motion_31ad80_factors[(offsetof(c_havok_diagonal_inertia_motion,diagonal) == 0xe0) ? 1 : -1];
typedef char assert_motion_31a870_size[(sizeof(c_havok_mean_velocity_motion) == 0x110) ? 1 : -1];
#endif
