/* The two motions of a body with diagonal inertia: c_physlib_diagonal_inertia_motion and
   c_physlib_mean_velocity_motion. Both store the inertia in body coordinates and save velocities for sweep
   interpolation.
   In these coordinates each axis has its own moment of inertia, the resistance to turning about that axis.
   The sweep is the path through one step. Both motions use the mean velocities along it.
   They differ in which velocities they keep after the solver step. */

#ifndef PHYSLIB_DIAGONAL_MOTION_H
#define PHYSLIB_DIAGONAL_MOTION_H
#include "physlib_motion_integration.h"
#include "physlib_motion_kinds.h"
#include "motion_dispatch.h"
#include "layout_checks.h"

/* A lane is one of the four floats of a vector. A direction needs three, so the fourth is free for another value. */
enum
{
	k_physlib_inverse_mass_lane = 3
};

/* The first three entries hold inverse moments about the body axes. The fourth holds inverse mass. */
struct s_physlib_inverse_mass_properties
{
	float values[k_physlib_matrix_lane_count];
	float &operator[](int index) { return values[index]; }
	float const &operator[](int index) const { return values[index]; }

	s_physlib_inverse_mass_properties()
	{
		values[0] = 1.0f;
		values[1] = 1.0f;
		values[2] = 1.0f;
		values[k_physlib_inverse_mass_lane] = 1.0f;
	}
};

/* This motion scales the accumulated velocities to get the means for the sweep.
   It saves those means and keeps the final solver velocities for the next step. */
class c_physlib_diagonal_inertia_motion : public c_physlib_motion_dispatch_base
{
public:
	c_physlib_diagonal_inertia_motion(void const *position, void const *orientation);
	__m128 saved_linear; /* The two velocities of the last sweep. interpolate moves the body along them. */
	__m128 saved_angular;
	s_physlib_inverse_mass_properties diagonal; /* One vector in c_physlib_motion_force_view. */
	__m128 force; /* The sum of the forces that wait for the next velocity update. */
	__m128 torque; /* The same for torques. A nonzero fourth lane marks torque waiting to be applied. */

	/* Save the current velocities for interpolation and advance the pose by one step. */
	virtual void integrate(s_physlib_motion_step const *step);

	/* Update velocities over *step seconds with force, gravity, torque and damping.
	   Clear the force and any torque applied. */
	virtual void apply_accumulated(float const *step, __m128 const *gravity);

	/* Apply forces, gravity and damping before writing the solver record. Return the next free record. */
	virtual void *write_state(s_physlib_motion_step const *step, __m128 const *gravity, s_physlib_motion_output *out);
	/* Advances the pose from the solver result and returns the next record. */
	virtual void const *read_state(
		s_physlib_motion_step const *step, float scale, s_physlib_solver_motion_result const *result);
	virtual long output_size() { return c_motion_dispatch::output_size(); }
	virtual long kind() { return _physlib_motion_kind_diagonal_inertia; }
	/* Store the reciprocal in both inverse mass fields. The mass must be nonzero. */
	virtual void set_mass(float mass);
	virtual void physlib_motion_set_inverse_mass(float new_inverse_mass);

	/* Write the inertia matrix as three columns, in body axes or in world axes. */
	virtual void inertia(__m128 *columns) const;
	virtual void inertia_in_world_space(__m128 *out) const;

	/* Read the diagonal of a matrix stored as three columns of four floats and preserve inverse mass.
	   set_inertia takes the reciprocals. set_inverse_inertia copies the entries directly. */
	virtual void set_inertia(float const *columns);
	virtual void set_inverse_inertia(s_physlib_inverse_inertia_diagonal const *matrix);
	virtual void inverse_inertia_local(__m128 *columns) const;
	virtual void inverse_inertia_world(__m128 *out) const;

	/* Change the velocities at once, with an impulse at a world point or an angular impulse in world axes. */
	virtual void apply_impulse_at(__m128 const &impulse, __m128 const &point);
	virtual void apply_spin_impulse(__m128 const &impulse);

	/* Accumulate force and torque for the next velocity update. The point is in world space. */
	virtual void add_force_at(__m128 const &added_force, __m128 const &point);
	virtual void add_force(__m128 const &added_force);
	virtual void add_torque(__m128 const &added_torque);

	/* Rewind the current sweep and replay it to fraction of the full step_length in seconds.
	   Zero is the start and one is the end. The fraction is not clamped. */
	virtual void interpolate(float fraction, float step_length);

