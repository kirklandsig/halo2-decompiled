/* Both motion types store diagonal inertia in body coordinates and save velocities for sweep interpolation.
   They differ in which velocities they keep after the solver step. */

#ifndef HAVOK_DIAGONAL_MOTION_H
#define HAVOK_DIAGONAL_MOTION_H
#include "havok_motion_integration.h"
#include "motion_dispatch.h"
#include "layout_checks.h"

enum { k_havok_diagonal_motion_kind = 4 };

/* The first three entries hold inverse moments about the body axes. The fourth holds inverse mass. */
struct s_havok_inverse_mass_properties
{
	float values[k_havok_matrix_lane_count];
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

/* Both read_state methods read the sphere solver record through this view.
   Multiplying linear and angular by scale gives the sweep velocities. The next pair needs no scaling.
   Linear velocities use world axes and angular velocities use body axes. */
struct s_havok_solver_motion_result
{
	char unknown00[0x10];
	__m128 next_linear;
	__m128 next_angular;
	char unknown30[0x10];
	union
	{
		__m128 linear_velocity;
		__m128 linear;
	};
	union
	{
		__m128 angular_velocity;
		__m128 angular;
	};
	char unknown60[0x20];
};

CHECK_SIZE(s_havok_solver_motion_result, 0x80);

/* This motion saves the scaled mean velocities for the sweep, then keeps the final solver velocities. */
class c_havok_diagonal_inertia_motion : public c_havok_motion_dispatch_base
{
public:
	c_havok_diagonal_inertia_motion(void const *position, void const *orientation);
	HAVOK_OPERATOR_NEW
	__m128 saved_linear;
	__m128 saved_angular;
	s_havok_inverse_mass_properties diagonal;
	union
	{
		__m128 accumulated_force;
		__m128 force;
	};
	union
	{
		__m128 accumulated_torque; /* A nonzero fourth lane marks torque waiting to be applied. */
		__m128 torque;
	};

	/* Save the current velocities for interpolation and advance the pose by one step. */
	virtual void integrate(s_havok_motion_step const *step);

	/* Update velocities over *step seconds with force, gravity, torque and damping.
	   Clear the force and any torque applied. */
	virtual void apply_accumulated(float const *step, __m128 const *gravity);

	/* Apply forces, gravity and damping before writing the solver record. Return the next free record. */
	virtual void *write_state(s_havok_motion_step const *step, __m128 const *gravity, s_havok_motion_output *out);
	virtual void const *read_state(
		s_havok_motion_step const *step, float scale, s_havok_sphere_solver_result const *result);
	virtual long output_size() { return c_motion_dispatch::output_size(); }
	virtual long kind() { return k_havok_diagonal_motion_kind; }
	/* Store the reciprocal in both inverse mass fields. The mass must be nonzero. */
	virtual void set_mass(float mass);
	virtual void havok_motion_set_inverse_mass(float new_inverse_mass);
	virtual void inertia(__m128 *columns) const;
	virtual void inertia_in_world_space(__m128 *out) const;

	/* Read the diagonal of three four-float rows and preserve inverse mass.
	   set_inertia takes the reciprocals. set_inverse_inertia copies the entries directly. */
	virtual void set_inertia(float const *rows);
	virtual void set_inverse_inertia(s_havok_inverse_inertia_diagonal const *matrix);
	virtual void inverse_inertia_local(__m128 *columns) const;
	virtual void inverse_inertia_world(__m128 *out) const;
	virtual void apply_impulse_at(__m128 const &impulse, __m128 const &point);
	virtual void push_angular_change(__m128 const &impulse);

	/* Accumulate force and torque at a world point. The impulse methods change velocity immediately. */
	virtual void push_at(__m128 const &added_force, __m128 const &point);
	virtual void add_force(__m128 const &added_force);
	virtual void add_torque(__m128 const &added_torque);

	/* Rewind the current sweep and replay it to fraction of the full step_length in seconds.
	   Zero is the start and one is the end. The fraction is not clamped. */
	virtual void interpolate(float fraction, float step_length);

	/* Advance by *step seconds using the scaled sweep velocities, then take the final velocities.
	   Use the starting rotation for angular and the final rotation for next_angular. Return result + 1. */
	s_havok_solver_motion_result const *havok_diagonal_motion_apply_solution(
		float const *step, float scale, s_havok_solver_motion_result const *result);
	void set_inertia_diagonal(hkRotation const &inertia_tensor);
	void set_inverse_diagonal(hkRotation const &inverse_inertia_tensor);
	void set_inverse(float new_inverse_mass) { havok_motion_set_inverse_mass(new_inverse_mass); }

protected:
	HAVOK_MOTION_STEP
};

/* This motion converts the mean angular velocity from body to world coordinates and keeps the mean
   velocities after the step. */
class c_havok_mean_velocity_motion : public c_havok_diagonal_inertia_motion
{
public:
	c_havok_mean_velocity_motion(void const *position, void const *orientation);
	using c_motion_dispatch::operator delete;

	virtual void const *read_state(
		s_havok_motion_step const *step, float scale, s_havok_sphere_solver_result const *result);

	/* Advance by the step duration in seconds and return the next solver result. */
	s_havok_solver_motion_result const *havok_mean_velocity_motion_advance(
		float const *step, float scale, s_havok_solver_motion_result const *result);
	virtual long kind();
};

CHECK_SIZE(c_havok_diagonal_inertia_motion, 0x110);
CHECK_OFFSET(c_havok_diagonal_inertia_motion, saved_linear, 0xc0);
CHECK_OFFSET(c_havok_diagonal_inertia_motion, diagonal, 0xe0);
CHECK_SIZE(c_havok_mean_velocity_motion, 0x110);

#endif
