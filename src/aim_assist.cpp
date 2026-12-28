// @flags /O2 /arch:SSE /Gr
/* Aim assistance rates targets by angle and distance to guide the player's turn and shots. Start at
   player_find_aim_target for the view and player_adjust_shot_direction for a shot.
   A model can mark one or more places to aim. Each marker gives a position and facing.
   A biped also supplies a capsule, a line segment with a radius and rounded ends. */
#include "collision_flags.h"
#include "collision_result.h"
#include "data_array.h"
#include "tag_links.h"
#include "object_datum.h"
#include "object_lifecycle.h"
#include "player_datum.h"
#include "unit_record.h"
#include "units.h"
#include "vehicle_tag_definition.h"
#include "game_loop.h"
#include "object_kinds.h"
#include "object_search_marks.h"
#include "object_tag_definitions.h"
#include "model_tag.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "base_definitions.h"
#include "globals.h"
#include "aim_assist.h"
#include "player_control_gamepad_input.h"
#include "unit_aim_target.h"
#include "havok_components.h"
#include "mouse_aim.h"
#include "object_markers.h"
#include "vector_products.h"

#include "actor_behavior_command_script.h"
#include "bipeds.h"
#include "object_queries.h"
#include "simulation_entity_create.h"
#include "biped_airborne.h"
#include "moving_platform_velocity.h"
#include "clamped_arccosine.h"
#include "weapons.h"
#include "unit_object_type.h"
#include "game_allegiances.h"
#include "structure_cluster_portals.h"
#include "collision_queries.h"
#include "structure_location.h"
#include "camera_modes.h"
#include "vector_basis_and_quaternion.h"
#include "port_differences.h"

enum
{
	_weapon_tracking_lock_on = 1,
	_weapon_tracking_homing = 2,
	k_target_marker_limit = 2,
	k_aim_assist_candidate_limit = 64,
	k_object_partition_colliding_mask = 1
};

#define k_object_visibility_hidden_flag (1 << _object_hidden_bit)
#define k_unit_uses_player_aim_assist_scale_bit 19
#define k_unit_no_aim_assist_bit 21
#define k_vehicle_aim_assist_without_team_bit 21
#define k_weapon_aim_assist_requires_zoom_bit 5
// The turn calculation tests this bit, but aim_assist_get_weapon_limits never sets it.
#define k_aim_limits_force_full_turn_flag 2
#define k_aim_limits_tracking_lock_on_flag 8
#define k_aim_limits_tracking_homing_flag 0x10
#define k_aim_limits_ready_to_lock_on_flag 0x20
#define k_candidate_can_lock_on_flag 1
#define k_candidate_can_home_flag 2
#define k_biped_allows_lock 1
// Either homing bit qualifies here (2 while shielded, 4 always). weapon_charged_shot_can_track tests the shield later.
#define k_biped_homing_mask 6
#define k_marker_homing_mask (k_marker_tracks_with_shield | k_marker_tracks_always)
#define k_minimum_aim_capsule_radius 0.0001f
#define k_minimum_aim_planar_distance_squared 0.0001f
#define k_untrackable_score_penalty 0.5f
#define k_shot_view_ray_length 128.0f

/* The comparison skips the geometry and reads only the low byte of the tracking flags
   in s_sort_candidate_view. */
struct s_sort_element
{
	long object_index;
	byte marker_and_geometry[0x24];
	byte is_nonhostile;
	byte padding_offset_and_direction[0x1b];
	real distance;
	real angle;
	real primary_score;
	real secondary_score;
	real turn_score;
	byte tracking_flags;
};

// The pool lookups here stay written out to match the original's code.
// Each header points to the common start of the record. Its type selects the unit or biped fields that follow.
#define OBJECT_HEADER(index) (&((s_object_header_datum *)g_object_headers->data)[(index) & k_record_pool_index_mask])

s_aim_assist_weapon_limits const *g_aim_assist_sort_settings;

// Returns true for a biped, vehicle or machine that is neither hidden nor pending deletion.
// Units must have camouflage strength below 1. The line of sight is checked separately.
// @retail 0x1a58b0
bool aim_assist_object_can_be_target(long object_index)
{
	s_object_header_datum *header = (s_object_header_datum *)(g_object_headers->data +
		(object_index & k_record_pool_index_mask) * sizeof(s_object_header_datum));
	s_object_common_datum *object = header->object;

	if (((1 << header->type) & (k_object_unit_mask | k_object_machine_flag)) &&
		!(header->flags & k_object_header_pending_deletion) && !(object->object_flags & k_object_visibility_hidden_flag))
	{
		if (!((1 << header->type) & k_object_unit_mask) || 1.0f > ((s_unit_record *)object)->camouflage_strength)
			return true;
	}
	return false;
}

void capsule_find_point_nearest_line(vector3f const *capsule_axis, vector3f const *line_direction, point3f *out, point3f const *line_origin, point3f const *capsule_origin, real radius);

/* Returns true when it writes to out the point in the biped's aim capsule nearest the line
   from origin along the unit vector direction. A radius of 0.0001 or less leaves out unchanged
   and returns false. */
// @retail 0x1a62e0
bool aim_assist_get_biped_point(long object_index, point3f const *origin, vector3f const *direction, point3f *out)
{
	point3f bottom;
	vector3f axis;
	real radius;
	bool result = false;
	biped_get_autoaim_capsule(&bottom, &axis, object_index, &radius);
	if (radius > k_minimum_aim_capsule_radius)
	{
		capsule_find_point_nearest_line(&axis, direction, out, origin, &bottom, radius);
		result = true;
	}
	return result;
}

// Finds the point of a capsule nearest to a line: the nearest point of its axis, moved toward the line by at
// most the radius. The capsule runs from capsule_origin along capsule_axis; the line runs from line_origin
// along the unit vector line_direction.
// @retail 0x1a6340
void capsule_find_point_nearest_line(vector3f const *capsule_axis, vector3f const *line_direction, point3f *out, point3f const *line_origin, point3f const *capsule_origin, real radius)
{
	vector3f axis_line_cross;
	cross3f(capsule_axis, line_direction, &axis_line_cross);
	real cross_length_squared = axis_line_cross.i * axis_line_cross.i + axis_line_cross.k * axis_line_cross.k + axis_line_cross.j * axis_line_cross.j;

	// Parallel lines have no unique closest pair. The capsule base works in that case.
	if (cross_length_squared > 0.0f)
	{
		vector3f origin_offset;
		vector3d_from_points3d(capsule_origin, line_origin, &origin_offset);
		vector3f offset_line_cross;
		cross3f(&origin_offset, line_direction, &offset_line_cross);
		real axis_fraction = offset_line_cross.j * axis_line_cross.j;
		axis_fraction += offset_line_cross.k * axis_line_cross.k;
		axis_fraction += offset_line_cross.i * axis_line_cross.i;
		axis_fraction /= cross_length_squared;

		axis_fraction = 0.0f > axis_fraction ? 0.0f : axis_fraction > 1.0f ? 1.0f : axis_fraction;
		out->x = capsule_axis->i * axis_fraction + capsule_origin->x;
		out->y = axis_fraction * capsule_axis->j + capsule_origin->y;
		out->z = capsule_axis->k * axis_fraction + capsule_origin->z;
	}
	else
	{
		*out = *capsule_origin;
	}

	// The closest point lies at most one radius from the axis toward the line.
	real delta_x = out->x - line_origin->x;
	real delta_z = out->z - line_origin->z;
	real delta_y = out->y - line_origin->y;
	real dot = line_direction->k * delta_z;
	dot += line_direction->i * delta_x;
	dot += delta_y * line_direction->j;
	real negative_dot = 0.0f - dot;
	vector3f perpendicular;

	perpendicular.i = line_direction->i * negative_dot + delta_x;
	perpendicular.j = negative_dot * line_direction->j + delta_y;
	perpendicular.k = line_direction->k * negative_dot + delta_z;
	real perpendicular_length_squared = perpendicular.k * perpendicular.k + perpendicular.j * perpendicular.j + perpendicular.i * perpendicular.i;

	if (perpendicular_length_squared > radius * radius)
	{
		scale_vector_by_double(&perpendicular, radius / sqrt(perpendicular_length_squared), &perpendicular);
	}
	out->x = out->x - perpendicular.i;
	out->y = out->y - perpendicular.j;
	out->z = out->z - perpendicular.k;
}