	/* Advance by *step seconds at the mean velocities and return result + 1.
	   Multiply the accumulated velocities by scale to get the means. Then take the final velocities.
	   Use the starting rotation for accumulated_angular and the final rotation for next_angular_velocity. */
	s_physlib_solver_motion_result const *physlib_diagonal_motion_apply_solution(
		float const *step, float scale, s_physlib_solver_motion_result const *result);

	/* The work of set_inertia and set_inverse_inertia, with the matrix as a rotation record of three columns. */
	void set_inertia_diagonal(s_physlib_rotation const &inertia_tensor);
	void set_inverse_diagonal(s_physlib_rotation const &inverse_inertia_tensor);
	/* The short form of physlib_motion_set_inverse_mass, for set_mass. */
	void set_inverse_mass(float new_inverse_mass) { physlib_motion_set_inverse_mass(new_inverse_mass); }

protected:
	PHYSLIB_MOTION_STEP
};

/* This motion keeps the mean velocities after the step. c_physlib_diagonal_inertia_motion takes the solver's final
   velocities instead. Both convert the mean angular velocity from body to world coordinates. */
class c_physlib_mean_velocity_motion : public c_physlib_diagonal_inertia_motion
{
public:
	c_physlib_mean_velocity_motion(void const *position, void const *orientation);

	/* Advances the pose from the solver result and returns the next record. */
	virtual void const *read_state(
		s_physlib_motion_step const *step, float scale, s_physlib_solver_motion_result const *result);

	/* Advance by the step duration in seconds and return the next solver result. */
	s_physlib_solver_motion_result const *physlib_mean_velocity_motion_advance(
		float const *step, float scale, s_physlib_solver_motion_result const *result);
	virtual long kind();
};

CHECK_SIZE(c_physlib_diagonal_inertia_motion, 0x110);
CHECK_OFFSET(c_physlib_diagonal_inertia_motion, saved_linear, 0xc0);
CHECK_OFFSET(c_physlib_diagonal_inertia_motion, diagonal, 0xe0);
CHECK_SIZE(c_physlib_mean_velocity_motion, 0x110);

/* A view of the first part of either diagonal motion, up to the saved velocities. integrate casts the motion to this
   class to run the pose step that both share. PHYSLIB_MOTION_STEP in physlib_motion_integration.h supplies the step.
   The checks below make sure that the layouts agree. */
class c_physlib_diagonal_motion_step : public c_physlib_motion_dispatch_base
{
public:
	__m128 saved_linear;
	__m128 saved_angular;

	void physlib_diagonal_motion_integrate_pose(float const *step);

	PHYSLIB_MOTION_STEP
};

CHECK_SIZE(c_physlib_motion_dispatch_base, 0xc0);
CHECK_OFFSET(c_physlib_diagonal_motion_step, sweep_radius, 0xc);
CHECK_OFFSET(c_physlib_diagonal_motion_step, local_centre_inverse_mass, 0x20);
CHECK_OFFSET(c_physlib_diagonal_motion_step, rotation, 0x30);
CHECK_OFFSET(c_physlib_diagonal_motion_step, world_linear_velocity, 0x40);
CHECK_OFFSET(c_physlib_diagonal_motion_step, world_angular_velocity, 0x50);
CHECK_OFFSET(c_physlib_diagonal_motion_step, previous_centre_and_sweep, 0x60);
CHECK_OFFSET(c_physlib_diagonal_motion_step, world_centre_and_fraction, 0x70);
CHECK_OFFSET(c_physlib_diagonal_motion_step, transform_rotation, 0x80);
CHECK_OFFSET(c_physlib_diagonal_motion_step, transform_translation, 0xb0);
CHECK_OFFSET(c_physlib_diagonal_motion_step, saved_linear, 0xc0);
CHECK_OFFSET(c_physlib_diagonal_motion_step, saved_angular, 0xd0);
CHECK_SIZE(c_physlib_diagonal_motion_step, 0xe0);

CHECK_LAYOUT(offsetof(c_physlib_diagonal_inertia_motion, saved_linear) == offsetof(c_physlib_diagonal_motion_step, saved_linear) &&
	offsetof(c_physlib_diagonal_inertia_motion, saved_angular) ==
	offsetof(c_physlib_diagonal_motion_step, saved_angular) &&
	offsetof(c_physlib_diagonal_inertia_motion, diagonal) == sizeof(c_physlib_diagonal_motion_step));

#endif
