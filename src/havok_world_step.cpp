// @flags /O2 /arch:SSE /Gr
/* The game advances the physics world for one tick, then requests late updates for objects
   whose bodies may have moved. Cleanup can request deletion of objects in crowded islands. */
#include "havok_floating_point.h"
#include "havok_step_timing.h"
#include "base_definitions.h"
#include "havok_tree_agent_reuse.h"
#include "globals.h"
#include "havok_components.h"
#include "havok_reference.h"
#include "breakable_surface_destruction.h"
#include <float.h>
#include "havok_world_step.h"
#include "havok_timing_buffer.h"
#include "havok_timing_buffer_rewind.h"
#include "havok_memory_pools.h"
#include "havok_island_recovery.h"
#include "game_havok_world.h"
#include "havok_collision_listeners.h"
#include "havok_component_insertion.h"

class c_havok_timing_recorder
{
public:
 void havok_timing_save_marks();
};
class c_havok_world_stepper
{
public:
 void havok_world_simulate_step(s_havok_step_timing const *timing);
};
struct s_havok_island_entities
{
 byte unknown00[0x3c];
 hkEntity **entities;
 long count;
};
struct s_havok_world_islands
{
 byte unknown00[8];
 s_havok_island_entities **active_islands;
 long active_island_count;
 long unknown10;
 s_havok_island_entities **inactive_islands;
 long inactive_island_count;
};
struct s_havok_island_entity_iterator
{
 byte unknown00;
 bool visiting_inactive_islands;
 byte unknown02[2];
 long group;
 long index;
 s_havok_world_islands *groups;
 long mode;
};
struct s_havok_step_body_queue
{
 byte field_0[8];
 c_havok_reference_counted **retained_entities;
 long retained_entity_count;
 long field_10;
 long last_released_index;
 byte is_collecting_deactivations;
};
c_havok_timing_recorder *g_havok_timing_recorder;

/* The component listener queues bodies that fall asleep during the step. The game requests a
   late update for each one still asleep whose component remains in the world. */
// @retail 0x1c3d30
void havok_world_step()
{
 if (g_physics_simulation_world)
 {
  real seconds_per_tick = g_game_time_globals->seconds_per_tick;
  havok_set_tree_agent_reuse(s_havok_tree_reuse_flag(false));
  ((s_havok_step_body_queue *)g_havok_component_listener)->is_collecting_deactivations = true;
  /* The indirect read follows the write to the collection flag to match the original's code. */
  if (*(c_havok_timing_recorder *const *)&g_havok_timing_recorder)
  {
   /* The size is in bytes. An unchanged size leaves the previous marks in the buffer. */
   havok_timing_buffer_set_size(k_havok_timing_buffer_bytes);
   havok_timing_buffer_clear();
  }
  s_havok_step_timing timing;
  timing.delta_time = seconds_per_tick;
  timing.inverse_delta_time = 1.0f / seconds_per_tick;
  havok_memory_relieve_pressure();
  /* The simulation masks floating-point exceptions and clears their flags after the step. */
  _control87(k_fpu_default_control, k_fpu_exception_mask);
  _mm_setcsr(_mm_getcsr() | k_sse_exception_mask);
  ((c_havok_world_stepper *)g_physics_simulation_world)->havok_world_simulate_step(&timing);
  _mm_setcsr(_mm_getcsr() & k_sse_clear_exception_flags_mask);
  _clearfp();
  _control87(k_fpu_default_control, k_fpu_all_control_mask);

  /* Collision detection and island merges flag islands for recovery when overflow memory use changes. */
  havok_recover_pending_islands();
  havok_trim_crowded_islands();
  havok_memory_relieve_pressure();
  if (g_havok_timing_recorder)
   g_havok_timing_recorder->havok_timing_save_marks();

  s_havok_step_body_queue *queue = (s_havok_step_body_queue *)g_havok_component_listener;
  queue->is_collecting_deactivations = false;
  s_havok_island_entity_iterator walk;
  walk.groups = (s_havok_world_islands *)g_physics_simulation_world;
  walk.mode = _havok_island_walk_active;
  walk.visiting_inactive_islands = false;
  walk.group = NONE;
  walk.index = NONE;
  walk.unknown00 = true;
  ++g_havok_entity_iteration_depth;
  while (havok_island_entity_iterator_next(&walk))
  {
   havok_entity_request_late_update(!walk.visiting_inactive_islands
    ? walk.groups->active_islands[walk.group]->entities[walk.index]
    : walk.groups->inactive_islands[walk.group]->entities[walk.index]);
  }
  --g_havok_entity_iteration_depth;

  /* A queued body that woke again was covered by the active walk. A body with no island counts as asleep. */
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
