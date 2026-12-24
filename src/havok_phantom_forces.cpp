#include "object_tag_definitions.h"
#include "base_definitions.h"
#include "havok_components.h"
#include "physics_globals.h"
#include "object_markers.h"
#include "matrix_products.h"
#include <math.h>
#include "vector_products.h"
#include "normalize3d.h"
#include "vector2f_products.h"
#include "vector2f_normalize.h"
// @flags /O2 /arch:SSE /Gr
#define MIN(a, b) ((a) > (b) ? (b) : (a))

struct s_object;
s_object *object_try_get(long arg_0, dword arg_1);
word *biped_mark_external_force(long arg_0);
void creature_mark_pushed(long arg_0);
transform4x3f *object_compute_world_transform(long arg_0, transform4x3f *arg_1);
real vector3f_normalize_get_length(vector3f *arg_0);
real magnitude3d(vector3f const *arg_0);
bool __stdcall vector3f_limit_length(vector3f *arg_0, real arg_1);
quaternionf *quaternion_from_matrix3x3(matrix3x3 const *arg_0, quaternionf *arg_1);
matrix3x3 *matrix3x3_concatenate(matrix3x3 const *right, matrix3x3 const *left, matrix3x3 *out);
void quaternion_get_angle_and_axis(quaternionf const *arg_0, real *arg_2, vector3f *arg_1);
void havok_component_rigid_body_angular_velocity_get(s_havok_component *arg_1, long arg_0, vector3f *arg_2);
void havok_component_rigid_body_linear_velocity_get(s_havok_component *arg_1, long arg_0, vector3f *arg_2);
real havok_component_rigid_body_mass_get(long arg_0, s_havok_component *arg_1);
void havok_component_rigid_body_angular_velocity_set(long arg_0, s_havok_component *arg_1, vector3f const *arg_2);
real havok_phantom_compute_velocity_change(bool arg_0, bool arg_1, real arg_2, real arg_3, real arg_4, real arg_5, real arg_6, real arg_7, real arg_8, bool arg_9, real *arg_10);

struct s_havok_phantom_body_pair
{
 signed char source_shape_index;
 signed char body_index;
 byte field_2;
 signed char phantom_body_index;
 long object_index;
};
struct s_havok_phantom_force_definition
{
 dword flags;
 long field_4;
 long marker_name;
 long alignment_marker_name;
 real field_10;
 real field_14;
 real distance_exponent;
 real target_distance;
 real point_acceleration;
 real point_speed_limit;
 real radial_acceleration;
 real radial_speed_limit;
 real forward_acceleration;
 real forward_speed_limit;
 byte field_38[0x54-0x38];
 real angle_exponent;
 real alignment_strength;
 real angular_speed_limit;
 byte field_60[8];
};
PRIVATE __forceinline double vector3f_dot_product_double(vector3f const *arg_0, vector3f const *arg_1)
{
 return (double)arg_0->i * arg_1->i + (double)arg_0->j * arg_1->j + (double)arg_0->k * arg_1->k;
}
PRIVATE __forceinline long real_round_to_integer(real arg_0)
{
 long local_0;
 __asm
 {
  fld arg_0
  fistp local_0
 }
 return local_0;
}

