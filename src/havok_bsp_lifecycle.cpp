// @flags /O2 /Gr
// Starts and stops the physics simulation of a structure BSP: the world, its listeners, the pools of impacts
// and components, and the bodies of the level and of the objects.
#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "game_state_module_callbacks.h"
#include <new>
#include <string.h>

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
 virtual void function_a9ef0(void *event) {}
};
int __cdecl havok_library_start_up();
int __cdecl havok_library_shut_down();
int (__cdecl *g_havok_library_startup_callback)() = havok_library_start_up;
int (__cdecl *g_havok_library_shutdown_callback)() = havok_library_shut_down;
byte g_havok_memory_mode_locked;
extern long g_havok_save_load_depth;
extern long g_havok_world_entity_count;
extern bool g_havok_cleanup_in_progress;
extern long g_havok_memory_phase;
extern s_record_pool *g_impacts;
extern s_record_pool *g_impact_arrays;
extern long g_impact_lowest_sorted_position;
struct s_impact_component_iterator
{
 s_havok_component *component;
 s_record_pool_iterator iterator;
};
extern s_impact_component_iterator g_impact_component_iterator;
extern byte *g_havok_component_listener;
extern void *g_havok_bsp_contact_listener;
extern s_havok_body_observer_list *g_havok_bsp_rigid_body;
extern hkWorld *g_physics_simulation_world;
extern bool g_havok_island_recovery_pending;
void havok_memory_pools_initialize();
void havok_memory_pools_dispose();
void havok_scratch_pool_initialize();
void havok_world_create();
void havok_objects_detach_all();
void havok_world_dispose();
void havok_recover_pending_islands();
void havok_components_dispose();

// Creates the listeners and the world, empties the pools of impacts and components, and adds the body of the
// level and those of the objects. Until the world exists, Havok's memory comes from the start-up buffer
// (g_havok_memory_phase 1), after that from the main pools (2).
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
 havok_bsp_create_structure_shapes();
 havok_world_create();
 if (!g_havok_memory_mode_locked)
  g_havok_memory_phase = 2;
 if (!g_havok_scratch_pool)
  havok_scratch_pool_initialize();
 havok_world_add_entity(g_havok_bsp_rigid_body, 0);
 g_havok_bsp_rigid_body->havok_body_add_contact_listener((long)g_havok_bsp_contact_listener);
 havok_objects_rebuild();
 g_impact_component_iterator.iterator.data = g_havok_components;
 g_impact_component_iterator.iterator.index = NONE;
 g_impact_component_iterator.iterator.datum_index = NONE;
}

// Removes the bodies of the objects and of the level, destroys the world and the listeners and shuts Havok
// down. g_havok_cleanup_in_progress is set meanwhile, so that nothing else starts to free physics memory. For
// the same reason havok_recover_pending_islands does nothing when it is called here.
// @retail 0x1c27a0
void havok_stop_structure_simulation()
{
 bool cleanup_was_in_progress = g_havok_cleanup_in_progress;
 if (!cleanup_was_in_progress)
  g_havok_cleanup_in_progress = true;
 havok_objects_detach_all();
 if (!g_havok_memory_mode_locked)
  g_havok_memory_phase = 1;
 ((c_physics_body_island_view *)g_havok_bsp_rigid_body)->entity_observer_detach((c_havok_entity_observer *)g_havok_bsp_contact_listener);
 --g_havok_world_entity_count;
 g_physics_simulation_world->entity_world_remove((hkEntity *)g_havok_bsp_rigid_body);
 havok_recover_pending_islands();
 havok_world_dispose();
 havok_bsp_release_references();
 g_havok_components_enabled = false;
 havok_components_dispose();
 g_impacts->valid = false;
 g_impact_arrays->valid = false;
 // This sets the depth to NONE. It is written this way to match the original's code.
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
