// @flags /O2 /arch:SSE /Gr
/* The game advances the physics world for one tick, then requests late updates for objects
   whose bodies may have moved. */
#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "havok_reference.h"
#include "breakable_surface_destruction.h"
#include <float.h>

void __cdecl havok_timing_buffer_set_size(long size);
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
 void havok_world_simulate_step(s_havok_step_timing const *timing);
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

/* The component listener queues bodies that fall asleep during the step. The game requests a
   late update for each one still asleep because the walk through active islands skips it. */
// @retail 0x1c3d30
void havok_world_step()
{
 if (g_physics_simulation_world)
 {
  real seconds_per_tick = g_game_time_globals->rate;
  havok_set_tree_agent_reuse(s_havok_tree_reuse_flag(false));
  ((s_havok_step_body_queue *)g_havok_component_listener)->is_collecting_deactivations = true;
  /* The indirect read follows the write to the collection flag to match the original's code. */
  if (*(c_havok_timing_recorder *const *)&g_havok_timing_recorder)
  {
   havok_timing_buffer_set_size(2000000);
   havok_timing_buffer_clear();
  }
  s_havok_step_timing timing;
  timing.delta_time = seconds_per_tick;
  timing.inverse_delta_time = 1.0f / seconds_per_tick;
  havok_memory_relieve_pressure();
  /* The simulation masks floating-point exceptions and clears their flags after the step. */
  _control87(0x9001f, 0x8001f);
  _mm_setcsr(_mm_getcsr() | 0x1f80);
  ((c_havok_world_stepper *)g_physics_simulation_world)->havok_world_simulate_step(&timing);
  _mm_setcsr(_mm_getcsr() & 0xffffffc0);
  _clearfp();
  _control87(0x9001f, 0xfffff);
  havok_recover_pending_islands();
  havok_trim_crowded_islands();
  havok_memory_relieve_pressure();
  if (g_havok_timing_recorder)
   g_havok_timing_recorder->havok_timing_save_marks();
  s_havok_step_body_queue *queue = (s_havok_step_body_queue *)g_havok_component_listener;
  queue->is_collecting_deactivations = false;
  s_havok_island_entity_iterator walk;
  walk.groups = (s_havok_world_islands *)g_physics_simulation_world;
  /* Mode 0 visits only active islands. */
  walk.mode = 0;
  walk.second = false;
  walk.group = NONE;
  walk.index = NONE;
  walk.unknown00 = true;
  ++g_havok_entity_iteration_depth;
  while (havok_island_entity_iterator_next(&walk))
  {
   havok_entity_request_late_update(!walk.second ? walk.groups->first[walk.group]->entities[walk.index]
    : walk.groups->second[walk.group]->entities[walk.index]);
  }
  --g_havok_entity_iteration_depth;
  while (queue->last_released_index + 1 < queue->retained_entity_count)
  {
   ++queue->last_released_index;
   c_havok_reference_counted *body = queue->retained_entities[queue->last_released_index];
   havok_reference_remove(body);
   if (!((hkRigidBody *)body)->body_is_simulating().m_bool)
    havok_entity_request_late_update((hkEntity *)body);
   queue = (s_havok_step_body_queue *)g_havok_component_listener;
  }
  havok_release_queued_entities((s_havok_entity_release_queue *)queue);
 }
}
