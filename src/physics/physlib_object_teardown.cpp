// Detaches physics components from game objects and updates the count of attached objects.
// This happens before a save or a load and before the physics world goes away.
// Begin with physlib_objects_detach_all at the end of the file.
#include "physlib_floating_point.h"
#include "physlib_world_step.h"
#include "base_definitions.h"
#include "globals.h"
#include "physlib_components.h"
#include "object_iterator.h"
#include <float.h>
#include "physlib_object_teardown.h"
#include "physlib_collision_listeners.h"
#include "physlib_memory_pools.h"
#include "physlib_island_recovery.h"
#include "physlib_component_insertion.h"
#include "game_physlib_world.h"
#include "record_pool.h"
#include "object_datum.h"
#include "object_lifecycle.h"

// @flags /O2 /arch:SSE /Gr

enum { k_physlib_teardown_pass_limit = 3 };
#define k_physlib_teardown_step_seconds 0.01f
#define k_physlib_teardown_inverse_step 100.0f

// The object found last and the cursor that finds the next one.
struct s_physlib_object_iterator
{
	s_object *current;
	s_object_table_cursor walk_state;
};

// Takes the object out of g_physlib_object_count, once.
PRIVATE __forceinline void physlib_object_uncount(long object_index)
{
	s_physlib_object *object = physlib_object_get(object_index);
	if (TEST_FIELD_BIT(object->is_counted_in_physlib_object_count))
	{
		object->is_counted_in_physlib_object_count = 0;
		(*g_physlib_object_count)--;
	}
}

// Frees the component and takes its owner out of the count.
PRIVATE __forceinline void physlib_component_destroy_and_uncount(long component_index)
{
	s_physlib_component *component = physlib_component_get(component_index);
	long owner_index = component->object_index;
	component->~s_physlib_component();
	record_pool_release(g_physlib_components, component_index);
	physlib_object_uncount(owner_index);
}

// Tries to detach all physics components before a save or a load and before the physics world goes away.
// Teardown drains queued references, discards pending merges and makes up to three passes over the
// objects while components remain. Components can remain after a pass because physlib_memory_relieve_pressure
// can restart the simulation, which attaches the objects again.
// The world takes one last 10 ms step even if the pool still has entries.
// @retail 0x1c2b10
void physlib_objects_detach_all()
{
	// The component listener holds the release queue. The world stepper holds pending island merges.
	physlib_release_queued_entities((s_physlib_entity_release_queue *)g_physlib_component_listener);
	physlib_memory_relieve_pressure();
	if (((c_physlib_world_stepper *)g_physics_simulation_world)->pending_merge_count > 0)
		((c_physlib_world_stepper *)g_physics_simulation_world)->pending_merge_count = 0;

	{
		long pass = 0;
		while (pass < k_physlib_teardown_pass_limit)
		{
			s_physlib_object_iterator walk;
			walk.walk_state.type_mask = NONE; // All bits are set, so every object type matches.
			walk.walk_state.object_index = NONE;
			walk.walk_state.signature = k_object_iterator_signature;
			walk.walk_state.flags = 0;
			walk.walk_state.index = 0;
			s_object_table_cursor *iterator = &walk.walk_state;
			while ((walk.current = object_advance_walk(iterator)) != NULL)
			{
				long handle = iterator->object_index;
				s_object_common_datum *datum = OBJECT_DATUM_AT(handle);
				// Removing an active body can leave islands (groups of interacting bodies) to recover.
				// physics_active belongs to a word. The original tests only its low byte.
				bool recover_islands = (bool)(((dword)datum->rigid_body_flags_low >> (long)_object_physics_active_bit) & 1);
				if (recover_islands)
					physlib_memory_relieve_pressure();
				// The original looks up the object again after the pressure check.
				s_physlib_object *object = physlib_object_get(handle);
				if (object->physlib_component_index != NONE)
				{
					physlib_component_destroy_and_uncount(object->physlib_component_index);
					object->physlib_component_index = NONE;
				}
				// The component's owner was handled above. The flag prevents counting the same removal twice.
				physlib_object_uncount(handle);
				if (recover_islands)
				{
					physlib_recover_pending_islands();
					physlib_memory_relieve_pressure();
				}
			}
			++pass;
			if (g_physlib_components && g_physlib_components->actual_count)
				continue;
			break;
		}
	}

	// The final step runs with floating-point exceptions masked.
	{
		s_physlib_step_timing timing;
		_control87(k_fpu_default_control, k_fpu_exception_mask);
		_mm_setcsr(_mm_getcsr() | k_sse_exception_mask);
		timing.delta_time = k_physlib_teardown_step_seconds;
		timing.inverse_delta_time = k_physlib_teardown_inverse_step;
		((c_physlib_world_stepper *)g_physics_simulation_world)->physlib_world_simulate_step(&timing);
		_mm_setcsr(_mm_getcsr() & k_sse_clear_exception_flags_mask);
	}
	_clearfp();
	_control87(k_fpu_default_control, k_fpu_all_control_mask);
}
