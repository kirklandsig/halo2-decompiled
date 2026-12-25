#ifndef SPHERE_MOTION_H
#define SPHERE_MOTION_H
// Havok (third-party physics library): the motion of a rigid body that turns equally easily about every axis,
// so that one number holds its inertia. Two kinds of it take the solver's result differently.
#include "motion_dispatch.h"
#include "layout_checks.h"
#include "havok_motion_integration.h"

// a vector that starts as zero
struct s_havok_sphere_motion_vector
{
	union { long value[4]; float components[4]; __m128 vector; };

	s_havok_sphere_motion_vector()
	{
		value[0] = 0;
		value[1] = 0;
		value[2] = 0;
		value[3] = 0;
	}
	operator __m128 &() { return vector; }
	operator __m128 const &() const { return vector; }
	void operator=(__m128 const &v) { vector = v; }
};

// A sphere has the same inertia about each axis and accumulates force and torque until the next
// step. A step saves the linear velocity in saved_linear and the angular velocity in saved_angular, from which
// interpolate can go back to a moment within it.
class c_havok_sphere_motion : public c_motion_dispatch
{
public:
	c_havok_sphere_motion(void const *position, void const *orientation);
	s_havok_sphere_motion_vector force;
	s_havok_sphere_motion_vector torque;
	s_havok_sphere_motion_vector saved_linear;
	s_havok_sphere_motion_vector saved_angular;
	HAVOK_OPERATOR_NEW_ALLOCATE

	virtual void integrate(s_havok_motion_step const *step);
	virtual void apply_accumulated(float const *step, __m128 const *gravity);
	virtual void *write_state(s_havok_motion_step const *step, __m128 const *gravity, s_havok_motion_output *out);
	virtual void const *read_state(s_havok_motion_step const *step, float scale, s_havok_sphere_solver_result const *result);
	virtual long output_size() { return c_motion_dispatch::output_size(); }
	virtual long kind() { return 2; }
	virtual void inertia(__m128 *out) const;
	virtual void inertia_in_world_space(__m128 *out) const;
	virtual void set_inertia(float const *rows);
	virtual void set_inverse_inertia(s_havok_inverse_inertia_diagonal const *info);
	virtual void inverse_inertia_local(__m128 *out) const;
	virtual void inverse_inertia_world(__m128 *out) const;
	virtual void apply_impulse_at(__m128 const &value, __m128 const &point);
	virtual void push_angular_change(__m128 const &value);
	virtual void push_at(__m128 const &value, __m128 const &point);
	virtual void add_force(__m128 const &value);
	virtual void add_torque(__m128 const &value);
	virtual void interpolate(float time, float step_length);

protected:
	HAVOK_MOTION_STEP
	__forceinline void havok_motion_step_with_matrix(s_havok_motion_step const *step) { havok_motion_step_with_matrix(&step->delta_time); }
	__forceinline void havok_motion_step_with_quaternion(s_havok_motion_step const *step) { havok_motion_step_with_quaternion(&step->delta_time); }
	void havok_sphere_motion_replay_velocities(float duration, float fraction);
	void add(__m128 const &vector);
};

// The solver reads the accumulated force and torque before integration.
class c_motion_solver_view : public c_motion_fields
{
public:
	__m128 force;
	__m128 torque;

	void add(__m128 const &vector);
	void *write_state(s_havok_motion_step const *step, __m128 const *gravity, s_havok_motion_output *out);
};

CHECK_LAYOUT(offsetof(c_motion_solver_view, force) == offsetof(c_havok_sphere_motion, force));
CHECK_LAYOUT(offsetof(c_motion_solver_view, torque) == offsetof(c_havok_sphere_motion, torque));

// The same motion, but after a step it keeps the scaled velocities that moved it, where the other takes the
// next velocities from the solver's result. It also places the body from its quaternion instead of its
// matrix.
class c_havok_scaled_sphere_motion : public c_havok_sphere_motion
{
public:
	c_havok_scaled_sphere_motion(void const *position, void const *orientation);
	virtual long kind() { return 3; }
	virtual void const *read_state(s_havok_motion_step const *step, float scale, s_havok_sphere_solver_result const *result);
};

#endif
