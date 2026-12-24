#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
// @flags /O2 /arch:SSE /Gr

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



// Rates the probe from the source point to the target: 0 clear, 1 clear beside the line, 2 to 4 graded by where
// the blocking hit lies. Parameter order (source cell, source, target, target cell, ...): with the two points ahead of the
// target cell this body adds the centre as a memory operand in both x rows as retail does, and every caller's
// argument setup stays retail's.
// @retail 0x1c8df0
short __stdcall ai_rate_line_of_sight(short arg_2, point3f const *arg_1, point3f const *arg_4, short arg_3,
 long arg_0, long arg_5, bool arg_6, bool arg_7, bool arg_8, long *arg_9)
{
 short category;
 real local_1;
 long local_2 = NONE;
 if (arg_9)
  *arg_9 = NONE;
 if (arg_2 != NONE && arg_3 != NONE && !(char)structure_cluster_can_see_cluster(arg_2, arg_3))
 {
  category = 4;
  local_1 = 0.0f;
 }
 else
 {
  s_collision_test_result local_6;
  local_6.hit_material_index = NONE;
  long local_4 = arg_8 ? 0x15808c2f : 0x5808c2f;
  if (arg_6)
   local_4 |= 0x8000000;
  if (arg_7)
   local_4 &= ~0x20;
  bool local_7;
  {
   vector3f local_5;
   vector3d_from_points3d(arg_1, arg_4, &local_5);
   if (!collision_trace_line(local_4, arg_1, &local_5, arg_0, NONE, &local_6))
    local_7 = true;
   else
   {
    local_7 = false;
    local_1 = local_6.hit_fraction;
    local_2 = local_6.blocking_object_index;
   }
  }
  if ((short)arg_5 != 0)
  {
   vector3f local_8;
   local_8.i = arg_1->y - arg_4->y;
   local_8.j = arg_4->x - arg_1->x;
   local_8.k = 0.0f;
   if (vector3f_normalize_get_length(&local_8) == 0.0f)
    local_8 = *g_real_math_forward3d;
   local_4 |= 0x10000000;
   bool hit;
   if ((short)arg_5 == 1)
   {
    point3f local_9;
    point3f local_10;
    real const spacing = 0.25f;
    local_9.x = arg_1->x + local_8.i * spacing;
    local_9.y = arg_1->y + local_8.j * spacing;
    local_9.z = arg_1->z + local_8.k * spacing;
    local_10.x = arg_1->x - local_8.i * spacing;
    local_10.y = arg_1->y - local_8.j * spacing;
    local_10.z = arg_1->z - local_8.k * spacing;
    if (local_7)
    {
     hit = collision_trace_between_points(local_4, &local_9, arg_4, arg_0, NONE, &local_6);
     if (!hit)
      hit = collision_trace_between_points(local_4, &local_10, arg_4, arg_0, NONE, &local_6);
     if (hit)
     {
      local_2 = local_6.blocking_object_index;
      local_1 = local_6.hit_fraction;
     }
    }
    else
    {
     hit = !collision_trace_between_points(local_4, &local_9, arg_4, arg_0, NONE, &local_6);
     if (!hit)
      hit = !collision_trace_between_points(local_4, &local_10, arg_4, arg_0, NONE, &local_6);
    }
   }
   else if (local_7)
   {
    point3f local_9;
    point3f local_10;
    point3f local_11;
    local_9.x = arg_4->x + local_8.i * 0.1f;
    local_9.y = arg_4->y + local_8.j * 0.1f;
    local_9.z = arg_4->z + local_8.k * 0.1f;
    local_10.x = arg_4->x - local_8.i * 0.1f;
    local_10.y = arg_4->y - local_8.j * 0.1f;
    local_10.z = arg_4->z - local_8.k * 0.1f;
    local_11.x = arg_4->x + g_real_math_down3d->i * 0.1f;
    local_11.y = arg_4->y + g_real_math_down3d->j * 0.1f;
    local_11.z = arg_4->z + g_real_math_down3d->k * 0.1f;
    hit = collision_trace_between_points(local_4, &local_9, arg_1, arg_0, NONE, &local_6);
    if (!hit)
     hit = collision_trace_between_points(local_4, &local_10, arg_1, arg_0, NONE, &local_6);
    if (!hit)
     hit = collision_trace_between_points(local_4, &local_11, arg_1, arg_0, NONE, &local_6);
    if (hit)
    {
     local_2 = local_6.blocking_object_index;
     local_1 = local_6.hit_fraction;
    }
   }
   else
    hit = false;
   if (hit)
   {
    category = 1;
    goto local_14;
   }
  }
  if (local_7)
   category = 0;
  else
  {
   vector3f local_13;
   vector3d_from_points3d(arg_1, arg_4, &local_13);
   real local_12 = magnitude3d(&local_13);
   if (local_12 < 1.0f)
    category = 4;
   else if (local_12 * local_1 < 1.0f)
    category = 2;
   else if (!arg_8 && (1.0f - local_1) * local_12 < 4.0f)
    category = 3;
   else
    category = 4;
  }
 }
local_14:
 if (arg_9 && !arg_8 && category >= 1)
 {
  vector3f local_15;
  vector3d_from_points3d(arg_1, arg_4, &local_15);
  if ((1.0f - local_1) * magnitude3d(&local_15) < 4.0f)
   *arg_9 = local_2;
 }
 return category;
}