PRIVATE __forceinline real havok_phantom_get_axis_distance(point3f const *arg_0, point3f const *arg_1,
 vector3f const *arg_2, vector3f *arg_3)
{
 vector3f local_0;
 local_0.i = arg_0->x - arg_1->x;
 local_0.j = arg_0->y - arg_1->y;
 local_0.k = arg_0->z - arg_1->z;
 vector3f projection;
 vector3f_scale(arg_2, dot3f(&local_0, arg_2), &projection);
 vector3d_from_points3d((point3f const *)&projection, (point3f const *)&local_0, arg_3);
 return vector3f_normalize_get_length(arg_3);
}
// Adjusts the linear and angular velocities of overlapping bodies and updates the phantom activity levels.
// @retail 0x1d24a0
void __stdcall havok_component_apply_phantom_forces(s_havok_component *arg_0, float arg_1)
{
 if (!(arg_0->flags & 0x104000)) return;
 bool local_0 = !(fabsf(arg_1) < 0.0001f);
 bool local_1 = local_0 && !(bool)((arg_0->flags >> 13) & 1);
 bool local_2 = false;
 real local_3 = 0.0f;
 if (arg_0->phantom_overlaps && local_0)
 {
  byte *local_4 = (byte *)havok_object_get(arg_0->object_index);
  const s_object_definition *definition = (const s_object_definition *)g_tag_instances[*(long *)local_4 & 0xffff].bytes;
  byte *local_6 = g_tag_instances[definition->model.tag_index & 0xffff].bytes;
  byte *local_7 = g_tag_instances[*(long *)(local_6 + 0x24) & 0xffff].bytes;
  for (long local_8 = 0; local_8 < arg_0->phantom_overlaps->size; ++local_8)
  {
   s_havok_phantom_body_pair *local_10 = &((s_havok_phantom_body_pair *)arg_0->phantom_overlaps->data)[local_8];
   byte *local_11 = *(byte **)(local_7 + 0x44) + local_10->source_shape_index * 12;
   s_havok_phantom_force_definition *local_12 = &(*(s_havok_phantom_force_definition **)(local_7 + 0x2c))[*(short *)(local_11 + 8)];
   byte *local_13 = local_10->object_index != NONE ? (byte *)object_try_get(local_10->object_index, (dword)-1) : NULL;
   if (local_10->object_index != NONE && local_13 && *(long *)(local_13 + 0xb4) != NONE)
   {
    s_havok_component *local_14 = havok_component_get(*(long *)(local_13 + 0xb4));
    long local_16 = local_10->body_index < 0 ? 0 : local_10->body_index > local_14->rigid_bodies.size ? local_14->rigid_bodies.size : local_10->body_index;
    if (local_16 == local_10->body_index)
    {
     bool local_18 = (bool)((local_12->flags >> 1) & 1);
     bool local_17 = (bool)((local_12->flags >> 2) & 1);
     hkRigidBody *local_19 = havok_component_rigid_body_get(local_10->phantom_body_index, arg_0);
     bool local_20 = (!local_19->m_fixed && local_19->body_is_simulating().m_bool) || local_1;
     bool local_21 = havok_component_rigid_body_get(local_10->body_index, local_14)->body_is_simulating().m_bool || local_20;
     bool local_22 = (bool)((local_12->flags >> 25) & 1);
     bool local_23 = (bool)((local_12->flags >> 26) & 1);
     s_object_marker local_24;
     long object_index = arg_0->object_index;
     if (!object_marker_get(object_index, local_12->marker_name, &local_24))
      object_compute_world_transform(arg_0->object_index, &local_24.matrix);
     if (!local_21) continue;
     vector3f local_25 = *g_real_math_zero_vector3d;
     long local_27 = (g_object_headers->data + (local_14->object_index & 0xffff) * 12)[3];
     if ((1 << local_27) & 1) biped_mark_external_force(local_14->object_index);
     else if ((1 << local_27) & 0x1000) creature_mark_pushed(local_14->object_index);
     point3f const *local_76 = (point3f const *)((byte *)havok_component_rigid_body_get(local_10->body_index, local_14)->m_motion + 0x70);
     long local_15 = local_10->body_index;
     point3f local_28;
     local_28.x = local_76->x;
     local_28.y = local_76->y;
     local_28.z = local_76->z;
     vector3f local_29;
     vector3f local_30;
     havok_component_rigid_body_angular_velocity_get(local_14, local_15, &local_29);
     havok_component_rigid_body_linear_velocity_get(local_14, local_15, &local_30);
     if (local_12->point_acceleration != 0.0f && local_12->point_speed_limit != 0.0f)
     {
      vector3f local_75;
      vector3d_from_points3d(&local_28, &local_24.matrix.position, &local_75);
      vector3f local_31 = local_75;
      real local_32 = vector3f_normalize_get_length(&local_31);
      if (local_32 == 0.0f) local_31 = *g_real_math_up3d;
      real local_33 = vector3f_dot_product_double(&local_31, &local_30);
      real local_34;
      real local_35 = havok_phantom_compute_velocity_change(true, local_18, havok_component_rigid_body_mass_get(local_15, local_14),
       local_32, arg_1 * local_12->point_acceleration, local_33, local_12->point_speed_limit, local_12->target_distance,
       local_12->distance_exponent, local_22, &local_34);
      real local_36 = component_time_step() * local_12->point_acceleration;
      vector3f local_37;
      vector3f_scale(&local_31, local_35, &local_37);
      if (!local_17 && local_36 > local_35)
      {
       real local_38 = physics_gravity_get() * component_time_step();
       local_37.k += MIN(local_38, local_36 - local_35);
      }
      if (local_32 - local_12->target_distance >= 0.0f)
      {
       vector3f local_40;
       vector3f_scale(&local_31, local_33, &local_40);
       vector3d_from_points3d((point3f const *)&local_40, (point3f const *)&local_30, &local_40);
       real local_41 = magnitude3d(&local_40);
       if ((local_41 >= 0.0f ? local_41 : 0.0f-local_41) > 0.001f)
       {
        if (local_41 > local_36)
        {
         vector3f_scale(&local_40, 1.0f - (local_41-(local_36 >= 0.0f ? local_36 : 0.0f-local_36))/local_41, &local_40);
         vector3d_from_points3d((point3f const *)&local_40, (point3f const *)&local_37, &local_37);
        }
        else
         vector3d_from_points3d((point3f const *)&local_40, (point3f const *)&local_37, &local_37);
       }
       if (!(local_3 > local_34)) local_3 = local_34;
       local_2 = true;
      }
      vector3f_add(&local_25, &local_37, &local_25);
     }
     if (local_12->radial_acceleration != 0.0f && local_12->radial_speed_limit != 0.0f)
     {
      vector3f local_43;
      real response_fraction;
      real local_46 = havok_phantom_get_axis_distance(&local_24.matrix.position, &local_28, &local_24.matrix.forward, &local_43);
      if (local_46 != 0.0f)
      {
       real local_47 = vector3f_dot_product_double(&local_43, &local_30);
       real local_49 = havok_phantom_compute_velocity_change(true, local_18, havok_component_rigid_body_mass_get(local_15, local_14),
        local_46, local_12->radial_acceleration * arg_1, local_47, local_12->radial_speed_limit, local_12->target_distance,
        local_12->distance_exponent, local_22, &response_fraction);
       vector3f local_50;
       vector3f_scale(&local_43, local_49, &local_50);
       if (local_46 - local_12->target_distance >= 0.0f)
       {
        vector3f local_52;
        vector3f_scale(&local_24.matrix.forward, dot3f(&local_30, &local_24.matrix.forward), &local_52);
        vector3d_from_points3d((point3f const *)&local_52, (point3f const *)&local_30, &local_52);
        vector3f local_53;
        vector3f_scale(&local_43, local_47, &local_53);
        vector3d_from_points3d((point3f const *)&local_53, (point3f const *)&local_52, &local_52);
        real local_54 = magnitude3d(&local_52);
        if ((local_54 >= 0.0f ? local_54 : 0.0f-local_54) > 0.001f)
        {
         if (local_54 > local_12->radial_acceleration * component_time_step())
         {
          vector3f_scale(&local_52, 1.0f-(local_54-(local_12->radial_acceleration >= 0.0f ? local_12->radial_acceleration : 0.0f-local_12->radial_acceleration)*component_time_step())/local_54, &local_52);
          vector3d_from_points3d((point3f const *)&local_52, (point3f const *)&local_50, &local_50);
         }
         else
          vector3d_from_points3d((point3f const *)&local_52, (point3f const *)&local_50, &local_50);
        }
        if (!(local_3 > response_fraction)) local_3 = response_fraction;
        local_2 = true;
       }
       vector3f_add(&local_25, &local_50, &local_25);
      }
     }
     if (local_12->forward_acceleration != 0.0f && local_12->forward_speed_limit != 0.0f)
     {
      vector3f const *forward = &local_24.matrix.forward;
      real forward_i = local_24.matrix.forward.i;
      real forward_j = local_24.matrix.forward.j;
      real local_56;
      real local_57 = havok_phantom_compute_velocity_change(true, local_18, havok_component_rigid_body_mass_get(local_15, local_14),
       10000.0f, local_12->forward_acceleration * arg_1, dot3f(&local_30, forward),
       local_12->forward_speed_limit, local_12->target_distance, local_12->distance_exponent, local_22, &local_56);
      vector3f local_58;
      vector3f_assign(&local_58, forward_i * local_57, forward_j * local_57, forward->k * local_57);
      vector3f_add(&local_25, &local_58, &local_25);
      if (!(local_3 > local_56)) local_3 = local_56;
      local_2 = true;
     }
     if (local_17) local_25.k += component_time_step() * physics_gravity_get();
     local_14->rigid_body_linear_velocity_change(local_15, &local_25);
     if (!TEST_FIELD_BIT(local_14->is_rotation_locked))
     {
      if (local_12->alignment_marker_name != 0x7000001)
       object_marker_get(arg_0->object_index, local_12->alignment_marker_name, &local_24);
      vector3f local_59 = *g_real_math_zero_vector3d;
      if (local_12->alignment_strength != 0.0f && local_12->angular_speed_limit != 0.0f)
      {
       real angular_fraction;
       transform4x3f local_60;
       local_14->rigid_body_matrix_get(local_10->body_index, &local_60);
       matrix3x3_swap_rows_and_columns(&local_60.rotation, &local_60.rotation);
       matrix3x3 local_61;
       quaternionf local_62;
       quaternion_from_matrix3x3(matrix3x3_concatenate(&local_24.matrix.rotation, &local_60.rotation, &local_61), &local_62);
       vector3f local_63;
       real local_64;
       quaternion_get_angle_and_axis(&local_62, &local_64, &local_63);
       real local_65 = vector3f_dot_product_double(&local_63, &local_29);
       real local_67 = havok_phantom_compute_velocity_change(true, local_18, havok_component_rigid_body_mass_get(local_10->body_index, local_14),
        local_64, local_12->alignment_strength * arg_1, local_65, local_12->angular_speed_limit, 0.0f,
        local_12->angle_exponent, local_23, &angular_fraction);
       vector3f_scale(&local_63, local_67, &local_59);
       vector3f local_68;
       vector3f_scale(&local_63, local_65, &local_68);
       vector3d_from_points3d((point3f const *)&local_68, (point3f const *)&local_29, &local_68);
       vector3f_limit_length(&local_68, component_time_step() * local_12->alignment_strength);
       vector3f_scale(&local_68, -1.0f, &local_68);
       vector3f_add(&local_59, &local_68, &local_59);
       if (!(local_3 > angular_fraction)) local_3 = angular_fraction;
       local_2 = true;
      }
      local_29.i = local_29.i + local_59.i;
      local_29.j = local_29.j + local_59.j;
      local_29.k = local_29.k + local_59.k;
      havok_component_rigid_body_angular_velocity_set(local_10->body_index, local_14, &local_29);
     }
     continue;
    }
   }
   arg_0->phantom_overlaps->remove_at(local_8);
   --local_8;
  }
 }
 if (arg_0->phantom_overlaps && !arg_0->phantom_overlaps->size)
 {
  delete arg_0->phantom_overlaps;
  arg_0->phantom_overlaps = NULL;
 }
 long local_69 = real_round_to_integer((real)g_game_time_globals->ticks_per_second * 0.5f);
 long local_70 = real_round_to_integer((real)g_game_time_globals->ticks_per_second * 0.5f);
 long local_71 = ((byte *)arg_0)[0x1a];
 long local_72 = ((byte *)arg_0)[0x1b];
 if (local_2)
 {
  real local_73 = local_3 < 0.0f ? 0.0f : local_3 > 1.0f ? 1.0f : local_3;
  long local_74 = (long)(local_73 * 255.0f);
  if (local_74 != local_72)
  {
   if (local_74 > local_72) local_72 = MIN(local_72 + local_70, local_74);
   else local_72 = MIN(local_72 - local_70, local_74);
  }
  local_71 += local_69;
 }
 else
 {
  local_71 -= local_69;
  local_72 -= local_70;
 }
 ((byte *)arg_0)[0x1a] = (byte)(local_71 < 0 ? 0 : local_71 > 255 ? 255 : local_71);
 ((byte *)arg_0)[0x1b] = (byte)(local_72 < 0 ? 0 : local_72 > 255 ? 255 : local_72);
 if (local_0) arg_0->flags |= 0x2000;
 else arg_0->flags &= ~0x2000;
}
