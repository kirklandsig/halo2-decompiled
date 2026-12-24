// @flags /O2 /GL-
// Havok (third-party physics library): a step of the simulation: the step's
// listeners are told first; then each island, last first, is integrated and
// told of the step, between two timing marks, unless the work is handed to
// havok_island_solve_constraints.
#include "havok_timer_marks.h"

// the step as the islands see it
struct s_havok_island_step_input
{
	char unknown0[0x10];
	char step_timing[0x10];
	char solver_parameters[0x30];
	char constraint_input[0x10];
};

class c_havok_island_step_listener
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	// told of the step before the islands
	virtual void slot_5(void *step) {}
};

// what each island holds at 0x3c: integrated (slot 2), then told of the step
// (slot 1)
class c_havok_integrated_motion
{
public:
	virtual void slot_0() {}
	virtual void slot_1(void *step) {}
	virtual void slot_2(void *step, void *world_info) {}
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

// the step's listeners
struct s_havok_island_step_listeners
{
	c_havok_island_step_listener **data;
	long size;
	long capacity_and_flags;

	c_havok_island_step_listener **begin() { return data; }
	c_havok_island_step_listener **end() { return data + size; }
};

void __cdecl havok_island_solve_constraints(void *step_10, void *step_20, void *step_50, void *world_info,
	void *simulation, void *islands, long island_count, long field_58, long field_5c);

class c_havok_island_integrator
{
public:
	char unknown0[0x20];
	s_havok_integration_world *world;
	char unknown24[0x3c - 0x24];
	s_havok_integrated_entity **islands;
	long island_count;
	char unknown44[0x4c - 0x44];
	s_havok_island_step_listeners listeners;
	long constraints;
	long joint_count;

	void havok_island_integrate(s_havok_island_step_input *step);
};

// Runs the actions of an island, then moves its bodies directly or through the constraint solver.
// @retail 0x316a20
void c_havok_island_integrator::havok_island_integrate(s_havok_island_step_input *step)
{
	c_havok_island_step_listener **listener = listeners.begin();
	c_havok_island_step_listener **end = listeners.end();
	for (; listener != end; listener++)
	{
		(*listener)->slot_5(step->step_timing);
	}
	if (joint_count == 0)
	{
		havok_timer_try_append("TtIntegrate");
		for (int i = island_count - 1; i >= 0; i--)
		{
			c_havok_integrated_motion *integrated = islands[i]->integrated;
			integrated->slot_2(step->step_timing, world->gravity);
			integrated->slot_1(step->step_timing);
		}
		havok_timer_try_append("Et");
	}
	else
	{
		havok_island_solve_constraints(step->step_timing, step->solver_parameters, step->constraint_input, world->gravity, this, islands,
			island_count, constraints, joint_count);
	}
}