// Finds the point of a sphere nearest to a line: the center moved toward the line by at most the radius.
// The line runs from line_origin along the unit vector line_direction.
// @retail 0x1a65b0
void sphere_find_point_nearest_line(vector3f const *line_direction, point3f *out, point3f const *center, point3f const *line_origin, real radius)
{
	*out = *center;

	vector3f delta;
	vector3d_from_points3d(line_origin, out, &delta);
	real dot = line_direction->j * delta.j;
	dot += line_direction->i * delta.i;
	dot += line_direction->k * delta.k;
	real negative_dot = 0.0f - dot;
	vector3f perpendicular;

	perpendicular.i = line_direction->i * negative_dot + delta.i;
	perpendicular.j = line_direction->j * negative_dot + delta.j;
	perpendicular.k = line_direction->k * negative_dot + delta.k;
	real perpendicular_length_squared = perpendicular.k * perpendicular.k + perpendicular.j * perpendicular.j + perpendicular.i * perpendicular.i;

	if (perpendicular_length_squared > radius * radius)
	{
		scale_vector_by_double(&perpendicular, radius / sqrt(perpendicular_length_squared), &perpendicular);
	}
	out->x = out->x - perpendicular.i;
	out->y = out->y - perpendicular.j;
	out->z = out->z - perpendicular.k;
}

// Orders two aiming candidates best first by primary shot strength, secondary shot strength and turn strength.
// Ties favor the shorter distance, then the smaller angle, then an enemy, then the lower object slot.
// For comparison only, the primary score loses 0.5 for each missing flag required by lock-on
// readiness or homing. A negative result puts a first. A positive result puts b first.
// @retail 0x1a66f0
int __cdecl aim_assist_candidate_compare(s_sort_element const *a, s_sort_element const *b)
{
	real score_a = a->primary_score;
	real score_b = b->primary_score;

	// Penalize targets the primary weapon cannot track.
	if (g_aim_assist_sort_settings)
	{
		dword flags = g_aim_assist_sort_settings->flags;

		if (flags & k_aim_limits_ready_to_lock_on_flag)
		{
			if (!(a->tracking_flags & k_candidate_can_lock_on_flag))
				score_a -= k_untrackable_score_penalty;
			if (!(b->tracking_flags & k_candidate_can_lock_on_flag))
				score_b -= k_untrackable_score_penalty;
		}
		if (flags & k_aim_limits_tracking_homing_flag)
		{
			if (!(a->tracking_flags & k_candidate_can_home_flag))
				score_a -= k_untrackable_score_penalty;
			if (!(b->tracking_flags & k_candidate_can_home_flag))
				score_b -= k_untrackable_score_penalty;
		}
	}

	// Shot assistance takes priority over help turning the view.
	if (score_a > score_b)
		return -1;
	if (score_b > score_a)
		return 1;
	if (a->secondary_score > b->secondary_score)
		return -1;
	if (b->secondary_score > a->secondary_score)
		return 1;
	if (a->turn_score > b->turn_score)
		return -1;
	if (b->turn_score > a->turn_score)
		return 1;
	// Prefer closer targets, then smaller turns, then enemies.
	if (b->distance > a->distance)
		return -1;
	if (a->distance > b->distance)
		return 1;
	if (b->angle > a->angle)
		return -1;
	if (a->angle > b->angle)
		return 1;
	if (!a->is_nonhostile && b->is_nonhostile)
		return -1;
	if (a->is_nonhostile && !b->is_nonhostile)
		return 1;
	return (a->object_index & k_record_pool_index_mask) - (b->object_index & k_record_pool_index_mask);
}

// Tells whether the player's unit sits in a seat of its parent; also true when there is no unit.
// @retail 0x1a6d30
bool __fastcall player_is_seated_or_has_no_unit(long player_index)
{
	bool result = true;
	long unit_index = ((s_player_datum *)g_player_records->data)[player_index & k_record_pool_index_mask].unit_index;

	if (unit_index != NONE)
	{
		s_unit_record *unit = (s_unit_record *)OBJECT_HEADER(unit_index)->object;

		if (unit->parent_index == NONE || unit->parent_seat_index == NONE)
			result = false;
	}
	return result;
}

// A walking biped's s_walker_state starts in the last four bytes of s_biped_record,
// with the first component of its platform velocity. Only the support and ground normal matter here.
struct s_surface_unit_view : s_biped_record
{
	real platform_velocity_j;
	real platform_velocity_k;
	long last_input_tick;
	vector3f input;
	long support_component_index;
	long support_rigid_body_index;
	transform4x3f matrix;
	long cleared_with_material;
	long support_object_index;
	short ground_material_index;
	byte walk_ticks;
	byte unused_by_walking;
	vector3f ground_normal;
};

CHECK_OFFSET(s_surface_unit_view, support_rigid_body_index, 0x40c);
CHECK_OFFSET(s_surface_unit_view, support_object_index, 0x448);
CHECK_OFFSET(s_surface_unit_view, ground_normal, 0x450);

// Writes the vector scaled along all three axes.
PRIVATE __forceinline void vector3f_multiply_scalar(vector3f const *vector, real scalar, vector3f *result)
{
	result->i = vector->i * scalar;
	result->j = vector->j * scalar;
	result->k = vector->k * scalar;
}

// Gets the root object's velocity. For an unattached walking biped neither at rest nor
// considered airborne, it removes the component along the ground normal.
// @retail 0x1a68a0
void aim_assist_get_object_velocity(long object_index, vector3f *velocity)
{
	s_object_header_datum *header = OBJECT_HEADER(object_index);
	if (((1 << header->type) & k_object_biped_flag))
	{
		s_surface_unit_view *unit = (s_surface_unit_view *)header->object;
		if (unit->parent_index == NONE && !(unit->motion_state_flags & k_motion_at_rest) &&
			unit->physics_mode == _biped_physics_walking && !biped_is_airborne(object_index))
		{
			struct s_support_velocity_scratch
			{
				vector3f reference_velocity;
				point3f sample_point;
				vector3f platform_velocity;
			};
			s_support_velocity_scratch scratch;
			scratch.reference_velocity = *g_real_math_zero_vector3d;
			if (!object_get_platform_velocity(object_index, &scratch.platform_velocity, false) && unit->support_object_index != NONE)
			{
				s_object_common_datum *support = (s_object_common_datum *)object_try_get(unit->support_object_index, NONE);
				if (support && support->havok_component_index != NONE)
				{
					s_havok_component *component = havok_component_get(support->havok_component_index);
					long body_index = unit->support_rigid_body_index;
					long clamped = body_index < 0 ? 0 : body_index > component->rigid_bodies.size - 1 ? component->rigid_bodies.size - 1 : body_index;
					if (clamped == body_index)
					{
						object_get_world_position(object_index, &scratch.sample_point);
						havok_component_rigid_body_point_velocity_get(&scratch.platform_velocity, body_index, component, &scratch.sample_point);
					}
				}
			}

			// The original looks up the support's velocity but leaves reference_velocity at zero.
			object_root_read_velocities(object_index, velocity, NULL);
			vector3f relative;
			vector3d_from_points3d(&scratch.reference_velocity.xyz, &velocity->xyz, &relative);
			vector3f const *normal = &unit->ground_normal;
			real projection = dot3f(normal, &relative);
			vector3f projected;
			vector3f_multiply_scalar(normal, projection, &projected);
			velocity->i -= projected.i;
			velocity->j -= projected.j;
			velocity->k -= projected.k;
			return;
		}
	}
	object_root_read_velocities(object_index, velocity, NULL);
}

