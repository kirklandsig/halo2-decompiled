// Keyframed bodies follow prescribed velocities and ignore forces and impulses.
// Fixed bodies share that interface but keep their pose unchanged during a step.

#ifndef HAVOK_MOTION_ACCESSORS_H
#define HAVOK_MOTION_ACCESSORS_H
#include "motion_dispatch.h"

class c_havok_keyframed_motion : public c_motion_dispatch
{
public:
	c_havok_keyframed_motion(void const *position, void const *orientation);
	HAVOK_REFERENCED_NEW(0x29)
	c_havok_keyframed_motion *source;

	virtual void integrate(s_havok_motion_step const *step);
	virtual void apply_accumulated(float const *, __m128 const *) {}
	virtual void *write_state(s_havok_motion_step const *, __m128 const *, s_havok_motion_output *out);
	virtual void const *read_state(s_havok_motion_step const *, float, s_havok_sphere_solver_result const *);
	virtual long output_size() { return c_motion_dispatch::output_size(); }
	virtual long kind() { return 6; }
	virtual void inertia(__m128 *out) const;
	virtual void inertia_in_world_space(__m128 *out) const;
	virtual void set_inertia(float const *) {}
	virtual void set_inverse_inertia(s_havok_inverse_inertia_diagonal const *) {}
	virtual void inverse_inertia_local(__m128 *out) const;
	virtual void inverse_inertia_world(__m128 *out) const;
	virtual void push_linear_change(__m128 const &) {}
	virtual void apply_impulse_at(__m128 const &, __m128 const &) {}
	virtual void push_angular_change(__m128 const &) {}
	virtual void push_at(__m128 const &, __m128 const &) {}
	virtual void add_force(__m128 const &) {}
	virtual void add_torque(__m128 const &) {}
	virtual void interpolate(float, float) {}
	virtual void set_source(c_havok_keyframed_motion *value);

	char *export_state(long step, long gravity, s_havok_motion_output *out)
	{
		return (char *)write_state((s_havok_motion_step const *)step, (__m128 const *)gravity, out);
	}
	char *integrate_output(s_havok_motion_step const *step, float scale, s_havok_motion_output *out)
	{
		return (char *)read_state(step, scale, (s_havok_sphere_solver_result const *)out);
	}
};

class c_havok_fixed_motion : public c_havok_keyframed_motion
{
public:
	c_havok_fixed_motion(void const *position, void const *orientation);
	virtual void integrate(s_havok_motion_step const *) {}
	virtual void *write_state(s_havok_motion_step const *, __m128 const *, s_havok_motion_output *out);
	virtual void const *read_state(s_havok_motion_step const *step, float scale, s_havok_sphere_solver_result const *result);
	virtual void snapshot_into(c_motion_dispatch *out) const;

	char const *next_result(s_havok_motion_step const *step, float scale, char const *base);
	virtual long kind() { return 7; }
};
#endif
