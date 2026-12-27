// @flags /O2 /GL-
// An island runs its actions before advancing its bodies. If the constraint list is empty,
// the island skips the solver and integrates each body's motion directly.
#include "havok_timer_marks.h"
#include "havok_island_step.h"

struct s_havok_island_step_input
{
	char unknown0[0x10];
	char step_timing[0x10];
	char solver_parameters[0x30];
	char constraint_input[0x10];
};

class c_havok_integrated_action
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}

	// Apply the action for the current simulation step.
	// The island supplies the step timing before any bodies move.
	virtual void apply_action(void *step) {}
};

class c_havok_integrated_motion
{
public:
	virtual void slot_0() {}
	virtual void integrate(void *step) {}
	virtual void apply_accumulated(void *step, void *gravity) {}
};

struct s_havok_integrated_entity
{
	char unknown0[0x3c];
	c_havok_integrated_motion *integrated;
};

struct s_havok_integration_world
{
	char unknown0[0xe0];
	char gravity[0x10];
};

void __cdecl havok_island_solve_constraints(void *step_timing, void *solver_parameters, void *constraint_input, void *gravity,
	void *island, void *bodies, long body_count, long constraints, long constraint_count);

// Runs the island's actions and advances its bodies, using the solver only when the island has constraints.
// The direct path visits bodies in reverse order. Dynamic motions apply gravity and accumulated forces
// and torque before integrating their poses.
// @retail 0x316a20
void c_havok_island_integrator::havok_island_integrate(s_havok_island_step_input *step)
{
	c_havok_integrated_action **action = actions.begin();
	c_havok_integrated_action **end = actions.end();
	for (; action != end; action++)
	{
		(*action)->apply_action(step->step_timing);
	}
	if (constraint_count == 0)
	{
		havok_timer_try_append("TtIntegrate");
		for (int i = body_count - 1; i >= 0; i--)
		{
			c_havok_integrated_motion *motion = bodies[i]->integrated;
			motion->apply_accumulated(step->step_timing, world->gravity);
			motion->integrate(step->step_timing);
		}
		havok_timer_try_append("Et");
	}
	else
	{
		havok_island_solve_constraints(step->step_timing, step->solver_parameters, step->constraint_input,
			world->gravity, this, bodies, body_count, constraints, constraint_count);
	}
}
