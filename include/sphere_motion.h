#ifndef SPHERE_MOTION_H
#define SPHERE_MOTION_H
#include "motion_dispatch.h"
#include <stddef.h>
#include "motion_step_319f70.h"

// Four cleared vectors follow the motion state. Forces accumulate in the
// first two, and the integration step saves both velocities in the last two.
struct quad_311890
{
	union { long value[4]; float m128_f32[4]; __m128 vector; };

	quad_311890()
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
class class_311890 : public c_motion_dispatch
{
public:
	class_311890(void const *position, void const *orientation);
	using header_3114d0::scale;
	quad_311890 push;
	quad_311890 sum;
	quad_311890 saved_40;
	quad_311890 saved_50;
	OBJECT_NEW_3114B0_ALLOCATE

	virtual void integrate(lane_a_motion_step const *step);
	virtual void apply_accumulated(float const *step, __m128 const *gravity);
	virtual void *write_state(lane_a_motion_step const *step, __m128 const *gravity, lane_a_motion_output *out);
	virtual void const *read_state(lane_a_motion_step const *step, float scale, solver_result_31a0d0 const *result);
	virtual long output_size() { return c_motion_dispatch::output_size(); }
	virtual long kind() { return 2; }
	virtual void inertia(__m128 *out) const;
	virtual void get_inverse_inertia(__m128 *out) const;
	virtual void set_inertia(float const *rows);
	virtual void set_inverse_inertia(info_319ab0 const *info);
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
	__forceinline void step_319f70(lane_a_motion_step const *step) { step_319f70(&step->delta_time); }
	__forceinline void step_2db7a0(lane_a_motion_step const *step) { step_2db7a0(&step->delta_time); }
	void move_31a2b0(float duration, float fraction);
	void add(__m128 const &vector);
};

// The solver reads the same two vectors as the force and torque operations.
class c_motion_solver_view : public c_motion_fields
{
public:
	union { __m128 force; __m128 sum; };
	__m128 torque;

	void add(__m128 const &vector);
	void *write_state(lane_a_motion_step const *step, __m128 const *gravity, lane_a_motion_output *out);
};

typedef char assert_sphere_force_offset[(offsetof(c_motion_solver_view, force) == offsetof(class_311890, push)) ? 1 : -1];
typedef char assert_sphere_torque_offset[(offsetof(c_motion_solver_view, torque) == offsetof(class_311890, sum)) ? 1 : -1];

// 0x414428 changes how the solver result advances the pose.
class class_311920 : public class_311890
{
public:
	class_311920(void const *position, void const *orientation);
	virtual long kind() { return 3; }
	virtual void const *read_state(lane_a_motion_step const *step, float scale, solver_result_31a0d0 const *result);
};

#endif
