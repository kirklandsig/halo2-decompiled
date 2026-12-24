#include "base_definitions.h"
#include "havok_components.h"
// @flags /O2 /arch:SSE /Gr

extern long g_havok_world_entity_count;
extern hkWorld *g_physics_simulation_world;
/* havok_recover_pending_islands stays declared ahead of havok_enforce_entity_limit: link-time code generation walks callees in this
   order, and havok_evict_object, havok_memory_relieve_pressure and havok_enforce_entity_limit match only with
   it (see havok_evict_object's comment) */
void havok_recover_pending_islands();
void havok_enforce_entity_limit(long arg_0);

// Makes room if necessary, inserts the entity into the world and optionally activates it.
// @retail 0x1c39c0
void __stdcall havok_world_add_entity(void *arg_0, bool arg_1)
{
 void *const *local_0 = &arg_0;
 if (g_havok_world_entity_count >= 0x352)
  havok_enforce_entity_limit(havok_entity_property_get((hkEntity *)*local_0, 0x2001));
 ++g_havok_world_entity_count;
 g_physics_simulation_world->entity_world_insert((hkEntity *)*local_0);
 if ((byte)arg_1 && ((c_physics_body_island_view *)*local_0)->m_motion->m_type == 1)
  ((c_physics_body_island_view *)*local_0)->activate();
 havok_recover_pending_islands();
}
