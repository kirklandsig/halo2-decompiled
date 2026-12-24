// @flags /O2 /arch:SSE /Gr
/* Rates how well one point can be seen from another. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"

struct s_collision_test_result
{
 long field_0;
 real hit_fraction;
 point3f field_8;
 byte field_14[0x24 - 0x14];
 short hit_material_index;
 byte field_26[0x40 - 0x26];
 long blocking_object_index;
 byte field_44[0x5c - 0x44];
};
bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector,
 long ignore_object_index, long ignore_unit_index, s_collision_test_result *collision);
bool collision_trace_between_points(long flags, point3f const *point0, point3f const *point1, long ignore_object_index,
 long ignore_unit_index, s_collision_test_result *result);
bool structure_cluster_can_see_cluster(short row, short column);
real vector3f_normalize_get_length(vector3f *v);
real magnitude3d(vector3f const *v);
extern vector3f *g_real_math_down3d;

// Returns 0 for clear sight, 1 when probes disagree, or 4 when the clusters cannot see each other.
// Blocked lines shorter than 1 world unit give 4. On the rest, hits less than 1 unit from the
// source give 2, then hits less than 4 from the target give 3 in nearest-hit mode. Other hits give 4.
// @retail 0x1c8df0
short __stdcall ai_rate_line_of_sight(short source_cluster, point3f const *source, point3f const *target, short target_cluster,
 long ignore_object_index, long probe_mode, bool ignores_breakable_surfaces, bool ignores_vehicles, bool accepts_any_hit, long *blocker_index)
{
 short category;
 real clear_fraction;
 long blocking_index = NONE;
 if (blocker_index)
  *blocker_index = NONE;
 if (source_cluster != NONE && target_cluster != NONE && !(char)structure_cluster_can_see_cluster(source_cluster, target_cluster))
 {
  category = 4;
  clear_fraction = 0.0f;
 }
 else
 {
  s_collision_test_result collision;
  collision.hit_material_index = NONE;
  // accepts_any_hit stops at the first hit instead of finding the nearest one.
  long trace_flags = accepts_any_hit ? 0x15808c2f : 0x5808c2f;
  if (ignores_breakable_surfaces)
   trace_flags |= 0x8000000;
  if (ignores_vehicles)
   trace_flags &= ~0x20;
  bool is_center_clear;
  {
   vector3f direction;
   vector3d_from_points3d(source, target, &direction);
   if (!collision_trace_line(trace_flags, source, &direction, ignore_object_index, NONE, &collision))
    is_center_clear = true;
   else
   {
    is_center_clear = false;
    clear_fraction = collision.hit_fraction;
    blocking_index = collision.blocking_object_index;
   }
  }
  if ((short)probe_mode != 0)
  {
   vector3f side;
   side.i = source->y - target->y;
   side.j = target->x - source->x;
   side.k = 0.0f;
   if (vector3f_normalize_get_length(&side) == 0.0f)
    side = *g_real_math_forward3d;
   // Side probes stop at the first hit. Mode 1 offsets the source by 0.25 units to either side.
   trace_flags |= 0x10000000;
   bool hit;
   if ((short)probe_mode == 1)
   {
    point3f left_point;
    point3f right_point;
    real const spacing = 0.25f;
    left_point.x = source->x + side.i * spacing;
    left_point.y = source->y + side.j * spacing;
    left_point.z = source->z + side.k * spacing;
    right_point.x = source->x - side.i * spacing;
    right_point.y = source->y - side.j * spacing;
    right_point.z = source->z - side.k * spacing;
    if (is_center_clear)
    {
     hit = collision_trace_between_points(trace_flags, &left_point, target, ignore_object_index, NONE, &collision);
     if (!hit)
      hit = collision_trace_between_points(trace_flags, &right_point, target, ignore_object_index, NONE, &collision);
     if (hit)
     {
      blocking_index = collision.blocking_object_index;
      clear_fraction = collision.hit_fraction;
     }
    }
    else
    {
     hit = !collision_trace_between_points(trace_flags, &left_point, target, ignore_object_index, NONE, &collision);
     if (!hit)
      hit = !collision_trace_between_points(trace_flags, &right_point, target, ignore_object_index, NONE, &collision);
    }
   }
   else if (is_center_clear)
   {
    point3f left_point;
    point3f right_point;
    // Other nonzero modes trace back to the source from 0.1 units beside or below the target.
    point3f lower_point;
    left_point.x = target->x + side.i * 0.1f;
    left_point.y = target->y + side.j * 0.1f;
    left_point.z = target->z + side.k * 0.1f;
    right_point.x = target->x - side.i * 0.1f;
    right_point.y = target->y - side.j * 0.1f;
    right_point.z = target->z - side.k * 0.1f;
    lower_point.x = target->x + g_real_math_down3d->i * 0.1f;
    lower_point.y = target->y + g_real_math_down3d->j * 0.1f;
    lower_point.z = target->z + g_real_math_down3d->k * 0.1f;
    hit = collision_trace_between_points(trace_flags, &left_point, source, ignore_object_index, NONE, &collision);
    if (!hit)
     hit = collision_trace_between_points(trace_flags, &right_point, source, ignore_object_index, NONE, &collision);
    if (!hit)
     hit = collision_trace_between_points(trace_flags, &lower_point, source, ignore_object_index, NONE, &collision);
    if (hit)
    {
     blocking_index = collision.blocking_object_index;
     clear_fraction = collision.hit_fraction;
    }
   }
   else
    hit = false;
   if (hit)
   {
    category = 1;
    goto finish;
   }
  }
  if (is_center_clear)
   category = 0;
  else
  {
   vector3f offset;
   vector3d_from_points3d(source, target, &offset);
   real distance = magnitude3d(&offset);
   if (distance < 1.0f)
    category = 4;
   else if (distance * clear_fraction < 1.0f)
    category = 2;
   else if (!accepts_any_hit && (1.0f - clear_fraction) * distance < 4.0f)
    category = 3;
   else
    category = 4;
  }
 }
finish:
 // Only nearest-hit mode reports a blocker. The last saved hit fraction scales the original
 // line length, so the 4-unit test measures from the source for a reversed probe.
 if (blocker_index && !accepts_any_hit && category >= 1)
 {
  vector3f line;
  vector3d_from_points3d(source, target, &line);
  if ((1.0f - clear_fraction) * magnitude3d(&line) < 4.0f)
   *blocker_index = blocking_index;
 }
 return category;
}
