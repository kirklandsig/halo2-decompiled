#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "game_state_module_callbacks.h"
#include <new>
#include <string.h>
// @flags /O2 /Gr

class c_havok_component_listener
{
public:
 c_havok_component_listener();
 virtual ~c_havok_component_listener();
 byte field_4[0x28 - 4];
};
struct s_havok_bsp_contact_event;
class c_havok_bsp_contact_listener
{
public:
 virtual void havok_bsp_on_contact(s_havok_bsp_contact_event *arg_0);
 virtual void havok_bsp_on_contact_removed(void *arg_0) {}
 virtual void havok_bsp_on_contacts_updated(void *arg_0) {}
 virtual void function_a9ef0(void *arg_0) {}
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

// Creates the world and listeners, resets the impact pools and adds the BSP and object bodies.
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

// Removes object and BSP bodies, releases the physics world and listeners and shuts down Havok.
// @retail 0x1c27a0
void havok_stop_structure_simulation()
{
 bool local_0 = g_havok_cleanup_in_progress;
 if (!local_0)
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
 memset(&g_havok_save_load_depth, 0xff, sizeof(g_havok_save_load_depth));
 delete (c_havok_bsp_contact_listener *)g_havok_bsp_contact_listener;
 g_havok_bsp_contact_listener = NULL;
 if (g_havok_component_listener)
  delete (c_havok_component_listener *)g_havok_component_listener;
 g_havok_component_listener = NULL;
 g_havok_library_shutdown_callback();
 havok_memory_pools_dispose();
 g_havok_island_recovery_pending = false;
 if (!local_0)
  g_havok_cleanup_in_progress = false;
}
