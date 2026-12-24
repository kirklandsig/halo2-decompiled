#ifndef SPHERE_MOTION_H
#define SPHERE_MOTION_H
#include "motion_dispatch.h"
#include <stddef.h>
#include "havok_motion_integration.h"

// Four cleared vectors follow the motion state. Forces accumulate in the
// first two, and the integration step saves both velocities in the last two.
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

// 0x4143a8, the motion with the same inertia about each axis.
class c_havok_sphere_motion : public c_motion_dispatch
{
public:
	c_havok_sphere_motion(void const *position, void const *orientation);
	using c_havok_motion_parameter_base::scale;
	s_havok_sphere_motion_vector push;
	s_havok_sphere_motion_vector sum;
	s_havok_sphere_motion_vector saved_40;
	s_havok_sphere_motion_vector saved_50;
	OBJECT_NEW_3114B0_ALLOCATE

	virtual void integrate(s_havok_motion_step const *step);
	virtual void apply_accumulated(float const *step, __m128 const *gravity);
	virtual void *write_state(s_havok_motion_step const *step, __m128 const *gravity, s_havok_motion_output *out);
	virtual void const *read_state(s_havok_motion_step const *step, float scale, s_havok_sphere_solver_result const *result);
	virtual long output_size() { return c_motion_dispatch::output_size(); }
	virtual long kind() { return 2; }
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
	virtual void interpolate(float time, float step_length);

protected:
	MOTION_STEP_319F70
	__forceinline void havok_motion_step_with_matrix(s_havok_motion_step const *step) { havok_motion_step_with_matrix(&step->delta_time); }
	__forceinline void havok_motion_step_with_quaternion(s_havok_motion_step const *step) { havok_motion_step_with_quaternion(&step->delta_time); }
	void havok_sphere_motion_replay_velocities(float duration, float fraction);
	void add(__m128 const &vector);
};

// The solver reads the same two vectors as the force and torque operations.
class c_motion_solver_view : public c_motion_fields
{
public:
	union { __m128 force; __m128 sum; };
	__m128 torque;

	void add(__m128 const &vector);
	void *write_state(s_havok_motion_step const *step, __m128 const *gravity, s_havok_motion_output *out);
};

typedef char assert_sphere_force_offset[(offsetof(c_motion_solver_view, force) == offsetof(c_havok_sphere_motion, push)) ? 1 : -1];
typedef char assert_sphere_torque_offset[(offsetof(c_motion_solver_view, torque) == offsetof(c_havok_sphere_motion, sum)) ? 1 : -1];

// 0x414428 changes how the solver result advances the pose.
class c_havok_scaled_sphere_motion : public c_havok_sphere_motion
{
public:
	c_havok_scaled_sphere_motion(void const *position, void const *orientation);
	virtual long kind() { return 3; }
	virtual void const *read_state(s_havok_motion_step const *step, float scale, s_havok_sphere_solver_result const *result);
};

#endif
