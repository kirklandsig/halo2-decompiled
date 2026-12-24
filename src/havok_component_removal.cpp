#include "base_definitions.h"
#include "havok_components.h"
#include "globals.h"
// @flags /O2 /Gr

class c_havok_component_removal_view
{
public:
 hkBool havok_world_remove_constraint(void *arg_0);
 void havok_body_remove_activation_listener(void *arg_0);
};
class c_contact_query_world
{
public:
 void *add(void *volume);
 void remove(void *volume);
};
struct s_havok_overlap_object_header
{
 short field_0;
 byte field_2;
 byte field_3;
 long field_4;
 byte *field_8;
};
struct s_havok_phantom_overlap
{
 char field_0;
 byte field_1[3];
 long field_4;
};
struct s_havok_component_impact_list
{
 byte field_0[2];
 short field_2;
 long field_4;
 byte field_8[0x40 - 8];
};
extern hkWorld *g_physics_simulation_world;
extern byte *g_havok_component_listener;
extern long g_havok_world_entity_count;
extern s_record_pool *g_impact_arrays;
/* impact_delete stays declared ahead of havok_recover_pending_islands: link-time code generation walks callees in this
   order, and 0x1c4040, 0x146bf0 and 0x1c51c0 match only with it (see 0x1c4040's comment) */
void impact_delete(long impact_index);
void havok_recover_pending_islands();
void __stdcall object_set_physics_at_rest(long object_index, bool disable);

PRIVATE __forceinline byte *havok_object_get_if_valid(long arg_0)
{
 byte *local_0 = NULL;
 if (arg_0 != NONE)
 {
  long local_1 = arg_0 & 0xffff;
  if (local_1 < g_object_headers->high_water_index)
  {
   s_havok_overlap_object_header *local_2 = (s_havok_overlap_object_header *)(g_object_headers->data + local_1 * g_object_headers->size);
   if (local_2->field_0 && local_2->field_0 == arg_0 >> 16 && (1 << local_2->field_3))
    local_0 = local_2->field_8;
  }
 }
 return local_0;
}

// Removes constraints, bodies and query volumes from the world and clears overlaps, contacts and impacts.
// @retail 0x1d1260
void havok_component_remove_from_world(s_havok_component *arg_0)
{
 for (long local_0 = 0; local_0 < arg_0->unknown7c.size; ++local_0)
  ((c_havok_component_removal_view *)g_physics_simulation_world)->havok_world_remove_constraint(arg_0->unknown7c.data[local_0].contact);
 for (long local_1 = 0; local_1 < arg_0->rigid_bodies.size; ++local_1)
 {
  hkRigidBody *local_2 = arg_0->rigid_bodies.data[local_1].rigid_body;
  ((c_havok_component_removal_view *)local_2)->havok_body_remove_activation_listener(g_havok_component_listener);
  if ((arg_0->unknown04 & 1) && !local_2->m_fixed && local_2->m_motion->kind_code() != 6)
   ((c_physics_body_island_view *)local_2)->entity_observer_detach((c_havok_entity_observer *)(g_havok_component_listener ? g_havok_component_listener + 4 : NULL));
  --g_havok_world_entity_count;
  g_physics_simulation_world->entity_world_remove((hkEntity *)local_2);
  havok_recover_pending_islands();
 }
 if (arg_0->unknown94)
 {
  byte *local_3 = ((s_havok_overlap_object_header *)g_object_headers->data)[arg_0->object_index & 0xffff].field_8;
  byte *local_4 = (byte *)g_tag_instances[*(long *)local_3 & 0xffff].data;
  local_4 = (byte *)g_tag_instances[*(long *)(local_4 + 0x38) & 0xffff].data;
  local_4 = (byte *)g_tag_instances[*(long *)(local_4 + 0x24) & 0xffff].data;
  for (long local_5 = arg_0->unknown94->size - 1; local_5 >= 0; --local_5)
  {
   s_havok_phantom_overlap *local_6 = &((s_havok_phantom_overlap *)arg_0->unknown94->data)[local_5];
   byte *local_7 = *(byte **)(local_4 + 0x44);
   short local_8 = *(short *)(local_7 + local_6->field_0 * 0xc + 8);
   byte *local_9 = *(byte **)(local_4 + 0x2c) + local_8 * 0x68;
   if (havok_object_get_if_valid(local_6->field_4))
   {
    object_set_physics_at_rest(local_6->field_4, false);
    if (*(dword *)local_9 & 0x1000000)
    {
     s_havok_overlap_object_header *local_10 = &((s_havok_overlap_object_header *)g_object_headers->data)[local_6->field_4 & 0xffff];
     if ((1 << local_10->field_3) & 1)
     {
      byte *local_11 = local_10->field_8;
      if (*(byte *)(local_11 + 0x3dc) == 1 && *(long *)(local_11 + 0x3e4) == arg_0->object_index)
       *(long *)(local_11 + 0x3e4) = NONE;
     }
    }
   }
  }
  arg_0->unknown94->size = 0;
 }
 if (arg_0->unknown04 & 1)
 {
  while ((arg_0->unknown20 == NONE ? 0 : ((s_havok_component_impact_list *)g_impact_arrays->data)[arg_0->unknown20 & 0xffff].field_2) != 0)
   impact_delete(((s_havok_component_impact_list *)g_impact_arrays->data)[arg_0->unknown20 & 0xffff].field_4);
  if (!(arg_0->unknown88.capacity_and_flags & 0x80000000))
   g_havok_memory_allocator->allocate((long)arg_0->unknown88.data, (arg_0->unknown88.capacity_and_flags & 0x7fffffff) * 0x48, 0x12);
  arg_0->unknown88.data = NULL;
  arg_0->unknown88.size = 0;
  arg_0->unknown88.capacity_and_flags = 0x80000000;
 }
 if (arg_0->rigid_body)
  ((c_contact_query_world *)g_physics_simulation_world)->remove(arg_0->rigid_body);
 if (arg_0->unknown9c)
  ((c_contact_query_world *)g_physics_simulation_world)->remove((void *)arg_0->unknown9c);
 arg_0->flag5 = false;
}
