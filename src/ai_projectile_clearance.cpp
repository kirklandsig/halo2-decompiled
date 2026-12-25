// @flags /O2 /arch:SSE /Gr
// Tells the ai whether a grenade it wants to throw would fly freely to its target.
#include "collision_flags.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "ai_projectile_clearance.h"
#include "ai.h"
#include "collision_queries.h"
#include "quaternion_and_segment_math.h"
#if GAME_BUILD
#include "campaign_players.h"
#endif

struct s_collision_test_result
{
 long field_0;
 real field_4;
 point3f field_8;
 byte field_14[0x24 - 0x14];
 short hit_material_index;
 byte field_26[0x40 - 0x26];
 long field_40;
 byte field_44[0x5c - 0x44];
};

// Where a projectile is after the given time. gravity is added to the height, so it is negative for a fall.
PRIVATE __forceinline void ai_projectile_predict_position(point3f const *origin, vector3f const *velocity,
 real elapsed_time, real gravity, point3f *predicted_position)
{
 real arc = 0.0f;
 for (long component = 0; component < 3; ++component)
 {
  if (component == 2)
  {
   // Written this way to match the original's code.
   arc = ((elapsed_time - 0.0f) * (elapsed_time - 0.0f)) * gravity * 0.5f;
  }
  predicted_position->n[component] = velocity->n[component] * elapsed_time + origin->n[component];
 }
 predicted_position->z = arc + predicted_position->z;
}

// Tests the first 90 percent of flight time in steps of up to 0.2 seconds. The collision trace skips
// ignored_object_index and optionally vehicles. Each segment must also clear up to 32 friendly biped
// capsules, even when the trace ignores their objects.
// @retail 0x1c9290
bool ai_projectile_path_is_clear(long actor_index, point3f const *origin, vector3f const *velocity,
 real flight_time, real gravity, long ignored_object_index, bool ignore_vehicles)
{
#if GAME_BUILD // the players are put behind the 32, also where these are full
 s_ai_capsule_view capsules[32 + MAXIMUM_CAMPAIGN_PLAYERS];
#else
 s_ai_capsule_view capsules[32];
#endif
 short capsule_count = ai_collect_friendly_fire_capsules(actor_index, 32, capsules);
 long trace_flags = k_collision_ai_sight_any_hit_mask;
 if (ignore_vehicles)
  trace_flags = k_collision_ai_sight_any_hit_without_vehicles_mask;
 flight_time *= 0.9f;
 point3f position = *origin;
 vector3f current_velocity = *velocity;
 real step_start_time = 0.0f;
 real step_end_time = flight_time < 0.2f ? flight_time : 0.2f;
 bool is_clear;
 do
 {
  s_collision_test_result collision;
  collision.hit_material_index = NONE;
  point3f next_position;
  ai_projectile_predict_position(&position, &current_velocity, step_end_time - step_start_time, gravity, &next_position);
  vector3f trace_vector;
  vector3d_from_points3d(&position, &next_position, &trace_vector);
  is_clear = !collision_trace_line(trace_flags, &position, &trace_vector, ignored_object_index, NONE, &collision);
  if (!is_clear)
   break;
  vector3f step_vector;
  vector3d_from_points3d(&position, &next_position, &step_vector);
  for (short capsule_index = 0; capsule_index < capsule_count; ++capsule_index)
   if ((char)segments_are_within_radius(&position, &step_vector, &capsules[capsule_index].center,
       (vector3f *)&capsules[capsule_index].axis_x, capsules[capsule_index].radius))
    return false;
  current_velocity.k += (step_end_time - step_start_time) * gravity;
  position = next_position;
  step_start_time = step_end_time;
  step_end_time += 0.2f;
  if (step_end_time > flight_time)
   step_end_time = flight_time;
 } while (flight_time > step_start_time);
 return is_clear;
}
