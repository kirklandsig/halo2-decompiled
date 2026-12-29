// @flags /O2 /GL-
// A physics step finds contacts and advances the bodies in active islands, groups of bodies
// that wake and sleep together. Start with physlib_world_detect_collisions and physlib_world_integrate_islands,
// the two passes of a step. The world normally defers removals while it visits the islands.
// A contact manager briefly unlocks the world to remove a constraint when its last point goes.
// physlib_world_flush_entity_removals carries out queued removals of entities, objects such as rigid bodies.
// Both passes record timing marks. The first letter of a label, as in "LtSimulate", is a command: start, end
// or next part. physlib_timer_marks.h explains the labels.
#include "physlib_components.h"
#include "physlib_world_step.h"
#include "physlib_island_step.h"
#include "physlib_constraint_entities.h"
#include "physlib_island_membership.h"
#include "physlib_timer_marks.h"
#include "physlib_reference.h"
#include "physlib_world_post_collision.h"
#include "physlib_island_step_events.h"
#include "physlib_world_post_simulation.h"
#include "game_subsystem_callbacks.h"
#include "physlib_constraint_manager.h"

// c_physlib_world_stepper, c_physlib_game_world, c_physlib_island_merger, c_physlib_world_constraint_removal_view and
// the world types of the event headers are all one object, the physics world. Each declares the part that one group of
// functions uses.

// Any object with a virtual destructor, here a queued entity.
class c_physlib_queued_entity_disposer
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

// Processes queued entity removals and releases each request's reference, even if the entity
// has already left its island. The world must be unlocked or removals keep requeuing themselves.
// @retail 0x30fc30
void c_physlib_game_world::physlib_world_flush_entity_removals()
{
	for (long i = 0; i < pending_removals.size; i++)
	{
		c_physlib_entity_view *entity = pending_removals.data[i];
		if (entity->island != 0)
		{
			entity_world_remove(entity);
		}
		entity = pending_removals.data[i];
		entity->reference_count--;
		if (entity->reference_count == 0)
		{
			if (physlib_object_is_cache_resident((long)entity))
			{
				entity->reference_count = 1;
			}
			else
			{
				// Slot 0 runs the deleting destructor without a null check to match the original's code.
				((c_physlib_queued_entity_disposer *)entity)->destroy(k_physlib_destroy_free_storage_flag);
			}
		}
	}
	pending_removals.size = 0;
}

// The world retains each entity whose lists need compaction until the end of the step.
class c_physlib_step_reference
{
public:
	virtual void destroy(unsigned int flags) = 0;

	unsigned short size_and_flags;
	unsigned short reference_count;
};

// Finds the contacts in each active island, after filling in the step input that integration uses too.
// The world's island listeners receive each island and the step timing once its contacts are known.
// The world processes pending merges and removals before it sends the final post-collision event.
// @retail 0x30fcb0
void c_physlib_world_stepper::physlib_world_detect_collisions(s_physlib_step_timing const *timing)
{
	physlib_timer_try_append("LtSimulate");
	{
		// Copy the current query settings and calculate the times for one solver iteration and the full step.
		// s_physlib_solver_timing::set_from does the same calculations. It reverses the factors in
		// the last three products.
		state.step_timing = *timing;
		s_physlib_step_collision_input &query_settings = state;
		query_settings = *collision_input;
		s_physlib_collision_step_times &solver_timing = state.solver_timing;
		solver_timing.substep_time = timing->delta_time * solver_timing.iteration_time_fraction;
		solver_timing.inverse_substep_time = timing->inverse_delta_time * solver_timing.solver_iteration_count;
		s_physlib_solver_step_times &step_times = solver_timing.step_times;
		step_times.substep_time = solver_timing.substep_time;
		step_times.inverse_substep_time = solver_timing.inverse_substep_time;
		step_times.full_step_time = solver_timing.substep_time * solver_timing.solver_iteration_count;
		step_times.inverse_full_step_time = solver_timing.inverse_substep_time * solver_timing.iteration_time_fraction;
	}
	stepping = true;
	if (pending_merge_count > 0)
	{
		((c_physlib_island_merger *)this)->physlib_world_flush_island_merges();
	}
	collision_pass_running = true;

	// Listeners receive each island before the next island runs.
	for (int i = 0; i < island_count; i++)
	{
		active_islands[i]->physlib_island_detect_collisions(broadphase, &input);
		if (post_collision_listener_count != 0)
		{
			physlib_timer_try_append("TtIslandPostCollideCb");
			// The callback runs with collision detection paused, but the world stays locked.
			collision_pass_running = false;
			physlib_island_notify_post_collision((s_physlib_island_event_world *)this, active_islands[i],
				(void *)timing);
			collision_pass_running = true;
			physlib_timer_try_append("Et");
		}
	}

	// Unlocking lets the queued removals run immediately.
	collision_pass_running = false;
	stepping = false;
	if (pending_merge_count > 0)
	{
		((c_physlib_island_merger *)this)->physlib_world_flush_island_merges();
	}
	if (pending_removal_count != 0)
	{
		((c_physlib_game_world *)this)->physlib_world_flush_entity_removals();
	}
	if (pending_constraint_removal_count != 0)
	{
		((c_physlib_world_constraint_removal_view *)this)->physlib_world_flush_constraint_removals();
	}
	// This last check includes merge requests made during removal.
	if (pending_merge_count > 0)
	{
		((c_physlib_island_merger *)this)->physlib_world_flush_island_merges();
	}
	physlib_timer_try_append("StPostCollideCB");
	physlib_world_notify_post_collision((s_physlib_post_collision_world *)this, timing);
	physlib_timer_try_append("lt");
}

