// A phantom is a volume that can push or turn overlapping bodies without generating contacts.
// physlib_component_apply_phantom_forces combines point, radial and forward motion, then
// adjusts alignment. After all overlaps it updates the component's activity and speed ratio.
#include "object_kinds.h"
#include "string_handles.h"
#include "object_tag_definitions.h"
#include "base_definitions.h"
#include "model_tag.h"
#include "object_datum.h"
#include "physics_model_blocks.h"
#include "physlib_components.h"
#include "physics_globals.h"
#include "object_markers.h"
#include "matrix_products.h"
#include <math.h>
#include "vector_products.h"
#include "normalize3d.h"
#include "vector2f_products.h"
#include "vector2f_normalize.h"
#include "physlib_phantom_forces.h"
#include "bipeds.h"
#include "creature_object_type.h"
#include "object_transforms.h"
#include "vector_magnitudes.h"
#include "real_math_validity.h"
#include "matrix4x3.h"
#include "vector_basis_and_quaternion.h"
#include "value_limits.h"
#include "tag_links.h"
// @flags /O2 /arch:SSE /Gr

// Bit positions in s_physlib_phantom_force_definition::flags.
enum
{
	k_phantom_rule_scale_by_mass_bit = 1,
	k_phantom_rule_cancel_gravity_bit = 2,
	k_phantom_rule_bypass_linear_stopping_test_bit = 25,
	k_phantom_rule_bypass_angular_stopping_test_bit = 26
};

#define k_phantom_minimum_scale 0.0001f
#define k_phantom_minimum_damping_speed 0.001f
#define k_phantom_forward_distance 10000.0f
#define k_phantom_level_scale 255.0f
enum { k_phantom_level_max = 255 };

real physlib_component_rigid_body_mass_get(long body_index, s_physlib_component *component);

// Computes the component of velocity along a unit direction in double precision.
PRIVATE __forceinline double vector3f_dot_product_double(vector3f const *left, vector3f const *right)
{
	return (double)left->i * right->i + (double)left->j * right->j + (double)left->k * right->k;
}

// Rounds to an integer using the current floating-point rounding mode.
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

// Returns the distance to the marker axis, treating distances below 0.0001 as zero.
// A nonzero result gives a unit direction toward the axis. For a shorter offset,
// direction keeps the offset without normalization.
PRIVATE __forceinline real physlib_phantom_get_axis_distance(point3f const *axis_origin, point3f const *body_position,
	vector3f const *axis, vector3f *direction)
{
	vector3f offset;
	offset.i = axis_origin->x - body_position->x;
	offset.j = axis_origin->y - body_position->y;
	offset.k = axis_origin->z - body_position->z;
	vector3f projection;
	vector3f_scale(axis, dot3f(&offset, axis), &projection);
	// Points and vectors share three coordinates, so the point helper can subtract vectors.
	vector3d_from_points3d((point3f const *)&projection, (point3f const *)&offset, direction);
	return vector3f_normalize_get_length(direction);
}

