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
int (__cdecl *g_461df0)() = havok_library_start_up;
int (__cdecl *g_461df4)() = havok_library_shut_down;
byte g_510c58;
extern long g_47f04c;
extern long g_47f050;
extern bool g_47f05b;
extern long g_479890;
extern s_record_pool *g_51ebfc;
extern s_record_pool *g_51ec00;
extern long g_502138;
struct s_impact_component_iterator
{
 s_havok_component *component;
 s_record_pool_iterator iterator;
};
extern s_impact_component_iterator g_5021bc;
extern byte *g_51eca8;
extern void *g_51ecac;
extern s_havok_body_observer_list *g_47f048;
extern hkWorld *g_51e9a4;
extern bool g_55e4fc;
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
 g_461df0();
 g_47f04c = 0;
 g_51eca8 = (byte *)new c_havok_component_listener;
 g_51ecac = new c_havok_bsp_contact_listener;
 g_51ebfc->valid = true;
 record_pool_release_all(g_51ebfc);
 g_51ec00->valid = true;
 record_pool_release_all(g_51ec00);
 g_502138 = NONE;
 g_51e9b8->valid = true;
 record_pool_release_all(g_51e9b8);
 g_47f058 = true;
 havok_bsp_create_structure_shapes();
 havok_world_create();
 if (!g_510c58)
  g_479890 = 2;
 if (!g_47989c)
  havok_scratch_pool_initialize();
 havok_world_add_entity(g_47f048, 0);
 g_47f048->havok_body_add_contact_listener((long)g_51ecac);
 havok_objects_rebuild();
 g_5021bc.iterator.data = g_51e9b8;
 g_5021bc.iterator.index = NONE;
 g_5021bc.iterator.datum_index = NONE;
}

// Removes object and BSP bodies, releases the physics world and listeners and shuts down Havok.
// @retail 0x1c27a0
void havok_stop_structure_simulation()
{
 bool local_0 = g_47f05b;
 if (!local_0)
  g_47f05b = true;
 havok_objects_detach_all();
 if (!g_510c58)
  g_479890 = 1;
 ((c_physics_body_island_view *)g_47f048)->entity_observer_detach((c_havok_entity_observer *)g_51ecac);
 --g_47f050;
 g_51e9a4->entity_world_remove((hkEntity *)g_47f048);
 havok_recover_pending_islands();
 havok_world_dispose();
 havok_bsp_release_references();
 g_47f058 = false;
 havok_components_dispose();
 g_51ebfc->valid = false;
 g_51ec00->valid = false;
 memset(&g_47f04c, 0xff, sizeof(g_47f04c));
 delete (c_havok_bsp_contact_listener *)g_51ecac;
 g_51ecac = NULL;
 if (g_51eca8)
  delete (c_havok_component_listener *)g_51eca8;
 g_51eca8 = NULL;
 g_461df4();
 havok_memory_pools_dispose();
 g_55e4fc = false;
 if (!local_0)
  g_47f05b = false;
}
