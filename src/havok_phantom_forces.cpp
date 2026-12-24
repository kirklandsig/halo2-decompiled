// Phantom shapes change the velocity and orientation of overlapping bodies according to their
// physics model rules. The component tracks activity and uses the largest ratio of speed to
// speed limit across active responses as the target for its stored ratio.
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
s_object *object_try_get(long object_index, dword type_mask);
word *biped_mark_external_force(long biped_index);
void creature_mark_pushed(long creature_index);
transform4x3f *object_compute_world_transform(long object_index, transform4x3f *world_transform);
real vector3f_normalize_get_length(vector3f *vector);
real magnitude3d(vector3f const *vector);
bool __stdcall vector3f_limit_length(vector3f *vector, real limit);
quaternionf *quaternion_from_matrix3x3(matrix3x3 const *rotation, quaternionf *result);
matrix3x3 *matrix3x3_concatenate(matrix3x3 const *right, matrix3x3 const *left, matrix3x3 *out);
void quaternion_get_angle_and_axis(quaternionf const *rotation, real *angle, vector3f *axis);
void havok_component_rigid_body_angular_velocity_get(s_havok_component *component, long body_index, vector3f *velocity);
void havok_component_rigid_body_linear_velocity_get(s_havok_component *component, long body_index, vector3f *velocity);
real havok_component_rigid_body_mass_get(long body_index, s_havok_component *component);
void havok_component_rigid_body_angular_velocity_set(long body_index, s_havok_component *component, vector3f const *velocity);
real havok_phantom_compute_velocity_change(bool allow_reverse, bool scale_by_mass, real mass, real target, real acceleration, real velocity, real limit, real position, real exponent, bool force_acceleration, real *ratio);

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

PRIVATE __forceinline double vector3f_dot_product_double(vector3f const *left, vector3f const *right)
{
 return (double)left->i * right->i + (double)left->j * right->j + (double)left->k * right->k;
}

PRIVATE __forceinline long real_round_to_integer(real value)
{
 long rounded;
 __asm
 {
  fld value
  fistp rounded
 }
 return rounded;
}

// Returns the distance to the marker axis. A nonzero result gives a unit direction toward the axis.
PRIVATE __forceinline real havok_phantom_get_axis_distance(point3f const *axis_origin, point3f const *body_position,
 vector3f const *axis, vector3f *direction)
{
 vector3f offset;
 offset.i = axis_origin->x - body_position->x;
 offset.j = axis_origin->y - body_position->y;
 offset.k = axis_origin->z - body_position->z;
 vector3f projection;
 vector3f_scale(axis, dot3f(&offset, axis), &projection);
 vector3d_from_points3d((point3f const *)&projection, (point3f const *)&offset, direction);
 return vector3f_normalize_get_length(direction);
}

