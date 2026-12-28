/* havok_world_step advances the physics world for one tick, then requests late updates for objects whose
   bodies may have moved. The rest of this header is the world as the step itself sees it.
   c_havok_world_stepper has the two passes of a step, collision detection and integration. The records above
   it hold the timing and the input that the passes share. */

#ifndef HAVOK_WORLD_STEP_H
#define HAVOK_WORLD_STEP_H

#include "havok_growable_array.h"
#include "havok_step_timing.h"
#include "layout_checks.h"

/* Advance the physics world one tick and request late updates for objects whose bodies may have moved.
   Do nothing if the world does not exist. Include bodies on active islands and bodies that fell asleep
   during the step and are still asleep. A body without an island counts as asleep.
   Only components in the world receive updates. */
void __fastcall havok_world_step();

// The solver's timing for one step, which the world keeps at offset 0x170. Each iteration advances an equal
// fraction of the step. scaled_delta is the duration of one iteration in seconds. step_times repeats it as
// substep_time and adds the duration of the full step.
struct s_havok_solver_timing
{
	float scaled_delta;
	float inverse_substep_time;
	char unknown8[0xc - 8];
	long solver_iteration_count;
	float iteration_time_fraction;
	char unknown14[0x28 - 0x14];
	s_havok_solver_step_times step_times;

	void scale_by(s_havok_step_timing const *description)
	{
		scaled_delta = description->delta_time * iteration_time_fraction;
		inverse_substep_time = solver_iteration_count * description->inverse_delta_time;
		step_times.set_from(this);
	}
};

// Recovers the full step times from the substep times. Each term is read through the pointer
// after the preceding store to match the original's code.
inline void s_havok_solver_step_times::set_from(s_havok_solver_timing const *terms)
{
	substep_time = terms->scaled_delta;
	inverse_substep_time = terms->inverse_substep_time;
	full_step_time = terms->solver_iteration_count * terms->scaled_delta;
	inverse_full_step_time = terms->iteration_time_fraction * terms->inverse_substep_time;
}

// What collision detection needs besides the bodies. It has the fields of s_havok_collision_input_fields
// in havok_world.h.
struct s_havok_step_collision_input
{
	void *dispatcher;
	void *filter;
	float contact_margin;
	void *step_settings;
};

// The solver parameters as collision detection writes them. From scaled_delta on, they are the fields of
// s_havok_solver_timing.
struct s_havok_collision_step_times
{
	char unknown0[0x18];
	float scaled_delta;
	float inverse_substep_time;
	char unknown20[4];
	long solver_iteration_count;
	float iteration_time_fraction;
	char unknown2c[0x14];
	s_havok_solver_step_times step_times;
};

// The whole step input: the collision input, the step timing and the solver parameters.
struct s_havok_collision_step_state : s_havok_step_collision_input
{
	s_havok_step_timing description;
	s_havok_collision_step_times terms;
};

CHECK_SIZE(s_havok_collision_step_state, 0x68);

class c_havok_island_collision_detection;
class c_havok_step_reference;
class c_havok_split_island;

HAVOK_GROWABLE_ARRAY(s_havok_island_pointer_array, c_havok_split_island *);

// This view of c_havok_world has the methods that run a step.
class c_havok_world_stepper
{
public:
	char unknown0[8];
	// Both passes walk this list of active islands, but it can change in between. After collision detection,
	// merges and removals take islands out. Integration first drops those that were asked to sleep, then
	// those that fall asleep during its walk. At its end the splitter can add new islands.
	union
	{
		s_havok_island_pointer_array islands;
		struct
		{
			c_havok_island_collision_detection **active_islands;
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
	s_havok_step_collision_input const *collision_input;
	char unknownd0[0xf4 - 0xd0];
	long pending_removal_count;
	char unknownf8[0x100 - 0xf8];
	long pending_constraint_removal_count;
	char unknown104[0x10c - 0x104];
	long pending_deactivation_count;
	char unknown110[0x114 - 0x110];
	c_havok_step_reference **pending_compactions;
	long pending_compaction_count;
	char unknown11c[0x12c - 0x11c];
	bool stepping;
	bool collision_pass_running;
	char unknown12e[0x140 - 0x12e];
	// The two passes share one step record through this union to match the original's code.
	union
	{
		s_havok_collision_step_state state;
		struct
		{
			s_havok_step_collision_input input;
			s_havok_step_timing description;
			char unknown158[0x170 - 0x158];
			s_havok_solver_timing terms;
		};
	};
	char unknown1a8[0x23c - 0x1a8];
	bool uses_separate_islands;
	bool can_deactivate_islands;

	void havok_world_detect_collisions(s_havok_step_timing const *description);
	void havok_world_integrate_islands(s_havok_step_timing const *description);
	void havok_world_split_disconnected_islands();
	void havok_world_split_island(c_havok_split_island *island);
	void havok_world_simulate_step(s_havok_step_timing const *timing);
};
CHECK_OFFSET(c_havok_world_stepper, islands, 0x8);
CHECK_OFFSET(c_havok_world_stepper, active_islands, 0x8);
CHECK_OFFSET(c_havok_world_stepper, island_count, 0xc);
CHECK_OFFSET(c_havok_world_stepper, pending_merge_count, 0x24);
CHECK_OFFSET(c_havok_world_stepper, stepping, 0x12c);
CHECK_OFFSET(c_havok_world_stepper, state, 0x140);
CHECK_OFFSET(c_havok_world_stepper, terms, 0x170);
CHECK_OFFSET(c_havok_world_stepper, uses_separate_islands, 0x23c);

#endif
