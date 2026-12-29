// @flags /O2 /GL-
// Advances one island of the physics world by one step. An island is a group of bodies that are simulated together.
// First its actions run, which are effects on bodies that repeat in every step. Then the bodies move. If joints or
// contacts connect them, the solver works out their velocities. If not, each body moves by itself.
#include "physlib_timer_marks.h"
#include "physlib_island_step.h"
#include "physlib_solver_dispatch.h"

// The input of a step, which the world keeps (s_physlib_collision_step_state in physlib_world_step.h), in the parts
// that the island passes on. physlib_island_constraint_solver.cpp names the records of the last three.
struct s_physlib_island_step_input
{
	char collision_input[0x10];
	char step_timing[0x10];
	char solver_parameters[0x30];
	char constraint_input[0x10];
};

// An action, of which only the call for each step matters here. The slots keep the place of its other functions.
class c_physlib_integrated_action
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}

	// Apply the action for the current simulation step.
	// The island supplies the step timing before any bodies move.
	virtual void apply_action(void *step) {}
};

// The motion of a body, with the two calls that move a body without the solver (c_motion_dispatch in
// physlib_motion_base.h).
class c_physlib_integrated_motion
{
public:
	virtual void destructor_slot() {}
	virtual void integrate(void *step) {}
	virtual void apply_accumulated(void *step, void *gravity) {}
};

// A body, of which only the motion matters here (c_physlib_rigid_body).
struct s_physlib_integrated_entity
{
	char body_before_motion[0x3c];
	c_physlib_integrated_motion *motion;
};

// The world, of which only the gravity matters here (c_physlib_world).
struct s_physlib_integration_world
{
	char world_before_gravity[0xe0];
	char gravity[0x10];
};

// Runs the island's actions and advances its bodies, using the solver only when the island has constraints.
// Without the solver the bodies move in reverse order. A dynamic motion first takes up gravity and the forces and
// torque that have gathered, then moves the body.
// @retail 0x316a20
void c_physlib_island_integrator::physlib_island_integrate(s_physlib_island_step_input *step)
{
	c_physlib_integrated_action **action = actions.begin();
	c_physlib_integrated_action **end = actions.end();
	for (; action != end; action++)
	{
		(*action)->apply_action(step->step_timing);
	}
	if (constraint_count == 0)
	{
		physlib_timer_try_append("TtIntegrate");
		for (int i = body_count - 1; i >= 0; i--)
		{
			c_physlib_integrated_motion *motion = bodies[i]->motion;
			motion->apply_accumulated(step->step_timing, world->gravity);
			motion->integrate(step->step_timing);
		}
		physlib_timer_try_append("Et");
	}
	else
	{
		physlib_island_solve_constraints(step->step_timing, step->solver_parameters, step->constraint_input,
			world->gravity, this, bodies, body_count, constraints, constraint_count);
	}
}
