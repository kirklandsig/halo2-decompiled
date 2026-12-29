/* The motions of keyframed and fixed bodies. Keyframed bodies follow prescribed velocities and ignore
   forces and impulses. Fixed bodies share that interface but keep their pose unchanged during a step.
   src/physics_library/dynamics/physlib_motion_accessors.cpp also has base setters for mass, velocity and pose, which
   physlib_motion_base.h declares. */

#ifndef PHYSLIB_MOTION_ACCESSORS_H
#define PHYSLIB_MOTION_ACCESSORS_H
#include "motion_dispatch.h"
#include "physlib_motion_kinds.h"

/* A keyframed or fixed body can keep its previous dynamic motion to resume simulation later.
   Destroying the body also deletes that saved motion if it is still present. */
class c_physlib_keyframed_motion : public c_motion_dispatch
{
public:
	c_physlib_keyframed_motion(void const *position, void const *orientation);
	c_motion_dispatch *saved_dynamic_motion;

	virtual void integrate(s_physlib_motion_step const *step);
	virtual void apply_accumulated(float const *step, __m128 const *gravity) {}
	/* Supply prescribed velocities, identity axes and zero inverse mass and inertia. Return the next record. */
	virtual void *write_state(s_physlib_motion_step const *step, __m128 const *gravity, s_physlib_motion_output *out);

	/* Advance using the prescribed velocities. Ignore scale and the solver values.
	   Return the address just past this body's 128-byte result. */
	virtual void const *read_state(
		s_physlib_motion_step const *step, float scale, s_physlib_solver_motion_result const *result);
	virtual long output_size() { return c_motion_dispatch::output_size(); }
	virtual long kind() { return _physlib_motion_kind_keyframed; }
	/* All four inertia queries clear three rows. Inertia setters have no effect. */
	virtual void inertia(__m128 *rows) const;
	virtual void inertia_in_world_space(__m128 *rows) const;
	virtual void set_inertia(float const *rows) {}
	virtual void set_inverse_inertia(s_physlib_inverse_inertia_diagonal const *matrix) {}
	virtual void inverse_inertia_local(__m128 *rows) const;
	virtual void inverse_inertia_world(__m128 *rows) const;
	virtual void apply_impulse(__m128 const &impulse) {}
	virtual void apply_impulse_at(__m128 const &impulse, __m128 const &point) {}
	virtual void apply_spin_impulse(__m128 const &impulse) {}
	virtual void add_force_at(__m128 const &added_force, __m128 const &point) {}
	virtual void add_force(__m128 const &added_force) {}
	virtual void add_torque(__m128 const &added_torque) {}
	virtual void interpolate(float fraction, float step_length) {}
	/* Saves the dynamic motion, so the body can resume it later, and copies its centers and sweep radius with
	   zero inverse mass. A null source clears the saved motion and leaves the copies intact. */
	virtual void set_source(c_motion_dispatch *new_source);

	/* These two call write_state and read_state with other argument types and return the next record. The island's
	   step calls them (physlib_island_constraint_solver.cpp). export_state takes the addresses of the step and of
	   gravity as longs. */
	char *export_state(long step, long gravity, s_physlib_motion_output *out)
	{
		return (char *)write_state((s_physlib_motion_step const *)step, (__m128 const *)gravity, out);
	}
	char *integrate_output(s_physlib_motion_step const *step, float scale, s_physlib_motion_output *out)
	{
		return (char *)read_state(step, scale, (s_physlib_solver_motion_result const *)out);
	}
};

/* A fixed body writes seven zero rows and skips its solver result without moving. */
class c_physlib_fixed_motion : public c_physlib_keyframed_motion
{
public:
	c_physlib_fixed_motion(void const *position, void const *orientation);
	virtual void integrate(s_physlib_motion_step const *step) {}
	virtual void *write_state(s_physlib_motion_step const *step, __m128 const *gravity, s_physlib_motion_output *out);
	virtual void const *read_state(
		s_physlib_motion_step const *step, float scale, s_physlib_solver_motion_result const *result);

	/* Copy the pose, sweep and transform with both velocities set to zero. */
	virtual void snapshot_into(c_motion_dispatch *out) const;

	/* Return the address one solver record past base. Ignore step and scale. */
	char const *next_result(s_physlib_motion_step const *step, float scale, char const *base);
	virtual long kind() { return _physlib_motion_kind_fixed; }
};

#endif