// Advances each active island or puts it to sleep. Queued deactivations take effect before
// the walk. Island listeners run in either case, and world listeners run after the world
// processes removals and releases the queued references.
// @retail 0x30fef0
void c_physlib_world_stepper::physlib_world_integrate_islands(s_physlib_step_timing const *timing)
{
	physlib_timer_try_append("LtSimulate");
	step_timing = *timing;
	solver_timing.set_from(timing);
	callback_empty(); // The original calls this empty function here.
	if (pending_merge_count > 0)
	{
		((c_physlib_island_merger *)this)->physlib_world_flush_island_merges();
	}
	if (pending_deactivation_count != 0)
	{
		((c_physlib_game_world *)this)->physlib_world_flush_deactivation_requests();
	}
	pending_deactivation_count = 0;
	stepping = true;
	// When an island sleeps, the last active island takes its slot. In reverse order it has already run.
	for (int i = island_count - 1; i >= 0; i--)
	{
		c_physlib_island_collision_detection *island = active_islands[i];
		if (!(can_deactivate_islands &&
			((c_physlib_island_deactivation_timers *)island)->physlib_island_can_deactivate(&timing->delta_time).value))
		{
			// The step record starts at input. The island skips the collision input and uses the timing.
			// If it has constraints, it also passes the solver parameters and constraint input to the solver.
			((c_physlib_island_integrator *)island)->physlib_island_integrate((s_physlib_island_step_input *)&input);
			// Until this island's next sweep, other islands queue new pairs for it.
			((c_physlib_body_group *)island)->can_add_pairs_directly = false;
		}
		else
		{
			((c_physlib_game_world *)this)->physlib_world_deactivate_island((c_physlib_body_group *)island);
		}
		if (post_integration_listener_count != 0)
		{
			physlib_timer_try_append("TtPostIntegrateCb");
			physlib_island_notify_post_integration((s_physlib_island_event_world *)this, island, (void *)timing);
			physlib_timer_try_append("Et");
		}
	}
	if (uses_separate_islands)
	{
		// Changes to the links between bodies can leave several independent groups in one island.
		physlib_world_split_disconnected_islands();
	}
	stepping = false;
	if (pending_removal_count != 0)
	{
		((c_physlib_game_world *)this)->physlib_world_flush_entity_removals();
	}
	if (pending_constraint_removal_count != 0)
	{
		((c_physlib_world_constraint_removal_view *)this)->physlib_world_flush_constraint_removals();
	}

	// Close gaps in each entity's listener, constraint and action lists before releasing its queued reference.
	for (long k = 0; k < pending_compaction_count; k++)
	{
		((c_physlib_entity_list_compactor *)pending_compactions[k])->physlib_entity_compact_reference_lists();
		c_physlib_step_reference *object = pending_compactions[k];
		object->reference_count--;
		if (object->reference_count == 0)
		{
			if (physlib_object_is_cache_resident((long)object))
			{
				object->reference_count = 1;
			}
			else
			{
				object->destroy(k_physlib_destroy_free_storage_flag);
			}
		}
	}
	pending_compaction_count = 0;
	physlib_timer_try_append("lt");
	physlib_timer_try_append("TtPostSimulateCb");
	physlib_world_notify_post_simulation((s_physlib_post_simulation_world *)this, timing);
	physlib_timer_try_append("Et");
}