// Applies the component's phantom forces to overlapping bodies and updates its activity and speed ratio.
// On the first enabled tick even sleeping pairs qualify. A zero velocity change can wake the target.
// While enabled, the component drops pairs with missing objects or components and keeps inactive pairs.
// @retail 0x1d24a0
void __stdcall physlib_component_apply_phantom_forces(s_physlib_component *component, float force_scale)
{
	// Only components with phantom shapes or a replacement body participate.
	// Active phantom forces suppress replacement bodies.
	if (!(component->flags & k_physlib_component_phantom_or_replacement_mask)) return;
	bool enabled = !(fabsf(force_scale) < k_phantom_minimum_scale);
	bool just_enabled = enabled && !(bool)((component->flags >> k_physlib_component_phantoms_active_bit) & 1);
	bool has_response = false;
	real peak_ratio = 0.0f;
	if (component->phantom_overlaps && enabled)
	{
		// The common object record leads through the object and model tags to the physics model.
		s_object_common_datum *owner = (s_object_common_datum *)physlib_object_get(component->object_index);
		const s_object_definition *definition =
			(const s_object_definition *)g_tag_instances[owner->definition_index & k_tag_index_mask].bytes;
		s_model_tag_view *model_data =
			(s_model_tag_view *)g_tag_instances[definition->model.tag_index & k_tag_index_mask].bytes;
		byte *physics_model = g_tag_instances[model_data->physics_model_index & k_tag_index_mask].bytes;

		for (long overlap_index = 0; overlap_index < component->phantom_overlaps->size; ++overlap_index)
		{
			s_physlib_component_phantom_overlap *pair = &component->phantom_overlaps->data[overlap_index];
			// The material and its rule are found by byte offsets to match the original's code.
			// In s_physics_model_tag, materials[pair->material_index].phantom_force_index
			// selects the entry in phantom_forces.
			byte *material = *(byte **)(physics_model + (long)offsetof(s_physics_model_tag, materials)) +
				pair->material_index * (long)sizeof(s_physics_model_material);
			s_physlib_phantom_force_definition *rule = &(*(s_physlib_phantom_force_definition **)(physics_model +
				(long)offsetof(s_physics_model_tag, phantom_forces)))[
					*(short *)(material + (long)offsetof(s_physics_model_material, phantom_force_index))];
			s_object_common_datum *other_object = pair->object_index != NONE ?
				(s_object_common_datum *)object_try_get(pair->object_index, (dword)k_object_all_bits_mask) : NULL;
			if (pair->object_index != NONE && other_object && other_object->physlib_component_index != NONE)
			{
				s_physlib_component *other = physlib_component_get(other_object->physlib_component_index);
				// The upper bound includes size, so an index equal to size passes the test below.
				long clamped_index = pair->body_index < 0 ? 0 :
					pair->body_index > other->rigid_bodies.size ? other->rigid_bodies.size : pair->body_index;
				if (clamped_index == pair->body_index)
				{
					bool scale_by_mass = (bool)((rule->flags >> k_phantom_rule_scale_by_mass_bit) & 1);
					bool cancel_gravity = (bool)((rule->flags >> k_phantom_rule_cancel_gravity_bit) & 1);
					c_physlib_rigid_body_view *source_body = physlib_component_rigid_body_get(pair->phantom_body_index,
						component);
					bool source_active_or_just_enabled = (!source_body->m_fixed && source_body->body_is_simulating().m_bool) || just_enabled;
					bool pair_active =
						physlib_component_rigid_body_get(pair->body_index, other)->body_is_simulating().m_bool || source_active_or_just_enabled;
					// These flags skip braking near the target. Each response still needs a strength and speed limit.
					bool bypass_linear_stopping_test = (bool)((rule->flags >> k_phantom_rule_bypass_linear_stopping_test_bit) & 1);
					bool bypass_angular_stopping_test = (bool)((rule->flags >> k_phantom_rule_bypass_angular_stopping_test_bit) & 1);

					// The marker is a point and frame on the object. If it is missing, the object pose supplies both.
					s_object_marker marker;
					long object_index = component->object_index;
					if (!object_marker_get(object_index, rule->marker_name, &marker))
						object_compute_world_transform(component->object_index, &marker.matrix);
					if (!pair_active) continue;

					vector3f velocity_change = *g_real_math_zero_vector3d;
					// The object pool stores its headers as bytes. Bipeds and creatures track pushes separately.
					long object_type = ((s_object_header_datum *)g_object_headers->data)[
						other->object_index & k_object_pool_index_mask].type;
					if ((1 << object_type) & k_object_biped_flag) biped_mark_external_force(other->object_index);
					else if ((1 << object_type) & k_object_creature_flag) creature_mark_pushed(other->object_index);
					// Point and radial forces measure distance from the target body's center of mass.
					point3f const *motion_position =
						&physlib_component_rigid_body_get(pair->body_index, other)->m_motion->m_center_of_mass;
					long target_index = pair->body_index;
					point3f body_position;
					body_position.x = motion_position->x;
					body_position.y = motion_position->y;
					body_position.z = motion_position->z;
					vector3f angular_velocity;
					vector3f linear_velocity;
					physlib_component_rigid_body_angular_velocity_get(other, target_index, &angular_velocity);
					physlib_component_rigid_body_linear_velocity_get(other, target_index, &linear_velocity);

					// Each response measures velocity along its direction before the change.
					// The speed ratio is the absolute value of the quotient of that velocity and the speed limit.
					// A limit with magnitude at most 0.001 gives a zero ratio.
					// peak_ratio keeps the largest qualifying ratio.
					// The point response acts along the line from the center of mass to the marker.
					if (rule->point_acceleration != 0.0f && rule->point_speed_limit != 0.0f)
					{
						vector3f marker_offset;
						vector3d_from_points3d(&body_position, &marker.matrix.position, &marker_offset);
						vector3f point_direction = marker_offset;
						real point_distance = vector3f_normalize_get_length(&point_direction);
						if (point_distance == 0.0f) point_direction = *g_real_math_up3d;
						real point_speed = vector3f_dot_product_double(&point_direction, &linear_velocity);
						real point_ratio;
						real point_step = physlib_phantom_compute_velocity_change(true, scale_by_mass,
							physlib_component_rigid_body_mass_get(target_index, other),
							point_distance, force_scale * rule->point_acceleration, point_speed, rule->point_speed_limit, rule->target_distance,
							rule->distance_exponent, bypass_linear_stopping_test, &point_ratio);
						real point_budget = game_time_step() * rule->point_acceleration;
						vector3f point_change;
						vector3f_scale(&point_direction, point_step, &point_change);
						// The budget is one tick of the rule's acceleration, before force_scale, distance or mass
						// scales it. With full gravity cancellation off, the point response can still counter gravity.
						// The upward change is capped at one tick of gravity or the unscaled budget minus the signed
						// point step, whichever is smaller.
						if (!cancel_gravity && point_budget > point_step)
						{
							real gravity_step = physics_gravity_get() * game_time_step();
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
							if ((lateral_speed >= 0.0f ? lateral_speed : 0.0f-lateral_speed) > k_phantom_minimum_damping_speed)
							{
								if (lateral_speed > point_budget)
								{
									vector3f_scale(&lateral_velocity,
										1.0f - (lateral_speed-(point_budget >= 0.0f ? point_budget : 0.0f-point_budget))/lateral_speed,
										&lateral_velocity);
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

					// The radial response acts along the shortest line to the marker's forward axis.
					if (rule->radial_acceleration != 0.0f && rule->radial_speed_limit != 0.0f)
					{
						vector3f toward_axis;
						real radial_ratio;
						real axis_distance = physlib_phantom_get_axis_distance(&marker.matrix.position, &body_position,
							&marker.matrix.forward, &toward_axis);
						if (axis_distance != 0.0f)
						{
							real radial_speed = vector3f_dot_product_double(&toward_axis, &linear_velocity);
							real radial_step = physlib_phantom_compute_velocity_change(true, scale_by_mass,
								physlib_component_rigid_body_mass_get(target_index, other),
								axis_distance, rule->radial_acceleration * force_scale, radial_speed, rule->radial_speed_limit, rule->target_distance,
								rule->distance_exponent, bypass_linear_stopping_test, &radial_ratio);
							vector3f radial_change;
							vector3f_scale(&toward_axis, radial_step, &radial_change);
							if (axis_distance - rule->target_distance >= 0.0f)
							{
								// Subtracting the axial and radial components leaves motion around the axis.
								vector3f tangent_velocity;
								vector3f_scale(&marker.matrix.forward, dot3f(&linear_velocity, &marker.matrix.forward), &tangent_velocity);
								vector3d_from_points3d((point3f const *)&tangent_velocity, (point3f const *)&linear_velocity, &tangent_velocity);
								vector3f radial_velocity;
								vector3f_scale(&toward_axis, radial_speed, &radial_velocity);
								vector3d_from_points3d((point3f const *)&radial_velocity, (point3f const *)&tangent_velocity, &tangent_velocity);
								real tangent_speed = magnitude3d(&tangent_velocity);
								if ((tangent_speed >= 0.0f ? tangent_speed : 0.0f-tangent_speed) > k_phantom_minimum_damping_speed)
								{
									if (tangent_speed > rule->radial_acceleration * game_time_step())
									{
										vector3f_scale(&tangent_velocity,
											1.0f-(tangent_speed-(rule->radial_acceleration >= 0.0f ?
												rule->radial_acceleration : 0.0f-rule->radial_acceleration)*game_time_step())/tangent_speed,
											&tangent_velocity);
										vector3d_from_points3d((point3f const *)&tangent_velocity, (point3f const *)&radial_change, &radial_change);
									}
									else
										vector3d_from_points3d((point3f const *)&tangent_velocity, (point3f const *)&radial_change, &radial_change);
								}
								if (!(peak_ratio > radial_ratio)) peak_ratio = radial_ratio;
								has_response = true;
							}
							vector3f_add(&velocity_change, &radial_change, &velocity_change);
						}
					}

					// The forward response acts along the marker's axis.
					if (rule->forward_acceleration != 0.0f && rule->forward_speed_limit != 0.0f)
					{
						vector3f const *forward = &marker.matrix.forward;
						real forward_i = marker.matrix.forward.i;
						real forward_j = marker.matrix.forward.j;
						real forward_ratio;
						// Forward acceleration uses a fixed distance of 10000 regardless of the body position.
						real forward_step = physlib_phantom_compute_velocity_change(true, scale_by_mass,
							physlib_component_rigid_body_mass_get(target_index, other),
							k_phantom_forward_distance, rule->forward_acceleration * force_scale, dot3f(&linear_velocity, forward),
							rule->forward_speed_limit, rule->target_distance, rule->distance_exponent, bypass_linear_stopping_test, &forward_ratio);
						vector3f forward_change;
						vector3f_assign(&forward_change, forward_i * forward_step, forward_j * forward_step, forward->k * forward_step);
						vector3f_add(&velocity_change, &forward_change, &velocity_change);
						if (!(peak_ratio > forward_ratio)) peak_ratio = forward_ratio;
						has_response = true;
					}
					if (cancel_gravity) velocity_change.k += game_time_step() * physics_gravity_get();
					other->rigid_body_linear_velocity_change(target_index, &velocity_change);

					// Alignment turns the body toward the marker's orientation and damps spin off the turn axis.
					if (!TEST_FIELD_BIT(other->is_rotation_locked))
					{
						if (rule->alignment_marker_name != _string_id_default)
							object_marker_get(component->object_index, rule->alignment_marker_name, &marker);
						vector3f angular_change = *g_real_math_zero_vector3d;
						if (rule->alignment_strength != 0.0f && rule->angular_speed_limit != 0.0f)
						{
							real spin_ratio;
							// The marker rotation times the inverse body rotation gives the turn needed for alignment.
							transform4x3f body_transform;
							other->rigid_body_matrix_get(pair->body_index, &body_transform);
							matrix3x3_swap_rows_and_columns(&body_transform.rotation, &body_transform.rotation);
							matrix3x3 relative_rotation;
							quaternionf alignment;
							quaternion_from_matrix3x3(
								matrix3x3_concatenate(&marker.matrix.rotation, &body_transform.rotation, &relative_rotation), &alignment);
							vector3f alignment_axis;
							real alignment_angle;
							quaternion_get_angle_and_axis(&alignment, &alignment_angle, &alignment_axis);
							real spin_speed = vector3f_dot_product_double(&alignment_axis, &angular_velocity);
							real spin_step = physlib_phantom_compute_velocity_change(true, scale_by_mass,
								physlib_component_rigid_body_mass_get(pair->body_index, other),
								alignment_angle, rule->alignment_strength * force_scale, spin_speed, rule->angular_speed_limit, 0.0f,
								rule->angle_exponent, bypass_angular_stopping_test, &spin_ratio);
							vector3f_scale(&alignment_axis, spin_step, &angular_change);
							vector3f off_axis_spin;
							vector3f_scale(&alignment_axis, spin_speed, &off_axis_spin);
							vector3d_from_points3d((point3f const *)&off_axis_spin, (point3f const *)&angular_velocity, &off_axis_spin);
							vector3f_limit_length(&off_axis_spin, game_time_step() * rule->alignment_strength);
							vector3f_scale(&off_axis_spin, -1.0f, &off_axis_spin);
							vector3f_add(&angular_change, &off_axis_spin, &angular_change);
							if (!(peak_ratio > spin_ratio)) peak_ratio = spin_ratio;
							has_response = true;
						}
						angular_velocity.i = angular_velocity.i + angular_change.i;
						angular_velocity.j = angular_velocity.j + angular_change.j;
						angular_velocity.k = angular_velocity.k + angular_change.k;
						physlib_component_rigid_body_angular_velocity_set(pair->body_index, other, &angular_velocity);
					}
					continue;
				}
			}
			// Removal moves the last pair into this slot. The next iteration checks that pair.
			component->phantom_overlaps->remove_at(overlap_index);
			--overlap_index;
		}
	}
	if (component->phantom_overlaps && !component->phantom_overlaps->size)
	{
		delete component->phantom_overlaps;
		component->phantom_overlaps = NULL;
	}

	// The largest qualifying fraction sets the component's target speed ratio.
	// Each level ranges from 0 to 255. Its step is the number of ticks in half a second.
	long activity_step = real_round_to_integer((real)g_game_time_globals->ticks_per_second * 0.5f);
	long ratio_step = real_round_to_integer((real)g_game_time_globals->ticks_per_second * 0.5f);
	long activity = component->phantom_activity;
	long speed_ratio = component->phantom_speed_ratio;
	if (has_response)
	{
		real limited_ratio = peak_ratio < 0.0f ? 0.0f : peak_ratio > 1.0f ? 1.0f : peak_ratio;
		long target_ratio = (long)(limited_ratio * k_phantom_level_scale);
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
	component->phantom_activity =
		(byte)(activity < 0 ? 0 : activity > k_phantom_level_max ? k_phantom_level_max : activity);
	component->phantom_speed_ratio =
		(byte)(speed_ratio < 0 ? 0 : speed_ratio > k_phantom_level_max ? k_phantom_level_max : speed_ratio);
	if (enabled) component->flags |= k_physlib_component_phantoms_active_flag;
	else component->flags &= ~k_physlib_component_phantoms_active_flag;
}
