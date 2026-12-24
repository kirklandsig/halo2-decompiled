#include "base_definitions.h"
#include "real_math_types.h"
// @flags /O2 /arch:SSE /Gr

struct s_ai_capsule_view
{
 byte active;
 byte unknown01[3];
 point3f center;
 real axis_x;
 real value14;
 real height;
 long value1c;
 long object_index;
 real radius;
};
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
short __stdcall ai_collect_friendly_fire_capsules(long actor_index, short maximum_count, s_ai_capsule_view *capsules);
bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector,
 long ignore_object_index, long ignore_unit_index, s_collision_test_result *collision);
long segments_are_within_radius(point3f const *a, vector3f const *u, point3f const *b, vector3f const *v, real radius);

PRIVATE __forceinline void ai_projectile_predict_position(point3f const *arg_0, vector3f const *arg_1,
 real arg_2, real arg_3, point3f *arg_4)
{
 real arc = 0.0f;
 for (long component = 0; component < 3; ++component)
 {
  if (component == 2)
  {
   // both factors of the square are the same step
   arc = ((arg_2 - 0.0f) * (arg_2 - 0.0f)) * arg_3 * 0.5f;
  }
  arg_4->n[component] = arg_1->n[component] * arg_2 + arg_0->n[component];
 }
 arg_4->z = arc + arg_4->z;
}

// Checks the first 90 percent of flight for collisions with the world or nearby unit capsules.
// @retail 0x1c9290
bool ai_projectile_path_is_clear(long arg_0, point3f const *arg_1, vector3f const *arg_2,
 real arg_3, real arg_4, long arg_5, bool arg_6)
{
 s_ai_capsule_view local_0[32];
 short local_1 = ai_collect_friendly_fire_capsules(arg_0, 32, local_0);
 long local_2 = 0x15808c2f;
 if (arg_6)
  local_2 = 0x15808c0f;
 arg_3 *= 0.9f;
 point3f local_3 = *arg_1;
 vector3f local_4 = *arg_2;
 real local_6 = 0.0f;
 real local_5 = arg_3 < 0.2f ? arg_3 : 0.2f;
 bool local_7;
 do
 {
  s_collision_test_result local_11;
  local_11.hit_material_index = NONE;
  point3f local_9;
  ai_projectile_predict_position(&local_3, &local_4, local_5 - local_6, arg_4, &local_9);
  vector3f local_10;
  vector3d_from_points3d(&local_3, &local_9, &local_10);
  local_7 = !collision_trace_line(local_2, &local_3, &local_10, arg_5, NONE, &local_11);
  if (!local_7)
   break;
  vector3f local_13;
  vector3d_from_points3d(&local_3, &local_9, &local_13);
  for (short local_12 = 0; local_12 < local_1; ++local_12)
   if ((char)segments_are_within_radius(&local_3, &local_13, &local_0[local_12].center,
       (vector3f *)&local_0[local_12].axis_x, local_0[local_12].radius))
    return false;
  local_4.k += (local_5 - local_6) * arg_4;
  local_3 = local_9;
  local_6 = local_5;
  local_5 += 0.2f;
  if (local_5 > arg_3)
   local_5 = arg_3;
 } while (arg_3 > local_6);
 return local_7;
}
