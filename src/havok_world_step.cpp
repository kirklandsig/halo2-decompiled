#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "havok_reference.h"
#include "breakable_surface_destruction.h"
#include <float.h>
// @flags /O2 /arch:SSE /Gr

void __cdecl havok_timing_buffer_set_size(long arg_0);
void __cdecl havok_timing_buffer_clear();
class c_havok_timing_recorder
{
public:
 void havok_timing_save_marks();
};
void havok_memory_relieve_pressure();
void havok_recover_pending_islands();
void havok_trim_crowded_islands();
void havok_entity_request_late_update(hkEntity const *entity);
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
struct s_havok_entity_release_queue;
void havok_release_queued_entities(s_havok_entity_release_queue *references);
struct s_havok_island_entities
{
 byte unknown00[0x3c];
 hkEntity **entities;
 long count;
};
struct s_havok_world_islands
{
 byte unknown00[8];
 s_havok_island_entities **first;
 long first_count;
 long unknown10;
 s_havok_island_entities **second;
 long second_count;
};
struct s_havok_island_entity_iterator
{
 byte unknown00;
 bool second;
 byte unknown02[2];
 long group;
 long index;
 s_havok_world_islands *groups;
 long mode;
};
bool havok_island_entity_iterator_next(s_havok_island_entity_iterator *iterator);
struct s_havok_step_body_queue
{
 byte field_0[8];
 c_havok_reference_counted **retained_entities;
 long retained_entity_count;
 long field_10;
 long last_released_index;
 byte is_collecting_deactivations;
};
extern hkWorld *g_physics_simulation_world;
extern byte *g_havok_component_listener;
extern short g_havok_entity_iteration_depth;
c_havok_timing_recorder *g_havok_timing_recorder;

/* steps the Havok world for this tick, then runs the post-step pass over every entity the
   island iterator yields and releases the bodies queued during the step */
// @retail 0x1c3d30
void havok_world_step()
{
 if (g_physics_simulation_world)
 {
  real local_0 = g_game_time_globals->rate;
  havok_set_tree_agent_reuse(s_havok_tree_reuse_flag(false));
  ((s_havok_step_body_queue *)g_havok_component_listener)->is_collecting_deactivations = true;
  /* read through a pointer: retail stores field_18 before this load */
  if (*(c_havok_timing_recorder *const *)&g_havok_timing_recorder)
  {
   havok_timing_buffer_set_size(2000000);
   havok_timing_buffer_clear();
  }
  s_havok_step_timing local_1;
  local_1.delta_time = local_0;
  local_1.inverse_delta_time = 1.0f / local_0;
  havok_memory_relieve_pressure();
  _control87(0x9001f, 0x8001f);
  _mm_setcsr(_mm_getcsr() | 0x1f80);
  ((c_havok_world_stepper *)g_physics_simulation_world)->havok_world_simulate_step(&local_1);
  _mm_setcsr(_mm_getcsr() & 0xffffffc0);
  _clearfp();
  _control87(0x9001f, 0xfffff);
  havok_recover_pending_islands();
  havok_trim_crowded_islands();
  havok_memory_relieve_pressure();
  if (g_havok_timing_recorder)
   g_havok_timing_recorder->havok_timing_save_marks();
  s_havok_step_body_queue *local_2 = (s_havok_step_body_queue *)g_havok_component_listener;
  local_2->is_collecting_deactivations = false;
  s_havok_island_entity_iterator local_3;
  local_3.groups = (s_havok_world_islands *)g_physics_simulation_world;
  local_3.mode = 0;
  local_3.second = false;
  local_3.group = NONE;
  local_3.index = NONE;
  local_3.unknown00 = true;
  ++g_havok_entity_iteration_depth;
  while (havok_island_entity_iterator_next(&local_3))
  {
   havok_entity_request_late_update(!local_3.second ? local_3.groups->first[local_3.group]->entities[local_3.index]
    : local_3.groups->second[local_3.group]->entities[local_3.index]);
  }
  --g_havok_entity_iteration_depth;
  while (local_2->last_released_index + 1 < local_2->retained_entity_count)
  {
   ++local_2->last_released_index;
   c_havok_reference_counted *local_6 = local_2->retained_entities[local_2->last_released_index];
   havok_reference_remove(local_6);
   if (!((hkRigidBody *)local_6)->body_is_simulating().m_bool)
    havok_entity_request_late_update((hkEntity *)local_6);
   local_2 = (s_havok_step_body_queue *)g_havok_component_listener;
  }
  havok_release_queued_entities((s_havok_entity_release_queue *)local_2);
 }
}
