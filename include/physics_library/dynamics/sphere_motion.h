/* The motion of a body that turns equally easily about any axis, so that one moment of inertia is
   enough. It keeps the force and torque for the next step and the velocities that moved the body
   last, from which interpolate finds a pose between two steps. */

#ifndef SPHERE_MOTION_H
#define SPHERE_MOTION_H

#include "motion_dispatch.h"
#include "layout_checks.h"
#include "physlib_motion_integration.h"

enum
{
	k_physlib_sphere_motion_kind = 2,
	k_physlib_scaled_sphere_motion_kind = 3
};

/* A vector of the motion that starts at zero. The accumulators and the saved velocities use it. */
struct s_physlib_sphere_motion_vector
{
	union
	{
		long value[k_physlib_matrix_lane_count];
		float components[k_physlib_matrix_lane_count];
		__m128 vector;
	};

	s_physlib_sphere_motion_vector()
	{
		value[0] = 0;
		value[1] = 0;
		value[2] = 0;
		value[3] = 0;
	}
	operator __m128 &() { return vector; }
	operator __m128 const &() const { return vector; }
	void operator=(__m128 const &source) { vector = source; }
};

/* Each body accumulates force and torque until its next velocity update. */
class c_physlib_sphere_motion : public c_motion_dispatch
{
public:
	c_physlib_sphere_motion(void const *position, void const *orientation);
	s_physlib_sphere_motion_vector force;
	s_physlib_sphere_motion_vector torque;
	s_physlib_sphere_motion_vector saved_linear;
	s_physlib_sphere_motion_vector saved_angular;

	/* Save the velocities and advance the center and rotation by one step. */
	virtual void integrate(s_physlib_motion_step const *step);

	/* Apply force, gravity, torque and damping for *step seconds, then clear force and torque. */
	virtual void apply_accumulated(float const *step, __m128 const *gravity);

	/* Apply the accumulated forces and write the solver state. Return the next output slot. */
	virtual void *write_state(s_physlib_motion_step const *step, __m128 const *gravity, s_physlib_motion_output *out);

	/* Take over the solver's result for this body and return the next body's result. The body moves for one
	   step with the mean velocities, the solver's accumulated velocities times scale. Then it adopts the
	   solver's final velocities. */
	virtual void const *read_state(s_physlib_motion_step const *step, float scale,
		s_physlib_solver_motion_result const *result);
	virtual long output_size() { return c_motion_dispatch::output_size(); }
	virtual long kind() { return k_physlib_sphere_motion_kind; }

	/* Write the inertia as three columns. It is the same in body and in world axes, and so is its inverse. */
	virtual void inertia(__m128 *columns) const;
	virtual void inertia_in_world_space(__m128 *out) const;

	/* Set the one moment of inertia to the largest diagonal entry of three four-float columns. If that is not
	   positive the inverse becomes zero. */
	virtual void set_inertia(float const *columns);

	/* Set the one inverse moment of inertia to the smallest of the three. */
	virtual void set_inverse_inertia(s_physlib_inverse_inertia_diagonal const *info);
	virtual void inverse_inertia_local(__m128 *columns) const;
	virtual void inverse_inertia_world(__m128 *out) const;

	/* Change velocity immediately with a linear impulse at a world point or an angular impulse. */
	virtual void apply_impulse_at(__m128 const &impulse, __m128 const &point);
	virtual void apply_spin_impulse(__m128 const &angular_impulse);

	/* Accumulate a force and its torque about the center of mass until the next step. */
	virtual void add_force_at(__m128 const &applied_force, __m128 const &point);
	virtual void add_force(__m128 const &vector);
	virtual void add_torque(__m128 const &added_torque);

	/* Undo the previous fraction of the step, then replay fraction times step_length seconds. */
	virtual void interpolate(float fraction, float step_length);

protected:
	/* PHYSLIB_MOTION_STEP in physlib_motion_integration.h defines the float pointer overloads
	   that the two functions below call with the step duration in seconds. */
	PHYSLIB_MOTION_STEP
	__forceinline void physlib_motion_step_with_matrix(s_physlib_motion_step const *step)
	{
		physlib_motion_step_with_matrix(&step->delta_time);
	}
	__forceinline void physlib_motion_step_with_quaternion(s_physlib_motion_step const *step)
	{
		physlib_motion_step_with_quaternion(&step->delta_time);
	}

	/* Replay the saved velocities for the product of the two time factors in seconds. Negative times rewind. */
	void physlib_sphere_motion_replay_velocities(float first_time_factor, float second_time_factor);

	/* Add the torque of a force that acts at a point (add_force_at). */
	void add_point_torque(__m128 const &added_torque);
};

/* The same motion with the accumulators as plain vectors. add_force and write_state of
   c_physlib_sphere_motion call the methods here. */
class c_motion_solver_view : public c_motion_fields
{
public:
	__m128 force;
	__m128 torque;

	/* Add to the force for the next step. */
	void add_force(__m128 const &applied_force);
	/* Apply the accumulated forces and write the solver state. Return the next output slot. */
	void *write_state(s_physlib_motion_step const *step, __m128 const *gravity, s_physlib_motion_output *out);
};

CHECK_LAYOUT(offsetof(c_motion_solver_view, force) == offsetof(c_physlib_sphere_motion, force));
CHECK_LAYOUT(offsetof(c_motion_solver_view, torque) == offsetof(c_physlib_sphere_motion, torque));

/* A sphere motion that keeps the mean velocities of the step, where c_physlib_sphere_motion adopts the solver's
   final ones. Its read_state places the body from the quaternion instead of the rotation matrix. It also
   returns the following body's result. */
class c_physlib_scaled_sphere_motion : public c_physlib_sphere_motion
{
public:
	c_physlib_scaled_sphere_motion(void const *position, void const *orientation);
	virtual long kind() { return k_physlib_scaled_sphere_motion_kind; }
	virtual void const *read_state(s_physlib_motion_step const *step, float scale,
		s_physlib_solver_motion_result const *result);
};

#endif
