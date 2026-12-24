#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "object_iterator.h"
#include <float.h>
// @flags /O2 /arch:SSE /Gr

struct s_havok_entity_release_queue;
void havok_release_queued_entities(s_havok_entity_release_queue *references);
void havok_memory_relieve_pressure();
void havok_recover_pending_islands();
extern byte *g_havok_component_listener;
extern hkWorld *g_physics_simulation_world;
extern long *g_havok_object_count;
struct s_havok_pending_pairs_view
{
 byte field_0[0x24];
 long pending_merge_count;
};
struct s_havok_object_activity_view
{
 byte field_0[0xb4];
 long field_b4;
 byte field_b8[8];
 byte world_state_bits;
};
struct s_havok_object_iterator
{
 s_object *current;
 s_object_table_cursor walk_state;
};
struct s_havok_step_timing
{
 real delta_time;
 real inverse_delta_time;
};
class c_havok_world_stepper
{
public:
 void havok_world_simulate_step(s_havok_step_timing const *arg_0);
};

PRIVATE __forceinline void havok_object_uncount(long object_index)
{
 s_havok_object *object = havok_object_get(object_index);
 if (TEST_FIELD_BIT(object->havok_flag))
 {
  object->havok_flag = 0;
  (*g_havok_object_count)--;
 }
}

PRIVATE __forceinline void havok_component_destroy_and_uncount(long arg_0)
{
 s_havok_component *local_0 = havok_component_get(arg_0);
 long local_1 = local_0->object_index;
 local_0->~s_havok_component();
 record_pool_release(g_havok_components, arg_0);
 havok_object_uncount(local_1);
}

// Releases queued references, clears pending pairs, removes object components and steps the world.
// @retail 0x1c2b10
void havok_objects_detach_all()
{
 havok_release_queued_entities((s_havok_entity_release_queue *)g_havok_component_listener);
 havok_memory_relieve_pressure();
 if (((s_havok_pending_pairs_view *)g_physics_simulation_world)->pending_merge_count > 0)
  ((s_havok_pending_pairs_view *)g_physics_simulation_world)->pending_merge_count = 0;
 {
  long local_0 = 0;
  while (local_0 < 3)
  {
   s_havok_object_iterator local_1;
   local_1.walk_state.type_mask = NONE;
   local_1.walk_state.object_index = NONE;
   local_1.walk_state.signature = 0x86868686;
   local_1.walk_state.flags = 0;
   local_1.walk_state.index = 0;
   s_object_table_cursor *iterator = &local_1.walk_state;
   while ((local_1.current = object_advance_walk(iterator)) != NULL)
   {
    long local_2 = iterator->object_index;
    s_havok_object_activity_view *local_3 = (s_havok_object_activity_view *)havok_object_get(local_2);
    bool local_4 = (bool)(((dword)local_3->world_state_bits >> 6) & 1);
    if (local_4)
     havok_memory_relieve_pressure();
    s_havok_object *local_5 = havok_object_get(local_2);
    if (local_5->havok_component_index != NONE)
    {
     havok_component_destroy_and_uncount(local_5->havok_component_index);
     local_5->havok_component_index = NONE;
    }
    havok_object_uncount(local_2);
    if (local_4)
    {
     havok_recover_pending_islands();
     havok_memory_relieve_pressure();
    }
   }
   ++local_0;
   if (g_havok_components && g_havok_components->actual_count)
    continue;
   break;
  }
 }
 {
  s_havok_step_timing local_7;
  _control87(0x9001f, 0x8001f);
  _mm_setcsr(_mm_getcsr() | 0x1f80);
  local_7.delta_time = 0.01f;
  local_7.inverse_delta_time = 100.0f;
  ((c_havok_world_stepper *)g_physics_simulation_world)->havok_world_simulate_step(&local_7);
  _mm_setcsr(_mm_getcsr() & 0xffffffc0);
 }
 _clearfp();
 _control87(0x9001f, 0xfffff);
}
