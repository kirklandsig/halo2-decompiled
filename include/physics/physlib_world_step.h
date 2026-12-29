/* physlib_world_step advances the physics world for one tick, then requests late updates for objects whose
   bodies may have moved. The rest of this header is the world as the step itself sees it.
   c_physlib_world_stepper has the two passes of a step, collision detection and integration. The records above
   it hold the timing and the input that the passes share. */

#ifndef PHYSLIB_WORLD_STEP_H
#define PHYSLIB_WORLD_STEP_H

#include "physlib_growable_array.h"
#include "physlib_step_timing.h"
#include "layout_checks.h"

/* Advance the physics world one tick and request late updates for objects whose bodies may have moved.
   Do nothing if the world does not exist. Include bodies on active islands and bodies that fell asleep
   during the step and are still asleep. A body without an island counts as asleep.
   Only components in the world receive updates. */
void __fastcall physlib_world_step();

// The solver's timing for one step, which the world keeps in solver_timing. Each iteration advances an equal
// fraction of the step, iteration_time_fraction. substep_time is the duration of one iteration in seconds.
// step_times repeats it and adds the duration of the full step.
struct s_physlib_solver_timing
{
	float substep_time;
	float inverse_substep_time;
	char unknown8[0xc - 8];
	long solver_iteration_count;
	float iteration_time_fraction;
	char unknown14[0x28 - 0x14];
	s_physlib_solver_step_times step_times;

	// Calculates the durations of one iteration and of the full step from the timing of the step.
	void set_from(s_physlib_step_timing const *timing)
	{
		substep_time = timing->delta_time * iteration_time_fraction;
		inverse_substep_time = solver_iteration_count * timing->inverse_delta_time;
		step_times.set_from(this);
	}
};

// Copies the substep times and calculates the full step times from them. Each value is read through
// the pointer after the preceding store to match the original's code.
inline void s_physlib_solver_step_times::set_from(s_physlib_solver_timing const *solver_timing)
{
	substep_time = solver_timing->substep_time;
	inverse_substep_time = solver_timing->inverse_substep_time;
	full_step_time = solver_timing->solver_iteration_count * solver_timing->substep_time;
	inverse_full_step_time = solver_timing->iteration_time_fraction * solver_timing->inverse_substep_time;
}

// What collision detection needs besides the bodies. It has the fields of s_physlib_collision_input_fields
// in physlib_world.h.
struct s_physlib_step_collision_input
{
	void *dispatcher;
	void *filter;
	float contact_margin;
	void *step_settings;
};

// The solver parameters as collision detection writes them. From substep_time on, they are the fields of
// s_physlib_solver_timing. The bytes in front hold the solver's error, velocity and friction scales.
struct s_physlib_collision_step_times
{
	char unknown0[0x18];
	float substep_time;
	float inverse_substep_time;
	char unknown20[4];
	long solver_iteration_count;
	float iteration_time_fraction;
	char unknown2c[0x14];
	s_physlib_solver_step_times step_times;
};

// The whole step input: the collision input, the step timing and the solver parameters.
struct s_physlib_collision_step_state : s_physlib_step_collision_input
{
	s_physlib_step_timing step_timing;
	s_physlib_collision_step_times solver_timing;
};

CHECK_SIZE(s_physlib_collision_step_state, 0x68);

class c_physlib_island_collision_detection;
class c_physlib_step_reference;
class c_physlib_split_island;

PHYSLIB_GROWABLE_ARRAY(s_physlib_island_pointer_array, c_physlib_split_island *);

// This view of c_physlib_world has the methods that run a step.
class c_physlib_world_stepper
{
public:
	char unknown0[8];
	// Both passes walk this list of active islands, but it can change in between. After collision detection,
	// merges and removals take islands out. Integration first drops those that were asked to sleep, then
	// those that fall asleep during its walk. At its end the splitter can add new islands.
	union
	{
		s_physlib_island_pointer_array islands;
		struct
		{
			c_physlib_island_collision_detection **active_islands;
			long island_count;
		};
	};
	char unknown14[0x24 - 0x14];
	long pending_merge_count;
	char unknown28[0xa0 - 0x28];
	// Each count belongs to a separate list of island listeners.
	int post_integration_listener_count;
	char unknowna4[0xac - 0xa4];
	int post_collision_listener_count;
	char unknownb0[0xc4 - 0xb0];
	void const *broadphase;
	char unknownc8[0xcc - 0xc8];
	s_physlib_step_collision_input const *collision_input;
	char unknownd0[0xf4 - 0xd0];
	long pending_removal_count;
	char unknownf8[0x100 - 0xf8];
	long pending_constraint_removal_count;
	char unknown104[0x10c - 0x104];
	long pending_deactivation_count;
	char unknown110[0x114 - 0x110];
	// The queue holds a reference to each entity until the world closes the gaps
	// in its listener, constraint and action lists.
	c_physlib_step_reference **pending_compactions;
	long pending_compaction_count;
	char unknown11c[0x12c - 0x11c];
	bool stepping; // The lock of the world. While it is true, removals wait in their queues.
	bool collision_pass_running;
	char unknown12e[0x140 - 0x12e];
	// The two passes share one step record through this union to match the original's code. Collision detection
	// writes it through state. Integration uses the names in the struct below.
	union
	{
		s_physlib_collision_step_state state;
		struct
		{
			s_physlib_step_collision_input input;
			s_physlib_step_timing step_timing;
			char unknown158[0x170 - 0x158];
			s_physlib_solver_timing solver_timing;
		};
	};
	char unknown1a8[0x23c - 0x1a8];
	bool uses_separate_islands;
	bool can_deactivate_islands;

	// The first pass finds contacts in each active island. It processes pending merges before and after
	// the island walk, then handles removals and checks for merges again.
	void physlib_world_detect_collisions(s_physlib_step_timing const *timing);

	// The second pass: advances the bodies of each active island or puts the island to sleep.
	void physlib_world_integrate_islands(s_physlib_step_timing const *timing);

	// Removes empty active islands and splits marked islands whose bodies are no longer linked.
	void physlib_world_split_disconnected_islands();

	// Runs both passes for one step.
	void physlib_world_simulate_step(s_physlib_step_timing const *timing);
};
CHECK_OFFSET(c_physlib_world_stepper, islands, 0x8);
CHECK_OFFSET(c_physlib_world_stepper, active_islands, 0x8);
CHECK_OFFSET(c_physlib_world_stepper, island_count, 0xc);
CHECK_OFFSET(c_physlib_world_stepper, pending_merge_count, 0x24);
CHECK_OFFSET(c_physlib_world_stepper, stepping, 0x12c);
CHECK_OFFSET(c_physlib_world_stepper, state, 0x140);
CHECK_OFFSET(c_physlib_world_stepper, solver_timing, 0x170);
CHECK_OFFSET(c_physlib_world_stepper, uses_separate_islands, 0x23c);

#endif
