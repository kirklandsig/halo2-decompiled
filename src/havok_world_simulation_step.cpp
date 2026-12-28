// @flags /O2 /GL-
// A physics step finds contacts and advances the bodies in active islands, groups of bodies
// that wake and sleep together. The world defers removals while it visits the islands and records
// timing marks for both passes and their callbacks. havok_timer_marks.h explains their labels.
#include "havok_components.h"
#include "havok_world_step.h"
#include "havok_island_step.h"
#include "havok_constraint_entities.h"
#include "havok_island_membership.h"
#include "havok_timer_marks.h"
#include "havok_reference.h"
#include "havok_world_post_collision.h"
#include "havok_island_step_events.h"
#include "havok_world_post_simulation.h"
#include "game_subsystem_callbacks.h"
#include "havok_constraint_manager.h"

// c_havok_world_stepper, hkWorld, c_havok_island_merger, c_havok_world_constraint_removal_view and the world types
// of the event headers are all one object, the physics world. Each declares the part that one group of functions uses.

class c_havok_queued_entity_disposer
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

// Processes queued entity removals and releases each request's reference, even if the entity
// has already left its island. The world must be unlocked or removals keep requeuing themselves.
// @retail 0x30fc30
void hkWorld::havok_world_flush_entity_removals()
{
	for (long i = 0; i < pending_removals.size; i++)
	{
		hkEntity *entity = pending_removals.data[i];
		if (entity->island != 0)
		{
			entity_world_remove(entity);
		}
		entity = pending_removals.data[i];
		entity->reference_count--;
		if (entity->reference_count == 0)
		{
			if (havok_object_is_cache_resident((long)entity))
			{
				entity->reference_count = 1;
			}
			else
			{
				// Slot 0 runs the deleting destructor without a null check to match the original's code.
				((c_havok_queued_entity_disposer *)entity)->destroy(k_havok_island_destructor_free_flag);
			}
		}
	}
	pending_removals.size = 0;
}

// The world retains each entity whose lists need compaction until the end of the step.
class c_havok_step_reference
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
void c_havok_world_stepper::havok_world_detect_collisions(s_havok_step_timing const *description_)
{
	havok_timer_try_append("LtSimulate");
	{
		// Copy the current query settings and calculate the times for one solver iteration and the full step.
		state.description = *description_;
		s_havok_step_collision_input &base = state;
		base = *collision_input;
		s_havok_collision_step_times &terms = state.terms;
		terms.scaled_delta = description_->delta_time * terms.iteration_time_fraction;
		terms.inverse_substep_time = description_->inverse_delta_time * terms.solver_iteration_count;
		s_havok_solver_step_times &step_times = terms.step_times;
		step_times.substep_time = terms.scaled_delta;
		step_times.inverse_substep_time = terms.inverse_substep_time;
		step_times.full_step_time = terms.scaled_delta * terms.solver_iteration_count;
		step_times.inverse_full_step_time = terms.inverse_substep_time * terms.iteration_time_fraction;
	}
	stepping = true;
	if (pending_merge_count > 0)
	{
		((c_havok_island_merger *)this)->havok_world_flush_island_merges();
	}
	collision_pass_running = true;

	// Listeners receive each island before the next island runs.
	for (int i = 0; i < island_count; i++)
	{
		active_islands[i]->havok_island_detect_collisions(broadphase, &input);
		if (post_collision_listener_count != 0)
		{
			havok_timer_try_append("TtIslandPostCollideCb");
			// The callback runs with collision detection paused, but the world stays locked.
			collision_pass_running = false;
			havok_island_notify_post_collision((s_havok_island_event_world *)this, active_islands[i], (void *)description_);
			collision_pass_running = true;
			havok_timer_try_append("Et");
		}
	}

	// Unlocking lets the queued removals run immediately.
	collision_pass_running = false;
	stepping = false;
	if (pending_merge_count > 0)
	{
		((c_havok_island_merger *)this)->havok_world_flush_island_merges();
	}
	if (pending_removal_count != 0)
	{
		((hkWorld *)this)->havok_world_flush_entity_removals();
	}
	if (pending_constraint_removal_count != 0)
	{
		((c_havok_world_constraint_removal_view *)this)->havok_world_flush_constraint_removals();
	}
	// This last check includes merge requests made during removal.
	if (pending_merge_count > 0)
	{
		((c_havok_island_merger *)this)->havok_world_flush_island_merges();
	}
	havok_timer_try_append("StPostCollideCB");
	havok_world_notify_post_collision((s_havok_post_collision_world *)this, (void *)description_);
	havok_timer_try_append("lt");
}

// Advances each active island or puts it to sleep. Queued deactivations take effect before
// the walk. Island listeners run in either case, and world listeners run after the world
// processes removals and releases the queued references.
// @retail 0x30fef0
void c_havok_world_stepper::havok_world_integrate_islands(s_havok_step_timing const *description_)
{
	havok_timer_try_append("LtSimulate");
	description = *description_;
	terms.scale_by(description_);
	callback_empty();
	if (pending_merge_count > 0)
	{
		((c_havok_island_merger *)this)->havok_world_flush_island_merges();
	}
	if (pending_deactivation_count != 0)
	{
		((hkWorld *)this)->havok_world_flush_deactivation_requests();
	}
	pending_deactivation_count = 0;
	stepping = true;
	// When an island sleeps, the last active island takes its slot. In reverse order it has already run.
	for (int i = island_count - 1; i >= 0; i--)
	{
		c_havok_island_collision_detection *island = active_islands[i];
		if (!(can_deactivate_islands &&
			((c_havok_island_deactivation_timers *)island)->havok_island_can_deactivate(&description_->delta_time).value))
		{
			((c_havok_island_integrator *)island)->havok_island_integrate((s_havok_island_step_input *)&input);
			// Until this island's next sweep, other islands queue new pairs for it.
			((c_havok_body_group *)island)->can_add_pairs_directly = false;
		}
		else
		{
			((hkWorld *)this)->havok_world_deactivate_island((c_havok_body_group *)island);
		}
		if (post_integration_listener_count != 0)
		{
			havok_timer_try_append("TtPostIntegrateCb");
			havok_island_notify_post_integration((s_havok_island_event_world *)this, island, (void *)description_);
			havok_timer_try_append("Et");
		}
	}
	if (uses_separate_islands)
	{
		// Changes to the links between bodies can leave several independent groups in one island.
		havok_world_split_disconnected_islands();
	}
	stepping = false;
	if (pending_removal_count != 0)
	{
		((hkWorld *)this)->havok_world_flush_entity_removals();
	}
	if (pending_constraint_removal_count != 0)
	{
		((c_havok_world_constraint_removal_view *)this)->havok_world_flush_constraint_removals();
	}

	// Close gaps in each entity's listener, constraint and action lists before releasing its queued reference.
	for (long k = 0; k < pending_compaction_count; k++)
	{
		((c_havok_entity_list_compactor *)pending_compactions[k])->havok_entity_compact_reference_lists();
		c_havok_step_reference *object = pending_compactions[k];
		object->reference_count--;
		if (object->reference_count == 0)
		{
			if (havok_object_is_cache_resident((long)object))
			{
				object->reference_count = 1;
			}
			else
			{
				object->destroy(k_havok_island_destructor_free_flag);
			}
		}
	}
	pending_compaction_count = 0;
	havok_timer_try_append("lt");
	havok_timer_try_append("TtPostSimulateCb");
	havok_world_notify_post_simulation((s_havok_post_simulation_world *)this, (s_havok_post_simulation_event *)description_);
	havok_timer_try_append("Et");
}