// The marker casts expose two fields left unnamed in s_model_target, the turn score scale and tracking distance.
struct s_target_marker
{
	long marker_name;
	real radius;
	real maximum_facing_angle;
	short damage_region_index;
	byte unknown0e[2];
	real turn_score_scale; // Zero excludes the marker from the candidate list.
	dword flags;
	real tracking_range;
};

CHECK_SIZE(s_target_marker, sizeof(s_model_target));
CHECK_OFFSET(s_target_marker, damage_region_index, offsetof(s_model_target, damage_region_index));
CHECK_OFFSET(s_target_marker, turn_score_scale, 0x10);
CHECK_OFFSET(s_target_marker, tracking_range, 0x18);

/* Returns true if it finds the stored object and any requested marker transform.
   k_aim_requires_target blocks lookup. Marker index NONE targets the object itself
   and writes only the indices. Otherwise success gives a definition and one or two
   transforms. An empty marker name falls back to the first node.
   Marker lookup can fail after writing the indices and definition. */
// @retail 0x1a6bf0
bool aim_target_get_marker(s_unit_aim_target const *target, long *object_index,
	long *marker_index, s_target_marker **definition, transform4x3f *first,
	transform4x3f *second, bool *has_second)
{
	bool result = false;
	long target_object_index = target->target_object_index;

	if (target_object_index != NONE && object_try_get_bounded(target_object_index, NONE) && !(target->aim_flags_low & k_aim_requires_target))
	{
		*object_index = target_object_index;
		*marker_index = target->target_marker_index;
		if (*marker_index == NONE)
			result = true;
		else
		{
			long object_definition = OBJECT_HEADER(*object_index)->object->definition_index;
			long model_tag = ((s_object_definition *)g_tag_instances[object_definition & k_tag_index_mask].bytes)->model_tag_index;
			if (model_tag != NONE)
			{
				s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_tag & k_tag_index_mask].bytes;
				if (*marker_index >= 0 && *marker_index < model->target_count)
				{
					s_object_marker markers[k_target_marker_limit];
					*definition = (s_target_marker *)&model->targets[*marker_index];
					// Reading through the saved pointer avoids a second target lookup.
					long marker_name = (*definition)->marker_name;
					long marker_object = *object_index;
					long count = object_find_markers(marker_object, marker_name, markers, k_target_marker_limit, false);
					if (count)
					{
						*first = markers[0].matrix;
						result = true;
						if (count == k_target_marker_limit)
						{
							*second = markers[1].matrix;
							*has_second = true;
						}
						else
							*has_second = false;
					}
				}
			}
		}
	}
	return result;
}

/* The scores measure assistance for each weapon and for turning the view.
   For filtering and ranking, bit 0 allows lock-on to the candidate and bit 1 allows
   shots to home in on it. The weapon checks tracking separately. */
struct s_sort_candidate_view
{
	long object_index;
	long marker_index;
	point3f point;
	real radius;
	vector3f facing;
	real maximum_facing_angle;
	bool is_nonhostile;
	byte padding_before_offset[3];
	vector3f offset;
	vector3f direction;
	real distance;
	real angle;
	real primary_score;
	real secondary_score;
	real turn_score;
	dword flags;
	real tracking_range;
};

CHECK_OFFSET(s_sort_element, is_nonhostile, offsetof(s_sort_candidate_view, is_nonhostile));
CHECK_OFFSET(s_sort_element, distance, offsetof(s_sort_candidate_view, distance));
CHECK_OFFSET(s_sort_element, tracking_flags, offsetof(s_sort_candidate_view, flags));

// Each weapon tag (the weapon's definition in the map) supplies angles and ranges for shots and turning.
// weapon_zoom_level_to_scale reads the zoom fields through s_weapon_definition. That record leaves
// the five aim settings after them unnamed.
struct s_aim_assist_weapon_definition
{
	s_item_definition item;
	dword flags;
	byte unknown130[0x1fe - 0x130];
	short zoom_level_count;
	real zoom_magnification_minimum;
	real zoom_magnification_maximum;
	real shot_angle;
	real shot_range;
	real turn_angle;
	real turn_range;
	real outer_angle;
	byte unknown21c[0x294 - 0x21c];
	short tracking_mode; // _weapon_tracking_lock_on or _weapon_tracking_homing for tracking weapons.
};

CHECK_OFFSET(s_aim_assist_weapon_definition, flags, 0x12c);
CHECK_OFFSET(s_aim_assist_weapon_definition, zoom_level_count, 0x1fe);
CHECK_OFFSET(s_aim_assist_weapon_definition, shot_angle, 0x208);
CHECK_OFFSET(s_aim_assist_weapon_definition, shot_range, 0x20c);

#define WEIGHT_MAX(a, b) ((a) > (b) ? (a) : (b))

/* Reads the pool's data pointer again at each lookup. Written this way to match the original's code. */
#define WEIGHT_OBJECT_HEADER(index) (&((s_object_header_datum *)((s_record_pool volatile *)g_object_headers)->data)[(index) & k_record_pool_index_mask])

// Returns true when it fills the unit's shot, turn and tracking limits.
// Requires a unit, a primary weapon and a zoom level if that weapon requires zoom.
// Unsupported zoom levels use a scale of 1. Both weapons share the larger turn and outer limits.
// @retail 0x1a50a0
bool aim_assist_get_weapon_limits(long unit_index, short zoom_level, s_aim_assist_weapon_limits *limits)
{
	bool result = false;
	if (unit_index != NONE)
	{
		s_unit_record *unit = (s_unit_record *)WEIGHT_OBJECT_HEADER(unit_index)->object;
		short primary_slot = unit->current_weapon_index;
		if (primary_slot != NONE)
		{
			long weapon_index = unit->weapon_object_indices[primary_slot];
			if (weapon_index != NONE)
			{
				s_aim_assist_weapon_definition *definition = (s_aim_assist_weapon_definition *)g_tag_instances[
					WEIGHT_OBJECT_HEADER(weapon_index)->object->definition_index & k_tag_index_mask].bytes;
				if (zoom_level != NONE || !(bool)((definition->flags >> k_weapon_aim_assist_requires_zoom_bit) & 1))
				{
					// The weapon's zoom magnification divides the angles and multiplies the ranges.
					real scale = weapon_zoom_level_to_scale(weapon_index, zoom_level);
					real inverse_scale = 1.0f / scale;
					limits->primary_angle = definition->shot_angle * inverse_scale;
					limits->primary_range = definition->shot_range * scale;
					limits->scaled_angle = definition->turn_angle * inverse_scale;
					limits->scaled_range = definition->turn_range * scale;
					real outer_angle = WEIGHT_MAX(definition->outer_angle, definition->shot_angle) * inverse_scale;
					limits->outer_angle = outer_angle;

					// An idle lock-on trigger takes precedence even if another trigger is tracking.
					limits->flags = 0;
					limits->default_tracking_range = 0.0f;
					if (weapon_is_ready_to_track(weapon_index))
					{
						if (definition->tracking_mode == _weapon_tracking_lock_on)
						{
							limits->flags = k_aim_limits_ready_to_lock_on_flag;
							limits->default_tracking_range = limits->primary_range;
						}
					}
					else if (weapon_is_tracking_target(weapon_index))
					{
						if (definition->tracking_mode == _weapon_tracking_lock_on)
						{
							limits->flags = k_aim_limits_tracking_lock_on_flag;
							limits->default_tracking_range = limits->primary_range;
						}
						else if (definition->tracking_mode == _weapon_tracking_homing)
						{
							limits->flags = k_aim_limits_tracking_homing_flag;
							limits->default_tracking_range = limits->primary_range;
						}
					}

					// The second weapon can extend the reach of turn assistance.
					// The original looks up the unit again after checking the primary weapon.
					unit = (s_unit_record *)WEIGHT_OBJECT_HEADER(unit_index)->object;
					short secondary_slot = unit->secondary_weapon_index;
					if (secondary_slot != NONE && unit->weapon_object_indices[secondary_slot] != NONE)
					{
						long secondary_index = unit->weapon_object_indices[secondary_slot];
						definition = (s_aim_assist_weapon_definition *)g_tag_instances[
							WEIGHT_OBJECT_HEADER(secondary_index)->object->definition_index & k_tag_index_mask].bytes;
						scale = weapon_zoom_level_to_scale(secondary_index, zoom_level);
						inverse_scale = 1.0f / scale;
						// Only the secondary shot score ignores zoom.
						limits->secondary_angle = definition->shot_angle;
						limits->secondary_range = definition->shot_range;
						limits->scaled_angle = WEIGHT_MAX(limits->scaled_angle, definition->turn_angle * inverse_scale);
						limits->scaled_range = WEIGHT_MAX(limits->scaled_range, definition->turn_range * scale);
						limits->outer_angle = WEIGHT_MAX(outer_angle, WEIGHT_MAX(definition->outer_angle, definition->shot_angle) * inverse_scale);
					}
					else
					{
						limits->secondary_angle = 0.0f;
						limits->secondary_range = 0.0f;
					}
					result = true;
				}
			}
		}
	}
	return result;
}

