// @flags /O2 /Gr
// Starts and stops the physics simulation of a structure BSP: the world, its listeners, the pools of impacts
// and components, and the bodies of the level and of the objects.
#include "base_definitions.h"
#include "havok_bsp_references.h"
#include "globals.h"
#include "havok_components.h"
#include "game_state_module_callbacks.h"
#include <new>
#include <string.h>

#include "havok_bsp_lifecycle.h"
#include "havok_library_startup.h"
#include "havok_library_shutdown.h"
#include "game_havok_world.h"
#include "havok_memory_pools.h"
#include "havok_component_impact_list.h"
#include "impacts.h"
#include "havok_component_insertion.h"
#include "havok_collision_listeners.h"
#include "havok_world_creation.h"
#include "havok_object_teardown.h"
#include "havok_island_recovery.h"
#include "havok_entity_insertion.h"
#include "havok_constraint_entities.h"
#include "record_pool.h"

enum e_havok_memory_phase
{
	_havok_memory_phase_inactive = 0,
	_havok_memory_phase_startup = 1,
	_havok_memory_phase_runtime = 2
};

class c_havok_component_listener
{
public:
	c_havok_component_listener();
	virtual ~c_havok_component_listener();
	byte field_4[0x28 - 4];
};
struct s_havok_bsp_contact_event;

// The listener of the level's body. It acts only when a contact is added.
class c_havok_bsp_contact_listener
{
public:
	virtual void havok_bsp_on_contact(s_havok_bsp_contact_event *event);
	virtual void havok_bsp_on_contact_removed(void *event) {}
	virtual void havok_bsp_on_contacts_updated(void *event) {}
	virtual void unused_contact_callback(void *event) {}
};
int (__cdecl *g_havok_library_startup_callback)() = havok_library_start_up;
int (__cdecl *g_havok_library_shutdown_callback)() = havok_library_shut_down;
byte g_havok_memory_mode_locked;
extern long g_havok_save_load_depth;
struct s_impact_component_iterator
{
	s_havok_component *component;
	s_record_pool_iterator iterator;
};

// Creates the listeners, clears the impact and component pools, creates the world and adds the level and objects.
// Allocation starts in the startup buffer and switches to the runtime pools after world creation unless
// g_havok_memory_mode_locked is set.
// @retail 0x1c2690
void havok_start_structure_simulation()
{
	havok_memory_pools_initialize();
	g_havok_library_startup_callback();
	g_havok_save_load_depth = 0;
	g_havok_component_listener = (byte *)new c_havok_component_listener;
	g_havok_bsp_contact_listener = new c_havok_bsp_contact_listener;
	g_impacts->valid = true;
	record_pool_release_all(g_impacts);
	g_impact_arrays->valid = true;
	record_pool_release_all(g_impact_arrays);
	g_impact_lowest_sorted_position = NONE;
	g_havok_components->valid = true;
	record_pool_release_all(g_havok_components);
	g_havok_components_enabled = true;

	// Build the fixed body before creating the world that will receive it.
	havok_bsp_create_structure_shapes();
	havok_world_create();
	if (!g_havok_memory_mode_locked)
		g_havok_memory_phase = _havok_memory_phase_runtime;
	if (!g_havok_scratch_pool)
		havok_scratch_pool_initialize();

	havok_world_add_entity(g_havok_bsp_rigid_body, false);
	g_havok_bsp_rigid_body->havok_body_add_contact_listener((long)g_havok_bsp_contact_listener);
	havok_objects_rebuild();
	g_impact_component_iterator.iterator.data = g_havok_components;
	g_impact_component_iterator.iterator.index = NONE;
	g_impact_component_iterator.iterator.datum_index = NONE;
}

// Removes the object and level bodies, destroys the world and listeners, and shuts Havok down.
// While g_havok_cleanup_in_progress is set, havok_recover_pending_islands skips recovery.
// @retail 0x1c27a0
void havok_stop_structure_simulation()
{
	bool cleanup_was_in_progress = g_havok_cleanup_in_progress;
	if (!cleanup_was_in_progress)
		g_havok_cleanup_in_progress = true;
	havok_objects_detach_all();
	if (!g_havok_memory_mode_locked)
		g_havok_memory_phase = _havok_memory_phase_startup;

	((c_physics_body_island_view *)g_havok_bsp_rigid_body)->entity_observer_detach(
		(c_havok_entity_observer *)g_havok_bsp_contact_listener);
	--g_havok_world_entity_count;
	g_physics_simulation_world->entity_world_remove((hkEntity *)g_havok_bsp_rigid_body);
	havok_recover_pending_islands();
	havok_world_dispose();
	havok_bsp_release_references();
	g_havok_components_enabled = false;
	havok_components_dispose();
	g_impacts->valid = false;
	g_impact_arrays->valid = false;

	// Restore the inactive save/load depth (NONE). It is written this way to match the original's code.
	memset(&g_havok_save_load_depth, 0xff, sizeof(g_havok_save_load_depth));
	delete (c_havok_bsp_contact_listener *)g_havok_bsp_contact_listener;
	g_havok_bsp_contact_listener = NULL;
	if (g_havok_component_listener)
		delete (c_havok_component_listener *)g_havok_component_listener;
	g_havok_component_listener = NULL;
	g_havok_library_shutdown_callback();
	havok_memory_pools_dispose();
	g_havok_island_recovery_pending = false;
	if (!cleanup_was_in_progress)
		g_havok_cleanup_in_progress = false;
}