// The force scale controls acceleration. On the first enabled tick even sleeping pairs qualify.
// Pairs with missing objects or components leave the list. Inactive pairs stay for the next tick.
// The index check accepts zero through the body count, inclusive.
// @retail 0x1d24a0
void __stdcall havok_component_apply_phantom_forces(s_havok_component *component, float force_scale)
{
 if (!(component->flags & 0x104000)) return;
 bool enabled = !(fabsf(force_scale) < 0.0001f);
 bool just_enabled = enabled && !(bool)((component->flags >> 13) & 1);
 bool has_response = false;
 real peak_ratio = 0.0f;
 if (component->phantom_overlaps && enabled)
 {
  byte *owner = (byte *)havok_object_get(component->object_index);
  const s_object_definition *definition = (const s_object_definition *)g_tag_instances[*(long *)owner & 0xffff].bytes;
  byte *model_data = g_tag_instances[definition->model.tag_index & 0xffff].bytes;
  byte *physics_model = g_tag_instances[*(long *)(model_data + 0x24) & 0xffff].bytes;
  for (long overlap_index = 0; overlap_index < component->phantom_overlaps->size; ++overlap_index)
  {
   s_havok_phantom_body_pair *pair = &((s_havok_phantom_body_pair *)component->phantom_overlaps->data)[overlap_index];
   byte *shape = *(byte **)(physics_model + 0x44) + pair->source_shape_index * 12;
   s_havok_phantom_force_definition *rule = &(*(s_havok_phantom_force_definition **)(physics_model + 0x2c))[*(short *)(shape + 8)];
   byte *other_object = pair->object_index != NONE ? (byte *)object_try_get(pair->object_index, (dword)-1) : NULL;
   if (pair->object_index != NONE && other_object && *(long *)(other_object + 0xb4) != NONE)
   {
    s_havok_component *other = havok_component_get(*(long *)(other_object + 0xb4));
    long clamped_index = pair->body_index < 0 ? 0 : pair->body_index > other->rigid_bodies.size ? other->rigid_bodies.size : pair->body_index;
    if (clamped_index == pair->body_index)
    {
     bool scale_by_mass = (bool)((rule->flags >> 1) & 1);
     bool cancel_gravity = (bool)((rule->flags >> 2) & 1);
     hkRigidBody *source_body = havok_component_rigid_body_get(pair->phantom_body_index, component);
     bool source_active = (!source_body->m_fixed && source_body->body_is_simulating().m_bool) || just_enabled;
     bool pair_active = havok_component_rigid_body_get(pair->body_index, other)->body_is_simulating().m_bool || source_active;
     bool force_linear = (bool)((rule->flags >> 25) & 1);
     bool force_angular = (bool)((rule->flags >> 26) & 1);
     s_object_marker marker;
     long object_index = component->object_index;
     if (!object_marker_get(object_index, rule->marker_name, &marker))
      object_compute_world_transform(component->object_index, &marker.matrix);
     if (!pair_active) continue;
     vector3f velocity_change = *g_real_math_zero_vector3d;
     long object_type = (g_object_headers->data + (other->object_index & 0xffff) * 12)[3];
     if ((1 << object_type) & 1) biped_mark_external_force(other->object_index);
     else if ((1 << object_type) & 0x1000) creature_mark_pushed(other->object_index);
     point3f const *motion_position = (point3f const *)((byte *)havok_component_rigid_body_get(pair->body_index, other)->m_motion + 0x70);
     long target_index = pair->body_index;
     point3f body_position;
     body_position.x = motion_position->x;
     body_position.y = motion_position->y;
     body_position.z = motion_position->z;
     vector3f angular_velocity;
     vector3f linear_velocity;
     havok_component_rigid_body_angular_velocity_get(other, target_index, &angular_velocity);
     havok_component_rigid_body_linear_velocity_get(other, target_index, &linear_velocity);
     if (rule->point_acceleration != 0.0f && rule->point_speed_limit != 0.0f)
     {
      vector3f marker_offset;
      vector3d_from_points3d(&body_position, &marker.matrix.position, &marker_offset);
      vector3f point_direction = marker_offset;
      real point_distance = vector3f_normalize_get_length(&point_direction);
      if (point_distance == 0.0f) point_direction = *g_real_math_up3d;
      real point_speed = vector3f_dot_product_double(&point_direction, &linear_velocity);
      real point_ratio;
      real point_step = havok_phantom_compute_velocity_change(true, scale_by_mass, havok_component_rigid_body_mass_get(target_index, other),
       point_distance, force_scale * rule->point_acceleration, point_speed, rule->point_speed_limit, rule->target_distance,
       rule->distance_exponent, force_linear, &point_ratio);
      real point_budget = component_time_step() * rule->point_acceleration;
      vector3f point_change;
      vector3f_scale(&point_direction, point_step, &point_change);
      if (!cancel_gravity && point_budget > point_step)
      {
       real gravity_step = physics_gravity_get() * component_time_step();
       point_change.k += MIN(gravity_step, point_budget - point_step);
      }
      // Only at or beyond the target distance do point and radial forces count toward activity
      // and the peak ratio. Here one unscaled acceleration step limits sideways damping.
      if (point_distance - rule->target_distance >= 0.0f)
      {
       vector3f lateral_velocity;
       vector3f_scale(&point_direction, point_speed, &lateral_velocity);
       vector3d_from_points3d((point3f const *)&lateral_velocity, (point3f const *)&linear_velocity, &lateral_velocity);
       real lateral_speed = magnitude3d(&lateral_velocity);
       if ((lateral_speed >= 0.0f ? lateral_speed : 0.0f-lateral_speed) > 0.001f)
       {
        if (lateral_speed > point_budget)
        {
         vector3f_scale(&lateral_velocity, 1.0f - (lateral_speed-(point_budget >= 0.0f ? point_budget : 0.0f-point_budget))/lateral_speed, &lateral_velocity);
         vector3d_from_points3d((point3f const *)&lateral_velocity, (point3f const *)&point_change, &point_change);
        }
        else
         vector3d_from_points3d((point3f const *)&lateral_velocity, (point3f const *)&point_change, &point_change);
       }
       if (!(peak_ratio > point_ratio)) peak_ratio = point_ratio;
       has_response = true;
      }
      vector3f_add(&velocity_change, &point_change, &velocity_change);
     }
     if (rule->radial_acceleration != 0.0f && rule->radial_speed_limit != 0.0f)
     {
      vector3f toward_axis;
      real response_fraction;
      real axis_distance = havok_phantom_get_axis_distance(&marker.matrix.position, &body_position, &marker.matrix.forward, &toward_axis);
      if (axis_distance != 0.0f)
      {
       real radial_speed = vector3f_dot_product_double(&toward_axis, &linear_velocity);
       real radial_step = havok_phantom_compute_velocity_change(true, scale_by_mass, havok_component_rigid_body_mass_get(target_index, other),
        axis_distance, rule->radial_acceleration * force_scale, radial_speed, rule->radial_speed_limit, rule->target_distance,
        rule->distance_exponent, force_linear, &response_fraction);
       vector3f radial_change;
       vector3f_scale(&toward_axis, radial_step, &radial_change);
       if (axis_distance - rule->target_distance >= 0.0f)
       {
        // Remove the axial and radial components to isolate motion around the axis.
        vector3f tangent_velocity;
        vector3f_scale(&marker.matrix.forward, dot3f(&linear_velocity, &marker.matrix.forward), &tangent_velocity);
        vector3d_from_points3d((point3f const *)&tangent_velocity, (point3f const *)&linear_velocity, &tangent_velocity);
        vector3f radial_velocity;
        vector3f_scale(&toward_axis, radial_speed, &radial_velocity);
        vector3d_from_points3d((point3f const *)&radial_velocity, (point3f const *)&tangent_velocity, &tangent_velocity);
        real tangent_speed = magnitude3d(&tangent_velocity);
        if ((tangent_speed >= 0.0f ? tangent_speed : 0.0f-tangent_speed) > 0.001f)
        {
         if (tangent_speed > rule->radial_acceleration * component_time_step())
         {
          vector3f_scale(&tangent_velocity, 1.0f-(tangent_speed-(rule->radial_acceleration >= 0.0f ? rule->radial_acceleration : 0.0f-rule->radial_acceleration)*component_time_step())/tangent_speed, &tangent_velocity);
          vector3d_from_points3d((point3f const *)&tangent_velocity, (point3f const *)&radial_change, &radial_change);
         }
         else
          vector3d_from_points3d((point3f const *)&tangent_velocity, (point3f const *)&radial_change, &radial_change);
        }
        if (!(peak_ratio > response_fraction)) peak_ratio = response_fraction;
        has_response = true;
       }
       vector3f_add(&velocity_change, &radial_change, &velocity_change);
      }
     }
     if (rule->forward_acceleration != 0.0f && rule->forward_speed_limit != 0.0f)
     {
      vector3f const *forward = &marker.matrix.forward;
      real forward_i = marker.matrix.forward.i;
      real forward_j = marker.matrix.forward.j;
      real forward_ratio;
      // Forward acceleration uses a fixed distance of 10000 regardless of the body position.
      real forward_step = havok_phantom_compute_velocity_change(true, scale_by_mass, havok_component_rigid_body_mass_get(target_index, other),
       10000.0f, rule->forward_acceleration * force_scale, dot3f(&linear_velocity, forward),
       rule->forward_speed_limit, rule->target_distance, rule->distance_exponent, force_linear, &forward_ratio);
      vector3f forward_change;
      vector3f_assign(&forward_change, forward_i * forward_step, forward_j * forward_step, forward->k * forward_step);
      vector3f_add(&velocity_change, &forward_change, &velocity_change);
      if (!(peak_ratio > forward_ratio)) peak_ratio = forward_ratio;
      has_response = true;
     }
     if (cancel_gravity) velocity_change.k += component_time_step() * physics_gravity_get();
     other->rigid_body_linear_velocity_change(target_index, &velocity_change);
     if (!TEST_FIELD_BIT(other->is_rotation_locked))
     {
      if (rule->alignment_marker_name != 0x7000001)
       object_marker_get(component->object_index, rule->alignment_marker_name, &marker);
      vector3f angular_change = *g_real_math_zero_vector3d;
      if (rule->alignment_strength != 0.0f && rule->angular_speed_limit != 0.0f)
      {
       real angular_fraction;
       // The marker rotation times the inverse body rotation gives the turn needed for alignment.
       transform4x3f body_transform;
       other->rigid_body_matrix_get(pair->body_index, &body_transform);
       matrix3x3_swap_rows_and_columns(&body_transform.rotation, &body_transform.rotation);
       matrix3x3 relative_rotation;
       quaternionf alignment;
       quaternion_from_matrix3x3(matrix3x3_concatenate(&marker.matrix.rotation, &body_transform.rotation, &relative_rotation), &alignment);
       vector3f alignment_axis;
       real alignment_angle;
       quaternion_get_angle_and_axis(&alignment, &alignment_angle, &alignment_axis);
       real spin_speed = vector3f_dot_product_double(&alignment_axis, &angular_velocity);
       real spin_step = havok_phantom_compute_velocity_change(true, scale_by_mass, havok_component_rigid_body_mass_get(pair->body_index, other),
        alignment_angle, rule->alignment_strength * force_scale, spin_speed, rule->angular_speed_limit, 0.0f,
        rule->angle_exponent, force_angular, &angular_fraction);
       vector3f_scale(&alignment_axis, spin_step, &angular_change);
       vector3f off_axis_spin;
       vector3f_scale(&alignment_axis, spin_speed, &off_axis_spin);
       vector3d_from_points3d((point3f const *)&off_axis_spin, (point3f const *)&angular_velocity, &off_axis_spin);
       vector3f_limit_length(&off_axis_spin, component_time_step() * rule->alignment_strength);
       vector3f_scale(&off_axis_spin, -1.0f, &off_axis_spin);
       vector3f_add(&angular_change, &off_axis_spin, &angular_change);
       if (!(peak_ratio > angular_fraction)) peak_ratio = angular_fraction;
       has_response = true;
      }
      angular_velocity.i = angular_velocity.i + angular_change.i;
      angular_velocity.j = angular_velocity.j + angular_change.j;
      angular_velocity.k = angular_velocity.k + angular_change.k;
      havok_component_rigid_body_angular_velocity_set(pair->body_index, other, &angular_velocity);
     }
     continue;
    }
   }
   component->phantom_overlaps->remove_at(overlap_index);
   --overlap_index;
  }
 }
 if (component->phantom_overlaps && !component->phantom_overlaps->size)
 {
  delete component->phantom_overlaps;
  component->phantom_overlaps = NULL;
 }
 // Each level ranges from 0 to 255. Its step is the number of ticks in half a second.
 long activity_step = real_round_to_integer((real)g_game_time_globals->ticks_per_second * 0.5f);
 long ratio_step = real_round_to_integer((real)g_game_time_globals->ticks_per_second * 0.5f);
 long activity = ((byte *)component)[0x1a];
 long speed_ratio = ((byte *)component)[0x1b];
 if (has_response)
 {
  real limited_ratio = peak_ratio < 0.0f ? 0.0f : peak_ratio > 1.0f ? 1.0f : peak_ratio;
  long target_ratio = (long)(limited_ratio * 255.0f);
  if (target_ratio != speed_ratio)
  {
   if (target_ratio > speed_ratio) speed_ratio = MIN(speed_ratio + ratio_step, target_ratio);
   // The original takes the smaller value even on the way down, so the ratio can undershoot.
   else speed_ratio = MIN(speed_ratio - ratio_step, target_ratio);
  }
  activity += activity_step;
 }
 else
 {
  activity -= activity_step;
  speed_ratio -= ratio_step;
 }
 ((byte *)component)[0x1a] = (byte)(activity < 0 ? 0 : activity > 255 ? 255 : activity);
 ((byte *)component)[0x1b] = (byte)(speed_ratio < 0 ? 0 : speed_ratio > 255 ? 255 : speed_ratio);
 if (enabled) component->flags |= 0x2000;
 else component->flags &= ~0x2000;
}