#undef WEIGHT_OBJECT_HEADER
#undef WEIGHT_MAX

bool aim_assist_vehicle_is_valid(long object_index, long excluded_index, short team, bool *is_nonhostile);
bool vehicle_check_riders_allegiance(long object_index, short team, bool *is_nonhostile);

// Returns true if the object passes the exclusion and unit checks for aim assistance.
// Rejects the excluded object and units with depleted bodies or the no-aim-assist flag (bit 21).
// For accepted units, is_nonhostile tells whether the caller considers the unit friendly or neutral.
// Teamless bipeds count as hostile. Teamless vehicles use aim_assist_vehicle_is_valid.
// @retail 0x1a5910
bool __stdcall aim_assist_target_is_valid(long object_index, long excluded_index, short team, bool *is_nonhostile)
{
	bool result;
	*is_nonhostile = false;
	if (object_index != excluded_index)
		result = true;
	else
		result = false;
	if (result)
	{
		s_object_header_datum *header = OBJECT_HEADER(object_index);
		if ((1 << header->type) & k_object_unit_mask)
		{
			s_unit_record *object = (s_unit_record *)header->object;
			s_unit_definition *definition;
			s_unit_definition **definition_reference = &definition;
			/* Written this way to match the original's code. */
			*definition_reference = (s_unit_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
			short object_team = object->team;
			result = !(bool)object->body_depleted && !(bool)((definition->unit.flags >> k_unit_no_aim_assist_bit) & 1);
			if (result)
			{
				if (((1 << object->object_type) & k_object_vehicle_flag) && object_team == NONE)
					result = aim_assist_vehicle_is_valid(object_index, excluded_index, team, is_nonhostile);
				else
					*is_nonhostile = !game_is_team_hostile(team, object_team);
			}
		}
	}
	return result;
}

// Returns true if a teamless vehicle qualifies as a target. Its definition can mark it hostile.
// A vehicle that forms part of a parent unit (object_flags bit 26) otherwise inherits its eligibility
// and allegiance. Next come rider checks on the vehicle and its direct parts, stopping at the first match.
// @retail 0x1a59f0
bool aim_assist_vehicle_is_valid(long object_index, long excluded_index, short team, bool *is_nonhostile)
{
	s_object_common_datum *object = OBJECT_HEADER(object_index)->object;
	s_vehicle_tag_definition *definition = (s_vehicle_tag_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	*is_nonhostile = false;
	if ((bool)((definition->flags >> k_vehicle_aim_assist_without_team_bit) & 1))
		return true;
	if (object->parent_index != NONE && (bool)((object->object_flags >> (long)_object_variant_child_bit) & 1))
	{
		long parent_index = object->parent_index;
		if ((1 << OBJECT_HEADER(parent_index)->type) & k_object_unit_mask)
			return aim_assist_target_is_valid(parent_index, excluded_index, team, is_nonhostile);
	}
	if (vehicle_check_riders_allegiance(object_index, team, is_nonhostile))
		return true;
	long child_index = object->first_child_index;
	while (child_index != NONE)
	{
		object = OBJECT_HEADER(child_index)->object;
		if ((bool)((object->object_flags >> (long)_object_variant_child_bit) & 1) && ((1 << object->object_type) & k_object_unit_mask))
		{
			if (vehicle_check_riders_allegiance(child_index, team, is_nonhostile))
				return true;
		}
		child_index = object->next_sibling_index;
	}
	return false;
}

/* Returns the object's header.
   The optimization is off here to match the original's code. */
#pragma optimize("g", off)
PRIVATE __forceinline s_object_header_datum *object_table_get_entry(long object_index)
{
	long table_index = object_index & k_record_pool_index_mask;
	byte *headers = (byte *)g_object_headers->data;
	return (s_object_header_datum *)(headers + table_index * sizeof(s_object_header_datum));
}
#pragma optimize("", on)

// Returns true if a hostile rider occupies any seat or a nonhostile rider occupies a nonboarding seat.
// The latter sets is_nonhostile and ends the search, even if a hostile rider came first.
// Ignore nonhostile riders in boarding seats.
// @retail 0x1a5b00
bool vehicle_check_riders_allegiance(long object_index, short team, bool *is_nonhostile)
{
	// The unused offset and the separate lookup match the original's code.
	long object_offset = (object_index & k_record_pool_index_mask) * sizeof(s_object_header_datum);
	s_unit_definition *definition = (s_unit_definition *)g_tag_instances[
		object_table_get_entry(object_index)->object->definition_index & k_tag_index_mask].bytes;
	bool result = false;
	s_unit_child_iterator iterator;
	*is_nonhostile = false;
	iterator.object_index = object_index;
	iterator.unit_index = NONE;
	iterator.seat_index = NONE;
	iterator.next_index = object_table_get_entry(object_index)->object->first_child_index;
	while (attached_unit_iterator_next(&iterator))
	{
		s_unit_record *occupant = (s_unit_record *)object_table_get_entry(iterator.unit_index)->object;
		if (iterator.seat_index != NONE)
		{
			if (!game_is_team_hostile(team, occupant->team))
			{
				if (!TEST_FIELD_BIT(((s_unit_seat_definition *)definition->unit.seats.address)
					[iterator.seat_index].flags.is_boarding_seat))
				{
					result = true;
					*is_nonhostile = result;
					goto done;
				}
			}
			else
				result = true;
		}
	}
done:
	return result;
}

// Returns true if it finds the point nearest the aim line and records its direction, distance and angle.
// One marker defines a sphere. Two define a capsule. Without a marker, only a biped's aim capsule qualifies.
// Offsets shorter than 0.0001 give zero distance and an unnormalized direction.
// @retail 0x1a5e40
bool aim_assist_candidate_build(long object_index, bool is_nonhostile, long marker_index, s_target_marker const *marker,
	transform4x3f const *first, transform4x3f const *second,
	point3f const *origin, vector3f const *direction, s_sort_candidate_view *candidate)
{
	s_object_common_datum *object = OBJECT_HEADER(object_index)->object;
	bool result = false;
	candidate->object_index = object_index;
	candidate->marker_index = marker_index;
	candidate->tracking_range = 0.0f;
	candidate->flags = 0;
	if (marker_index == NONE)
	{
		// Only bipeds supply an aim point without a marker.
		if (!((1 << object->object_type) & k_object_biped_flag))
			goto done;
		if (!aim_assist_get_biped_point(object_index, origin, direction, &candidate->point))
			goto done;
		s_biped_definition *definition = (s_biped_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
		if (definition->biped.lock_on_data.flags & k_biped_allows_lock)
			candidate->flags |= k_candidate_can_lock_on_flag;
		else
			candidate->flags &= ~k_candidate_can_lock_on_flag;
		if (!(definition->biped.lock_on_data.flags & k_biped_homing_mask))
			candidate->flags &= ~k_candidate_can_home_flag;
		else
			candidate->flags |= k_candidate_can_home_flag;
		candidate->tracking_range = definition->biped.lock_on_data.lock_on_distance;
		candidate->radius = object->bounds_radius;
		candidate->maximum_facing_angle = 0.0f;
		result = true;
	}
	else
	{
		// Two markers stretch the target sphere into a capsule.
		if (second)
		{
			vector3f axis;
			vector3d_from_points3d(&first->position, &second->position, &axis);
			capsule_find_point_nearest_line(&axis, direction, &candidate->point, origin, &first->position, marker->radius);
		}
		else
			sphere_find_point_nearest_line(direction, &candidate->point, &first->position, origin, marker->radius);
		if (marker->flags & (int)k_marker_allows_lock)
			candidate->flags |= k_candidate_can_lock_on_flag;
		else
			candidate->flags &= ~k_candidate_can_lock_on_flag;
		if (!(marker->flags & k_marker_homing_mask))
			candidate->flags &= ~k_candidate_can_home_flag;
		else
			candidate->flags |= k_candidate_can_home_flag;
		candidate->tracking_range = marker->tracking_range;
		candidate->radius = marker->radius;
		candidate->maximum_facing_angle = marker->maximum_facing_angle;
		candidate->facing = first->forward;
		result = true;
	}
	if (result)
	{
		// Measure the turn from the current aim to that point.
		vector3d_from_points3d(origin, &candidate->point, &candidate->offset);
		candidate->direction = candidate->offset;
		candidate->distance = vector3f_normalize_get_length(&candidate->direction);
		candidate->is_nonhostile = is_nonhostile;
		real cosine = dot3f(&candidate->direction, direction);
		candidate->angle = arccosine_clamped(-1.0f > cosine ? -1.0f : cosine > 1.0f ? 1.0f : cosine);
	}
done:
	return result;
}

// Scores a candidate and returns true if it qualifies for the target list.
// Rejects a zero scale, a marker facing too far away or a target that fails an active lock-on test.
// aim_assist_get_falloff gives the strengths from angle and distance. A nonzero scale
// multiplies only the turn strength. Both shot strengths keep their original values.
// A hostile target needs at least one nonzero strength. A nonhostile target qualifies only
// where the primary shot would get full strength, but keeps all three strengths at zero.
// @retail 0x1a60f0
bool aim_assist_candidate_score(s_sort_candidate_view *candidate, s_aim_assist_weapon_limits const *limits, real scale)
{
	bool result = true;
	// Some targets require the first marker to face the aim origin.
	if (candidate->maximum_facing_angle > 0.0f)
	{
		vector3f reversed_direction;
		reversed_direction.i = 0.0f - candidate->direction.i;
		reversed_direction.j = 0.0f - candidate->direction.j;
		reversed_direction.k = 0.0f - candidate->direction.k;
		real cosine = dot3f(&candidate->facing, &reversed_direction);
		cosine = -1.0f > cosine ? -1.0f : cosine > 1.0f ? 1.0f : cosine;
		if (!(arccosine_clamped(cosine) <= candidate->maximum_facing_angle))
			result = false;
	}
	if (result)
	{
		if (scale != 0.0f)
		{
			// Only lock-on rejects the whole target beyond tracking range.
			if (limits->flags & k_aim_limits_tracking_lock_on_flag)
			{
				if (!(candidate->flags & k_candidate_can_lock_on_flag) || candidate->distance >
					(candidate->tracking_range == 0.0f ? limits->default_tracking_range : candidate->tracking_range))
					result = false;
			}
			if ((candidate->flags & k_candidate_can_home_flag) && candidate->distance >
				(candidate->tracking_range == 0.0f ? limits->default_tracking_range : candidate->tracking_range))
				candidate->flags &= ~k_candidate_can_home_flag;
			if (result)
			{
				// Rate each weapon's shots and the player's turn separately.
				if (!candidate->is_nonhostile)
				{
					candidate->primary_score = aim_assist_get_falloff(candidate->angle, limits->primary_angle,
						candidate->distance, limits->primary_range);
					candidate->secondary_score = aim_assist_get_falloff(candidate->angle, limits->secondary_angle,
						candidate->distance, limits->secondary_range);
					candidate->turn_score = scale * aim_assist_get_falloff(candidate->angle, limits->scaled_angle,
						candidate->distance, limits->scaled_range);
					if (candidate->primary_score == 0.0f && candidate->secondary_score == 0.0f && candidate->turn_score == 0.0f)
						result = false;
				}
				else
				{
					// Nonhostile targets require full primary strength but contribute no assistance.
					real score = aim_assist_get_falloff(candidate->angle, limits->primary_angle,
						candidate->distance, limits->primary_range);
					candidate->primary_score = 0.0f;
					candidate->secondary_score = 0.0f;
					candidate->turn_score = 0.0f;
					if (score < 1.0f)
						result = false;
				}
			}
		}
		else
			result = false;
	}
	return result;
}

// The scale follows the first two weights in s_player_look_settings.
// That record leaves the scale unnamed, so the lookup uses this view.
struct s_candidate_scale_view
{
	real aim_slowdown;
	real aim_tracking;
	real aim_assist_scale;
};

CHECK_OFFSET(s_candidate_scale_view, aim_tracking, offsetof(s_player_look_settings, aim_tracking));
CHECK_OFFSET(s_candidate_scale_view, aim_assist_scale, 0x8);

// Returns the unit definition that determines whether the player settings scale assistance.
PRIVATE __forceinline s_unit_definition *object_get_targeting_definition(long object_index)
{
	s_object_common_datum *object = OBJECT_HEADER(object_index)->object;
	return (s_unit_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
}

// Adds qualifying aim points from the biped's capsule and then the model's markers. Returns the new total (up to 64).
// Bit 19 of unit.flags selects the aim assist scale from the player control settings.
// Each marker multiplies that scale by its own turn_score_scale.
// @retail 0x1a5c00
long aim_assist_add_object_candidates(s_aim_assist_weapon_limits const *limits, long object_index, bool is_nonhostile,
	point3f const *origin, vector3f const *direction, long count, s_sort_candidate_view *candidates)
{
	s_object_common_datum *object = OBJECT_HEADER(object_index)->object;
	s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	real scale = 1.0f;
	// The original checks the unit flags through a second definition lookup.
	if (((1 << object->object_type) & k_object_unit_mask) &&
		(bool)((object_get_targeting_definition(object_index)->unit.flags >> k_unit_uses_player_aim_assist_scale_bit) & 1))
		scale = ((s_candidate_scale_view *)g_globals_tag->player_control_settings)->aim_assist_scale;
	if (count < k_aim_assist_candidate_limit)
	{
		s_sort_candidate_view *first_candidate = &candidates[count];
		if (aim_assist_candidate_build(object_index, is_nonhostile, NONE, NULL, NULL, NULL,
			origin, direction, first_candidate) && aim_assist_candidate_score(first_candidate, limits, scale))
			count++;
	}
	long model_tag = definition->model_tag_index;
	if (model_tag != NONE)
	{
		s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_tag & k_tag_index_mask].bytes;
		for (long marker_index = 0; marker_index < model->target_count; marker_index++)
		{
			s_target_marker *marker = (s_target_marker *)&model->targets[marker_index];
			// Read through the saved pointer to match the original's code.
			long marker_name = marker->marker_name;
			s_object_marker markers[k_target_marker_limit];
			long marker_count = object_find_markers(object_index, marker_name, markers, k_target_marker_limit, false);
			if (marker_count != 0)
			{
				s_object_marker *second = marker_count == k_target_marker_limit ? &markers[1] : NULL;
				if (count < k_aim_assist_candidate_limit && aim_assist_candidate_build(object_index, is_nonhostile, marker_index, marker,
					&markers[0].matrix, second ? &second->matrix : NULL,
					origin, direction, &candidates[count]) &&
					aim_assist_candidate_score(&candidates[count], limits, marker->turn_score_scale * scale))
				{
					count++;
				}
			}
		}
	}
	return count;
}

/* Returns the squared length of delta. The cone test uses the displacement from the aim origin
   to the center of the object. */
PRIVATE inline real aim_assist_distance_squared(vector3f const *delta)
{
	real result = delta->i * delta->i;
	result += delta->j * delta->j;
	result += delta->k * delta->k;
	return result;
}

// Adds candidates from this object, later siblings and their descendants. Returns the new total.
// distance is the cone's axial length. cone_sine and cone_cosine describe its half-angle.
// Children require the parent to pass the object, cone and team checks. Scoring and line of sight
// for the parent do not decide whether the search reaches its children.
// @retail 0x1a56c0
long __stdcall aim_assist_add_object_tree(s_aim_assist_weapon_limits const *limits, long object_index,
	point3f const *origin, vector3f const *direction, real distance, real cone_sine,
	real cone_cosine, long excluded_index, short team, long count, s_sort_candidate_view *candidates)
{
	do
	{
		s_object_common_datum *object = OBJECT_HEADER(object_index)->object;
		bool is_nonhostile = false;
		if (aim_assist_object_can_be_target(object_index))
		{
			// The original looks up the object again for its bounding sphere.
			s_object_common_datum *bounds = OBJECT_HEADER(object_index)->object;
			real radius = bounds->bounds_radius;
			vector3f delta;
			vector3d_from_points3d(origin, &bounds->bounds_center, &delta);
			real projection = direction->j * delta.j;
			projection += direction->k * delta.k;
			projection += delta.i * direction->i;
			// The first two comparisons test the ends of the cone. The third tests its sloping wall.
			if (projection >= 0.0f - radius && projection <= radius + distance &&
				(radius * cone_sine * 2.0f + projection) * projection + radius * radius >=
				aim_assist_distance_squared(&delta) * cone_cosine * cone_cosine &&
				aim_assist_target_is_valid(object_index, excluded_index, team, &is_nonhostile))
			{
				count = aim_assist_add_object_candidates(limits, object_index, is_nonhostile, origin, direction, count, candidates);
				if (count >= k_aim_assist_candidate_limit)
					break;
				if (object->first_child_index != NONE)
				{
					count = aim_assist_add_object_tree(limits, object->first_child_index, origin, direction,
						distance, cone_sine, cone_cosine, excluded_index, team, count, candidates);
					if (count >= k_aim_assist_candidate_limit)
						break;
				}
			}
		}
		object_index = object->next_sibling_index;
	}
	while (object_index != NONE);
	return count;
}

short objects_find_in_clusters(long mask, short cluster_count, short const *clusters, short maximum, long *objects);

// Collects up to 64 aim candidates in clusters (map regions) reached by the aim cone and returns their count.
// The search follows portals (openings between clusters) from the origin's cluster. It also checks
// each player's unit or its topmost parent. Marks prevent adding the same root twice.
// @retail 0x1a54a0
long __stdcall aim_assist_collect_candidates(s_aim_assist_weapon_limits const *limits, short cluster_index,
	point3f const *origin, vector3f const *direction, long excluded_index, short team, s_sort_candidate_view *candidates)
{
	long candidate_count = 0;
	short clusters[k_maximum_clusters];
	long object_indices[k_object_capacity];

	// One search cone covers both weapons and the assistance that turns the view.
	real maximum_range = limits->primary_range >
		(limits->secondary_range > limits->scaled_range ? limits->secondary_range : limits->scaled_range) ?
		limits->primary_range :
		(limits->secondary_range > limits->scaled_range ? limits->secondary_range : limits->scaled_range);
	real cone_angle = limits->primary_angle >
		(limits->secondary_angle > limits->scaled_angle ? limits->secondary_angle : limits->scaled_angle) ?
		limits->primary_angle :
		(limits->secondary_angle > limits->scaled_angle ? limits->secondary_angle : limits->scaled_angle);
	if (!(maximum_range > 0.0f && cone_angle > 0.0f))
		goto done;
	{
		// Gather collidable objects from clusters the cone reaches.
		real cone_sine = sin(cone_angle);
		real cone_cosine = cos(cone_angle);
		long cluster_count = structure_flood_from_cone(cluster_index, cone_cosine, origin, direction,
			maximum_range, cone_sine, k_maximum_clusters, clusters, NULL);
		long object_count = objects_find_in_clusters(k_object_partition_colliding_mask,
			cluster_count, clusters, k_object_capacity, object_indices);

		// Add any player roots the search missed, once each.
		s_record_pool_iterator player_iterator;
		g_object_search_marks.active = true;
		player_iterator.data = g_player_records;
		player_iterator.datum_index = NONE;
		player_iterator.index = NONE;
		s_player_datum *player;
		while ((player = (s_player_datum *)data_iterator_next_calling(&player_iterator)) != 0)
		{
			long ancestor_index = player->unit_index;
			if (ancestor_index != NONE)
			{
				long root_index;
				do
				{
					root_index = ancestor_index;
					ancestor_index = OBJECT_HEADER(ancestor_index)->object->parent_index;
				}
				while (ancestor_index != NONE);
				long mark_index = root_index & k_record_pool_index_mask;
				if (g_object_search_marks.marks[mark_index] != g_object_search_marks.stamp)
				{
					g_object_search_marks.marks[mark_index] = g_object_search_marks.stamp;
					object_indices[object_count++] = root_index;
				}
			}
		}
		g_object_search_marks.active = false;
		// Look for aim points on these objects and their children.
		long object_list_index = 0;
		if (object_count > 0)
		{
			do
			{
				candidate_count = aim_assist_add_object_tree(limits, object_indices[object_list_index], origin, direction,
					maximum_range, cone_sine, cone_cosine, excluded_index, team, candidate_count, candidates);
				if (candidate_count >= k_aim_assist_candidate_limit)
					break;
			}
			while (++object_list_index < object_count);
		}
	}
done:
	return candidate_count;
}

// Returns the root of the attachment chain, or NONE if the input is NONE.
PRIVATE inline long object_find_topmost_parent(long object_index)
{
	long topmost_index = NONE;
	while (object_index != NONE)
	{
		topmost_index = object_index;
		object_index = OBJECT_HEADER(object_index)->object->parent_index;
	}
	return topmost_index;
}

/* Returns true if the sight test finds no obstacle between origin and target_point.
   It ignores both objects' attachment trees and surfaces marked with bit 1. The level's
   partition tree divides space into leaves. The test skips crossings between two leaves
   marked for two-sided surfaces. The target's radius is unused. */
// @retail 0x1a67f0
byte aim_assist_line_is_clear(real radius, point3f const *origin, point3f const *target_point, long excluded_index, long target_index)
{
	s_collision_test_result collision;
	collision.material_type = NONE;
	long target_root_index = object_find_topmost_parent(target_index);
	long excluded_root_index = object_find_topmost_parent(excluded_index);
	vector3f sight_line;
	vector3d_from_points3d(origin, target_point, &sight_line);
	return !collision_trace_line(k_collision_sight_line_mask, origin, &sight_line, excluded_root_index, target_root_index, &collision);
}

// Returns true and writes the best visible candidate, or false if none is found.
// On failure best_candidate stays unchanged.
// @retail 0x1a5370
bool __stdcall aim_assist_find_best_target(s_aim_assist_weapon_limits const *limits, point3f const *origin,
	vector3f const *direction, long excluded_index, short team, s_sort_candidate_view *best_candidate)
{
	bool found = false;
	s_sort_candidate_view candidates[k_aim_assist_candidate_limit];
	// Node 0 is the root of the level's partition tree. The lookup takes a mutable point but only reads it.
	long leaf_index = bsp3d_find_leaf(g_structure_bsp3d, 0, (point3f *)origin);
	if (leaf_index != NONE)
	{
		short origin_cluster = g_loaded_level_section->leaves[leaf_index].cluster_index;
		if (origin_cluster != NONE)
		{
			long candidate_count = aim_assist_collect_candidates(limits, origin_cluster, origin, direction, excluded_index, team, candidates);
			if (candidate_count > 0)
			{
				// qsort passes untyped pointers to candidates. The comparison reads the s_sort_element fields.
				g_aim_assist_sort_settings = limits;
				qsort(candidates, candidate_count, sizeof(s_sort_candidate_view), (int (__cdecl *)(void const *, void const *))aim_assist_candidate_compare);
				for (long candidate_index = 0; candidate_index < candidate_count; candidate_index++)
				{
					s_sort_candidate_view *candidate = &candidates[candidate_index];
					if (aim_assist_line_is_clear(candidate->radius, origin, &candidate->point, excluded_index, candidate->object_index))
					{
						*best_candidate = candidates[candidate_index];
						found = true;
						break;
					}
				}
			}
		}
	}
	return found;
}

// Returns true if it rebuilds a valid, visible candidate from a stored target with at least
// one positive shot strength. Only hostile targets keep their shot strengths.
// Turn strength is zero. Use the output only on success.
// @retail 0x1a6a80
bool aim_assist_evaluate_target(s_unit_aim_target const *target, point3f const *origin, vector3f const *direction,
	long excluded_index, short team, s_sort_candidate_view *candidate)
{
	bool result = false;

	if (target->primary_aim_strength > 0.0f || target->secondary_aim_strength > 0.0f)
	{
		long object_index;
		long marker_index;
		s_target_marker *definition;
		transform4x3f first;
		transform4x3f second;
		bool has_second;

		if (aim_target_get_marker(target, &object_index, &marker_index, &definition, &first, &second, &has_second))
		{
			bool is_nonhostile = false;

			if (aim_assist_target_is_valid(object_index, excluded_index, team, &is_nonhostile) && aim_assist_object_can_be_target(object_index))
			{
				if (aim_assist_candidate_build(object_index, is_nonhostile, marker_index,
					marker_index != NONE ? definition : NULL,
					marker_index != NONE ? &first : NULL,
					marker_index != NONE && has_second ? &second : NULL,
					origin, direction, candidate))
				{
					if (!is_nonhostile)
					{
						candidate->primary_score = target->primary_aim_strength;
						candidate->secondary_score = target->secondary_aim_strength;
					}
					else
					{
						candidate->primary_score = 0.0f;
						candidate->secondary_score = 0.0f;
					}
					candidate->turn_score = 0.0f;
					if (aim_assist_line_is_clear(candidate->radius, origin, &candidate->point, excluded_index, candidate->object_index))
						result = true;
				}
			}
		}
	}
	return result;
}

/* Chooses a local player's aim target in first person or following view. turn_rates gives the target's
   relative yaw and pitch rates in radians per second and the assistance strength in k.
   A hostile target with two zero shot scores can guide the turn while object_index stays NONE.
   A nonhostile target keeps its index with all three scores zero. */
// @retail 0x1a4900
void __stdcall player_find_aim_target(long user_index, s_aim_target *aim_target, vector3f *turn_rates)
{
	short view_type = (short)camera_get_view_type(user_index);

	memset(turn_rates, 0, sizeof(*turn_rates));
	aim_target->primary_score = 0.0f;
	aim_target->secondary_score = 0.0f;
	aim_target->object_index = NONE;
	aim_target->marker_index = NONE;
	aim_target->player_index = NONE;
	aim_target->flags = 0;
	if (view_type == _camera_view_first_person || view_type == _camera_view_following)
	{
		// A seat can route aim through the parent or a child that shares weapons.
		long player_handle = NONE;

		if (user_index != NONE)
			player_handle = g_local_player_assignments->entries[user_index];

		s_player_datum *player = &((s_player_datum *)g_player_records->data)[player_handle & k_record_pool_index_mask];
		long aiming_object_index = unit_get_aiming_object(player->unit_index);
		short zoom_level = NONE;

		if (user_index != NONE)
			zoom_level = g_player_control_globals->entries[user_index].desired_zoom_level;

		s_aim_assist_weapon_limits limits;

		if (aim_assist_get_weapon_limits(aiming_object_index, zoom_level, &limits))
		{
			point3f const *camera_position = NULL;

			if (user_index != NONE && g_scenario_loaded_structure != NONE)
				camera_position = &g_camera_observer_cameras[user_index].view.position;

			long excluded_index = object_get_controlling_parent(aiming_object_index);
			// The original fetches the local player again for the seat transform.
			long view_player_handle = NONE;

			if (user_index != NONE)
				view_player_handle = g_local_player_assignments->entries[user_index];

			// A vehicle seat can tilt the player's line of sight.
			s_view_angles const *view_angles = &g_player_control_globals->entries[user_index].angles;
			real pitch_cosine = (real)cos(view_angles->pitch);
			s_player_datum *view_player = &((s_player_datum *)g_player_records->data)[view_player_handle & k_record_pool_index_mask];
			vector3f aim_direction;

			aim_direction.i = (real)cos(view_angles->yaw) * pitch_cosine;
			aim_direction.j = (real)sin(view_angles->yaw) * pitch_cosine;
			aim_direction.k = (real)sin(view_angles->pitch);
			if (view_player->unit_index != NONE)
				unit_seat_transform_look_vector(view_player->unit_index, &aim_direction);

			// The best visible target supplies both weapons' scores.
			s_sort_candidate_view candidate;

			if (aim_assist_find_best_target(&limits, camera_position, &aim_direction, excluded_index, player->team, &candidate))
			{
				aim_target->primary_score = candidate.primary_score;
				aim_target->secondary_score = candidate.secondary_score;
				turn_rates->k = (limits.flags & k_aim_limits_force_full_turn_flag) ? 1.0f : candidate.turn_score;
				PORT_SET_IF(port_mouse_aims(player_handle), turn_rates->k, 0.0f);

				// Follow the target's motion relative to the player.
				vector3f own_velocity;
				vector3f target_velocity;

				aim_assist_get_object_velocity(player->unit_index, &own_velocity);
				aim_assist_get_object_velocity(candidate.object_index, &target_velocity);

				vector3f const *offset = &candidate.offset;
				vector3f relative_velocity;

				vector3d_from_points3d(&own_velocity.xyz, &target_velocity.xyz, &relative_velocity);

				// Within 0.01 world units horizontally, both rates vanish but k can still slow the turn.
				real planar_distance_squared = offset->i * offset->i + offset->j * offset->j;

				if (planar_distance_squared > k_minimum_aim_planar_distance_squared)
				{
					real planar_distance = (real)sqrt(planar_distance_squared);

					real planar_dot = offset->i * relative_velocity.i + offset->j * relative_velocity.j;

					turn_rates->i = (offset->i * relative_velocity.j - offset->j * relative_velocity.i) / planar_distance_squared;
					turn_rates->j = (relative_velocity.k * planar_distance - planar_dot / planar_distance * offset->k) /
						(offset->k * offset->k + planar_distance_squared);
				}
				else
				{
					turn_rates->i = 0.0f;
					turn_rates->j = 0.0f;
				}
				// Keep nonhostile targets even when neither shot gets assistance.
				if (aim_target->primary_score > 0.0f || aim_target->secondary_score > 0.0f || candidate.is_nonhostile)
				{
					aim_target->object_index = candidate.object_index;
					aim_target->marker_index = candidate.marker_index;
				}
				if (aim_target->object_index != NONE)
				{
					s_object_header_datum *target_header = OBJECT_HEADER(aim_target->object_index);

					if ((1 << target_header->type) & k_object_unit_mask)
						aim_target->player_index = ((s_unit_record *)target_header->object)->controlling_player;
				}
			}
		}
	}
}

#include "vector_magnitudes.h"

// Blends the shot toward the target by the weapon score.
static inline void vector3f_interpolate(vector3f const *start, vector3f const *end, real fraction, vector3f *result)
{
	real remaining = 1.0f - fraction;

	result->i = start->i * remaining + end->i * fraction;
	result->j = start->j * remaining + end->j * fraction;
	result->k = start->k * remaining + end->k * fraction;
}

// Adjusts the shot from the view ray toward the stored target according to the weapon's score.
// Returns true for a flagged point in distributed play, where the host sends individual object updates.
// Otherwise success requires weapon limits, a rebuilt and visible hostile target, a full stored
// score for the firing hand and no seat correction.
// Tracking-only shots can succeed without bending toward the target. A false result can still change direction.
// @retail 0x1a4c00
bool player_adjust_shot_direction(long player_index, s_unit_aim_target const *stored_target, bool primary, point3f *point, vector3f *direction)
{
	bool result = false;
	// The second pointer to the stored target matches the original's code.
	s_unit_aim_target const *target = stored_target;
	s_player_datum *player = &((s_player_datum *)g_player_records->data)[player_index & k_record_pool_index_mask];
	long unit_index = unit_get_aiming_object(player->unit_index);
	long mode = g_current_game->simulation_mode;

	// The point flag alone suffices here. This path also skips the seat limit and the last-shot record.
	if (mode >= _simulation_distributed_client && mode <= _simulation_distributed_authority && (target->aim_flags_low & k_aim_target_has_point_flag))
	{
		vector3d_from_points3d(point, &target->target_point, direction);
		vector3f_normalize_get_length(direction);
		result = true;
		goto done;
	}

	{
		real distance;
		s_aim_assist_weapon_limits limits;

		short zoom_level = ((s_unit_record *)OBJECT_HEADER(unit_index)->object)->current_zoom_level;
		if (!aim_assist_get_weapon_limits(unit_index, zoom_level, &limits))
			goto done;

		point3f position;
		vector3f camera_forward;

/* The call is kept out of line to match the original's code. */
#pragma inline_depth(0)
		camera_compute_pose(player->unit_index, &position, &camera_forward);
#pragma inline_depth()

		// The stored scores apply only if the target is still visible and hostile.
		vector3f target_direction = *direction;
		real blend_strength = 0.0f;
		long target_index = NONE;

		{
			s_sort_candidate_view candidate;

			if (aim_assist_evaluate_target(target, &position, &camera_forward, player->unit_index, player->team, &candidate) && !candidate.is_nonhostile)
			{
				vector3d_from_points3d(point, &candidate.point, &target_direction);
				if (vector3f_normalize_get_length(&target_direction) == 0.0f)
					target_direction = *direction;
				blend_strength = primary ? candidate.primary_score : candidate.secondary_score;
				target_index = candidate.object_index;
			}
		}
		vector3f aim_direction;
		{
			s_collision_test_result collision;

			collision.material_type = NONE;
			{
				point3f unit_position;

				// Advance the view ray's origin along the camera's forward direction
				// by the distance from the camera to the aiming unit.
				object_get_world_position(unit_index, &unit_position);
				real dx = unit_position.x - position.x;
				real dy = unit_position.y - position.y;
				real dz = unit_position.z - position.z;
				distance = (real)sqrt(dz * dz + dy * dy + dx * dx);
			}
			{
				vector3f offset = camera_forward;

				vector3f_normalize_get_length(&offset);
				offset.i *= distance;
				offset.j *= distance;
				offset.k *= distance;
				position.x += offset.i;
				position.y += offset.j;
				position.z += offset.k;
			}

			vector3f ray;

			ray.i = camera_forward.i * k_shot_view_ray_length;
			ray.j = camera_forward.j * k_shot_view_ray_length;
			ray.k = camera_forward.k * k_shot_view_ray_length;
			collision_trace_line(k_collision_shot_mask, &position, &ray, object_get_root(unit_index), NONE, &collision);
			vector3d_from_points3d(point, &collision.point, &aim_direction);
		}
		if (vector3f_normalize_get_length(&aim_direction) == 0.0f)
			aim_direction = *direction;

		// A seated shooter's weapons share the same outer cone.
		bool accepted;
		{
			vector3f result_direction;
			// Tracking-only shots skip the bend but still record accepted full-strength targets for actors that hear
			// the shot.
			PORT_SET(result_direction, aim_direction);
			PORT_IF(!shot_tracks_only(player_index, target->aim_flags_low))
			vector3f_interpolate(&aim_direction, &target_direction, blend_strength, &result_direction);

			real length_squared = length_sq3f(&result_direction);

			if (length_squared != 0.0f)
			{
				scale_vector_by_double(&result_direction, 1.0f / sqrt(length_squared), &result_direction);
			}
			if (player_is_seated_or_has_no_unit(player_index))
			{
				accepted = !vector3f_limit_to_cone(&result_direction, direction, direction, (real)sin(limits.outer_angle), (real)cos(limits.outer_angle));
			}
			else
			{
				*direction = result_direction;
				accepted = true;
			}
		}
		if (blend_strength >= 1.0f && accepted)
		{
			result = true;
			player->last_shot_target_index = target_index;
			player->last_shot_target_time = g_game_time_globals->game_time;
		}
	}
done:
	return result;
}

#define k_full_weight_fraction 0.5f

/* Returns the weight for one angle or distance. It stays at 1 through half a positive
   limit, then falls linearly to 0 at the limit. */
static inline real falloff(real value, real maximum)
{
	real minimum = maximum * k_full_weight_fraction;

	if (value >= maximum)
		return 0.0f;
	if (minimum >= value)
		return 1.0f;
	return (maximum - value) / (maximum - minimum);
}

// Returns the product of the angle and range weights for an aiming candidate.
// @retail 0x1a4870
inline real aim_assist_get_falloff(real angle, real maximum_angle, real distance, real maximum_distance)
{
	real angle_scale = falloff(angle, maximum_angle);

	return falloff(distance, maximum_distance) * angle_scale;
}
