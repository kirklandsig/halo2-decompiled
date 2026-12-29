// @flags /O2 /arch:SSE /Gr
/* The game advances the physics world for one tick, then requests late updates for objects
   whose bodies may have moved. An island groups bodies that wake and sleep together.
   Cleanup can request deletion of an object from an active island with more than 24 pairs
   of dynamic bodies. */
#include "havok_floating_point.h"
#include "base_definitions.h"
#include "havok_tree_agent_reuse.h"
#include "globals.h"
#include "havok_components.h"
#include "havok_reference.h"
#include "breakable_surface_destruction.h"
#include <float.h>
#include "havok_world_step.h"
#include "havok_timing_buffer.h"
#include "havok_timing_label_store.h"
#include "havok_timing_buffer_rewind.h"
#include "havok_memory_pools.h"
#include "havok_island_recovery.h"
#include "game_havok_world.h"
#include "havok_collision_listeners.h"
#include "havok_component_insertion.h"
#include "port_differences.h"

// This view of c_havok_component_listener has its queue of bodies that fell asleep.
struct s_havok_step_body_queue
{
	byte listener_interfaces[8]; // One for bodies that wake or fall asleep and one for contacts.
	c_havok_reference_counted **retained_entities;
	long retained_entity_count;
	long retained_entity_capacity_and_flags; // The high bit marks storage that the list does not own.
	long last_released_index;
	byte is_collecting_deactivations;
};
// Saves the physics library's timing marks after each step. No code in the source sets it, so it stays null.
c_havok_timing_recorder *g_havok_timing_recorder;

/* Advances the physics world one tick, then requests an update after physics for each object with a body that
   is awake after the step or fell asleep during it. havok_entity_request_late_update passes the request on to the
   object's outermost parent and skips a component that has left the world. Does nothing without a world. */
// @retail 0x1c3d30
void havok_world_step()
{
	if (g_physics_simulation_world)
	{
		real seconds_per_tick = g_game_time_globals->seconds_per_tick;
		/* Each collision test searches shape trees again for overlapping children but can keep their
		   collision handlers. */
		havok_set_tree_agent_reuse(s_havok_tree_reuse_flag(false));
		((s_havok_step_body_queue *)g_havok_component_listener)->is_collecting_deactivations = true;
		/* The indirect read follows the write to the collection flag to match the original's code. */
		if (*(c_havok_timing_recorder *const *)&g_havok_timing_recorder)
		{
			/* Let the physics library write this step's timing marks from the start of their buffer.
			   A mark pairs a label with a time stamp. An unchanged byte size preserves old marks in memory.
			   Clearing always rewinds the cursor. */
			havok_timing_buffer_set_size(k_havok_timing_buffer_bytes);
			havok_timing_buffer_clear();
		}
		s_havok_step_timing timing;
		timing.delta_time = seconds_per_tick;
		timing.inverse_delta_time = 1.0f / seconds_per_tick;
		havok_memory_relieve_pressure();
		/* The simulation masks floating-point exceptions and clears their flags after the step. */
		_control87(k_fpu_default_control, k_fpu_exception_mask);
		_mm_setcsr(_mm_getcsr() | k_sse_exception_mask);
		((c_havok_world_stepper *)g_physics_simulation_world)->havok_world_simulate_step(&timing);
		_mm_setcsr(_mm_getcsr() & k_sse_clear_exception_flags_mask);
		_clearfp();
		_control87(k_fpu_default_control, k_fpu_all_control_mask);

		/* Clean up after the step. Recovery fixes client copies in place and requests deletion of other objects
		   on flagged islands. Collision detection and island merges flag islands for recovery when overflow memory
		   use changes. Overflow memory is what physics borrows when its own pool runs short.
		   The second call trims active islands with too many pairs of dynamic bodies. The third can remove objects
		   or rebuild the simulation if memory pressure is high. */
		havok_recover_pending_islands();
		havok_trim_crowded_islands();
		havok_memory_relieve_pressure();
		if (g_havok_timing_recorder)
			g_havok_timing_recorder->havok_timing_save_marks();

		/* The walk covers bodies still active before the queue supplies those that fell asleep. */
		s_havok_step_body_queue *queue = (s_havok_step_body_queue *)g_havok_component_listener;
		queue->is_collecting_deactivations = false;
		s_havok_island_entity_iterator walk;
		walk.world = (s_havok_world_islands *)g_physics_simulation_world;
		walk.mode = _havok_island_walk_active;
		walk.visiting_inactive_islands = false;
		walk.island_index = NONE;
		walk.body_index = NONE;
		walk.unused_walk_flag = true;
		++g_havok_entity_iteration_depth;
		while (havok_island_entity_iterator_next(&walk))
		{
			havok_entity_request_late_update(!walk.visiting_inactive_islands
				? walk.world->active_islands[walk.island_index]->entities[walk.body_index]
				: walk.world->inactive_islands[walk.island_index]->entities[walk.body_index]);
		}
		--g_havok_entity_iteration_depth;

		/* A body that fell asleep and is awake again lies on an active island, which the walk above covered.
		   A body with no island counts as asleep. Cleanup can have removed the component of a queued body.
		   Only the port tests for that and skips the body. */
		while (queue->last_released_index + 1 < queue->retained_entity_count)
		{
			++queue->last_released_index;
			c_havok_reference_counted *body = queue->retained_entities[queue->last_released_index];
			// The queue may hold the last reference to the body. The console releases it before
			// checking whether the body is still simulating. The port keeps the body alive
			// through that check and any late update request.
			PORT_ONLY(++body->reference_count;)
			havok_reference_remove(body);
			if (!((hkRigidBody *)body)->body_is_simulating().m_bool)
				havok_entity_request_late_update((hkEntity *)body);
			PORT_ONLY(havok_reference_remove(body);)
			queue = (s_havok_step_body_queue *)g_havok_component_listener;
		}
		havok_release_queued_entities((s_havok_entity_release_queue *)queue);
	}
}
