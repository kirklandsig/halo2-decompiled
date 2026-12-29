// @flags /O2 /Gr
// Starts and stops physics for one level section (structure BSP). The simulation owns the
// world, its listeners, the impact and component pools and the bodies of the level and objects.
#include "base_definitions.h"
#include "physlib_bsp_references.h"
#include "globals.h"
#include "physlib_components.h"
#include "game_state_module_callbacks.h"
#include <new>
#include <string.h>

#include "physlib_bsp_lifecycle.h"
#include "physlib_startup.h"
#include "physlib_shutdown.h"
#include "game_physlib_world.h"
#include "physlib_memory_pools.h"
#include "physlib_component_impact_list.h"
#include "impacts.h"
#include "physlib_component_insertion.h"
#include "physlib_collision_listeners.h"
#include "physlib_component_listener.h"
#include "physlib_world_creation.h"
#include "physlib_object_teardown.h"
#include "physlib_island_recovery.h"
#include "physlib_entity_insertion.h"
#include "physlib_constraint_entities.h"
#include "record_pool.h"

// Shutdown deletes c_physlib_component_listener through its first virtual slot to match the original's code.
class c_physlib_component_listener_deletion_view
{
public:
	virtual ~c_physlib_component_listener_deletion_view();
	byte listener_storage[sizeof(c_physlib_component_listener) - sizeof(void *)];
};

CHECK_SIZE(c_physlib_component_listener_deletion_view, sizeof(c_physlib_component_listener));

int (__cdecl *g_physlib_startup_callback)() = physlib_start_up;
int (__cdecl *g_physlib_shutdown_callback)() = physlib_shut_down;
byte g_physlib_memory_mode_locked;
extern long g_physlib_save_load_depth;

// Creates the listeners, clears the impact and component pools, creates the world and adds the level and objects.
// Allocation starts in the startup buffer and switches to the runtime pools after world creation unless
// g_physlib_memory_mode_locked is set.
// @retail 0x1c2690
void physlib_start_structure_simulation()
{
	physlib_memory_pools_initialize();
	g_physlib_startup_callback();
	g_physlib_save_load_depth = 0;
	g_physlib_component_listener = (byte *)new c_physlib_component_listener;
	g_physlib_bsp_contact_listener = new c_physlib_bsp_contact_listener;
	g_impacts->valid = true;
	record_pool_release_all(g_impacts);
	g_impact_arrays->valid = true;
	record_pool_release_all(g_impact_arrays);
	g_impact_lowest_sorted_position = NONE;
	g_physlib_components->valid = true;
	record_pool_release_all(g_physlib_components);
	g_physlib_components_enabled = true;

	// Build the fixed body before creating the world that will receive it.
	physlib_bsp_create_structure_shapes();
	physlib_world_create();
	if (!g_physlib_memory_mode_locked)
		g_physlib_memory_phase = _physlib_memory_phase_runtime;
	if (!g_physlib_scratch_pool)
		physlib_scratch_pool_initialize();

	physlib_world_add_entity(g_physlib_bsp_rigid_body, false);
	g_physlib_bsp_rigid_body->physlib_body_add_contact_listener((long)g_physlib_bsp_contact_listener);
	physlib_objects_rebuild();
	g_impact_component_iterator.iterator.data = g_physlib_components;
	g_impact_component_iterator.iterator.index = NONE;
	g_impact_component_iterator.iterator.datum_index = NONE;
}

// Removes the object and level bodies, destroys the world and listeners, and shuts the physics library down. While
// g_physlib_cleanup_in_progress is set, physlib_recover_pending_islands skips recovery.
// @retail 0x1c27a0
void physlib_stop_structure_simulation()
{
	bool cleanup_was_in_progress = g_physlib_cleanup_in_progress;
	if (!cleanup_was_in_progress)
		g_physlib_cleanup_in_progress = true;
	physlib_objects_detach_all();
	if (!g_physlib_memory_mode_locked)
		g_physlib_memory_phase = _physlib_memory_phase_startup;

	((c_physics_body_island_view *)g_physlib_bsp_rigid_body)->entity_observer_detach(
		(c_physlib_entity_observer *)g_physlib_bsp_contact_listener);
	--g_physlib_world_entity_count;
	g_physics_simulation_world->entity_world_remove((c_physlib_entity_view *)g_physlib_bsp_rigid_body);
	physlib_recover_pending_islands();
	physlib_world_dispose();
	physlib_bsp_release_references();
	g_physlib_components_enabled = false;
	physlib_components_dispose();
	g_impacts->valid = false;
	g_impact_arrays->valid = false;

	// Restore the inactive save/load depth (NONE). It is written this way to match the original's code.
	memset(&g_physlib_save_load_depth, 0xff, sizeof(g_physlib_save_load_depth));
	delete (c_physlib_bsp_contact_listener *)g_physlib_bsp_contact_listener;
	g_physlib_bsp_contact_listener = NULL;
	if (g_physlib_component_listener)
		delete (c_physlib_component_listener_deletion_view *)g_physlib_component_listener;
	g_physlib_component_listener = NULL;
	g_physlib_shutdown_callback();
	physlib_memory_pools_dispose();
	g_physlib_island_recovery_pending = false;
	if (!cleanup_was_in_progress)
		g_physlib_cleanup_in_progress = false;
}
