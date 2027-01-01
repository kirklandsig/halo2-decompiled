// @flags /O2 /arch:SSE /Gr
/* An actor rates what it hears and sees, weighs threats, chooses a target, updates alertness
   and checks for friendly fire. It also reacts to a player staring at it.
   Some friendly or neutral vehicle occupants watch nearby players on foot.
   For a destroyed vehicle, object_has_pending_region_damage supplies the hazard timer.
   A clump is a group of nearby teammates. Its props record objects and swarms the group knows about.
   An actor's reference to a prop, called a node in this file, records what it has noticed. For props
   it follows closely, a separate tracking record holds details such as the threat level and target score.
   Start at actor_assess_combat_situation, near the end.
   actor_update_threat_and_friendly_fire then checks whether the actor is walking into a shot.
   Hearing and sight are rated by actor_rate_audibility and actor_rate_visual_detection, and
   actor_get_prop_notice_increment says how fast the actor then notices the prop.
   prop_sample_object_motion supplies the positions used for perception. prop_ref_tick_timers
   advances each actor's memory of recent events.
   prop_update_threat_level rates how dangerous a prop is and actor_score_target how good a target it is.
   A stronger tracked target can earn up to three extra points. unit_get_combat_strength rates that strength. */

#include "angles.h"
#include "object_kinds.h"
#include "string_handles.h"
#include "scenario_squads.h"
#include "base_definitions.h"
#include "weapon_definition.h"
#include "object_tag_definitions.h"
#include "vehicle_tag_definition.h"
#include "squads.h"
#include "actor_datum.h"
#include "unit_record.h"
#include "globals.h"
#include "damage.h"
#include "slot_handler.h"
#include "props.h"
#include <math.h>
#include "ai_clumps.h"
#include "object_markers.h"
#include "ai_dialogue_requests.h"
#include "object_queries.h"
#include "sound_cluster_audibility.h"
#include "units.h"
#include "actor_styles.h"
#include "prop_tracking_samples.h"
#include "vector_products.h"
#include "game_engine_events.h"
#include "player_queries.h"
#include <string.h>

#include "actor_threat_assessment.h"
#include "simulation_entity_create.h"
#include "game_time_conversion.h"
#include "character_tag_accessors.h"
#include "actor_shared_records.h"
#include "actor_props.h"
#include "creature_object_type.h"
#include "vocalization_selection.h"
#include "actor_unit_management.h"
#include "actor_behavior_vehicle_enter.h"
#include "location_queries.h"
#include "unit_object_type.h"
#include "path_sector_traces.h"
#include "vector_magnitudes.h"
#include "actor_behavior.h"
#include "unit_weapon_queries.h"
#include "ai.h"
#include "ai_globals_definition.h"
#include "actor_lifecycle.h"
#include "ai_clump_iterators.h"
#include "actor_behavior_command_script.h"
#include "actor_path_movement.h"
#include "firing_position_ownership.h"
#include "game_time.h"
#include "swarm_perception.h"

#include "command_scripts.h"
#include "ai_team_sides.h"
#include "object_datum.h"
#include "bitstream_vectors.h"
#include "value_limits.h"
#include "campaign_players.h"

enum
{
	_dialogue_call_out_attacker = 0xb7,
	_dialogue_first_stare = 0xa8,
	_dialogue_second_stare = 0xa9,
	k_callout_enemy_count = 2,
	k_actor_threat_summary_bytes = 0x10,
	k_same_vehicle_or_melee_score = 10,
	k_point_blank_score = 7,
	k_preferred_range_score = 5,
	k_firing_range_score = 3,
	k_target_priority_bonus = 10,
	k_recent_attacker_score = 6,
	k_recent_fire_and_close_facing_score = 5,
	k_full_or_limited_sight_score = 4,
	k_perceived_or_just_lost_score = 3,
	k_low_awareness_score = 2,
	k_minimum_awareness_score = 1,
	k_first_stare_seconds = 3,
	k_second_stare_seconds = 15,
	k_stare_shot_grace_seconds = 3,
	k_stare_player_slots = MAXIMUM_CAMPAIGN_PLAYERS,
	k_stare_alert_limit = 8,
	k_attention_loss_recovery_ticks = 2
};

enum
{
	_posture_30_percent_sight = 0,
	_posture_70_percent_sight = 1,
	_sound_70_percent_hearing = 3,
	_sound_20_percent_hearing = 4,
	k_unrestricted_posture_flag = 1,
	k_line_near = 1,
	k_line_direct = 2,
	k_wait_request_ticks = 2,
	k_insert_wait_after_cover_group = 3,
	k_target_bonus_alert_threshold = 5,
	k_friendly_fire_alert_threshold = 5,
	k_style_alertness_count = 3,
	k_notice_table_rows = 4,
	k_notice_never = 0,
	k_first_notice_duration = 1,
	k_second_notice_duration = 2,
	k_third_notice_duration = 3,
	k_notice_immediate = 4,
	k_maximum_prop_ticks = 0x7fff
};

#define k_attacker_callout_damage 2.0f
#define k_callout_time_factor 8.0f
#define k_dead_target_seconds 5.0f
#define k_point_blank_range 1.0f
#define k_nearby_threat_range 12.0f
#define k_recent_sighting_seconds 1.0f
#define k_current_target_bonus_reduced 0.2f
#define k_current_target_bonus_full 2.0f
#define k_strength_bonus_scale 0.3
#define k_strength_bonus_limit 3.0f
#define k_target_distance_weight 5.0f
#define k_target_distance_scale 0.1f
#define k_rider_facing_weight 6.0f
#define k_sound_behind_scale 0.8f
#define k_low_activity_hearing_scale 0.4f
#define k_intermediate_hearing_scale 0.7f
#define k_dialogue_hearing_scale 0.45f
#define k_sound_reduced_hearing_scale 0.7f
#define k_sound_short_hearing_scale 0.2f
#define k_poor_visibility_hearing_scale 0.25f
#define k_restricted_hearing_scale 0.7f
#define k_sound_path_scale 1.3333334f
#define k_secondary_sight_scale 0.7f
#define k_secondary_angle_scale 0.8f
#define k_peripheral_clear_limit 3.5f
#define k_sight_up_limit 0.5235988f
#define k_sight_segment_minimum_squared 0.0025000002f
#define k_posture_short_sight_scale 0.3f
#define k_posture_reduced_sight_scale 0.7f
#define k_close_detection_range_squared 36.0f
#define k_alert_decay_seconds 15.0f
#define k_cosine_60_degrees 0.5f
#define k_direct_line_bottom -0.5f
#define k_direct_line_top 0.9f
#define k_near_line_bottom -0.8f
#define k_near_line_top 1.2f
#define k_direct_line_radius_squared 0.36f
#define k_near_line_radius_squared 1.21f
#define k_recent_player_shot_seconds 2.5f
#define k_default_heavy_damage 0.25f
#define k_negative_log_two -0.6931472f
#define k_threat_rise_half_life_seconds 0.25f
#define k_firing_line_lookahead 0.4f
#define k_firing_line_check_radius_squared 1.0f
#define k_firing_line_inner_radius_squared 0.25f
#define k_firing_line_crouch_seconds 1.5f
#define k_recent_attacker_seconds 1.5f
#define k_direct_facing_cosine 0.9925f
#define k_close_facing_cosine 0.9063f
#define k_direct_facing_distance 0.5f
#define k_close_facing_distance 1.5f
#define k_no_forward_intersection 3.402823466e+38F
#define k_sideways_attention 0.3f
#define k_facing_attention 0.6f
#define k_close_facing_attention 0.8f
#define k_attention_retained_per_tick 0.995f
#define k_close_ally_distance 8.0f
#define k_nearby_ally_distance 3.0f
#define k_established_attention_seconds 2.0f
#define k_attention_timeout_seconds 4.0f
#define k_player_watch_distance 15.0f
#define k_ignore_facing_distance 1.0f
#define k_full_attention_distance 2.5f
#define k_require_approach_distance 3.5f
#define k_facing_score_scale 7.464101f

// The compiler combines loads in the scoring branches unless these fields use byte addresses.
#define ASSESSMENT_FIELD(base, type, member) (*(type *)((base) + offsetof(s_actor_view, member)))
#define WEAPON_RANGE(settings, member) (*(real *)((settings) + offsetof(s_character_weapon_settings, member)))

// Gets the object's world position and sight point, plus its outermost parent's location and velocity.
// Units and creatures use the head marker if present. Without it, units use the first model node
// and creatures use their bounds center. Other objects use their world position.
// @retail 0x2640c0
void prop_sample_object_motion(long object_index, s_prop_motion_sample *result)
{
	// Here and below, taking an argument's address keeps it on the stack for the original compiler.
	long const *object_reference = &object_index;
	s_slot_object_view *object = object_get(object_index);
	long root_index = NONE;
	for (long index = object_index; index != NONE; index = object_get(index)->parent_index)
		root_index = index;
	// The common record includes the root's location in the level.
	s_object_common_datum *root = (s_object_common_datum *)object_get(root_index);
	object_get_world_position(object_index, &result->position);
	result->velocity = root->linear_velocity;
	result->leaf_index = root->leaf_index;
	result->cluster_and_bsp = root->cluster_and_bsp;
	if ((1 << object->type) & k_object_unit_mask)
	{
		s_object_marker marker;
		object_find_markers(*object_reference, _marker_head, &marker, 1, false);
		result->sight_point = marker.matrix.position;
	}
	else if (object->type == _object_kind_creature)
		creature_get_head_position(*object_reference, &result->sight_point);
	else
		result->sight_point = result->position;
}

// Request one spoken warning about the current target while there are other enemies.
// The target must have dealt enough damage to the clump. A threat level of _threat_off_axis_fire
// or higher suppresses the warning. The speaker's dialogue weight for the player
// must be positive. Even a failed request prevents another request for this prop.
// @retail 0x266540
void actor_call_out_attacker(long actor_index)
{
	long const *actor_reference = &actor_index;
	s_actor_view *actor = actor_get(actor_index);
	long index = actor->current_target_prop_ref_index;
	if (index != NONE)
	{
		long object_index = actor->unit_index;
		if (object_index != NONE && actor->hostile_prop_count >= k_callout_enemy_count)
		{
			s_prop_ref *node = prop_ref_get(index);
			s_ai_prop *prop = prop_get(node->prop_index);
			if (!prop->was_attacker_callout_requested && prop->is_hostile && prop->damage_to_clump >= k_attacker_callout_damage)
			{
				s_prop_tracking_view *view = prop_view_get_from_ref(node);
				// The units differ: elapsed ticks are compared with eight times the seconds per tick.
				// Above eight ticks per second one elapsed tick is enough. This is not an eight-second wait.
				if (view->first_seen_time != NONE && view->threat_level < _threat_off_axis_fire &&
					(real)(g_game_time_globals->game_time - view->first_seen_time) >
						g_game_time_globals->seconds_per_tick * k_callout_time_factor &&
					vocalization_get_player_weight(object_index) > 0.0f)
				{
					ai_dialogue_request_actor_line(_dialogue_call_out_attacker, *actor_reference, NULL, node->object_index, NONE);
					prop->was_attacker_callout_requested = 1;
				}
			}
		}
	}
}

// Scores a prop as a target by distance, effective range, awareness and strength. Invalid targets score zero.
// The current target and enemies that a friendly player riding with the actor faces can get bonuses.
// @retail 0x265d30
real __stdcall actor_score_target(long actor_index, long prop_ref_index)
{
	long const *actor_reference = &actor_index;
	long const *prop_reference = &prop_ref_index;
	s_actor_view *actor = actor_get(actor_index);
	s_prop_ref *node = prop_ref_get(prop_ref_index);
	s_ai_prop *prop = prop_get(node->prop_index);
	s_actor_object_observation *observation = prop_observation_get_from_ref(node);
	// The tracking lookup stays expanded here and in prop_update_threat_level to match the original's code.
	s_prop_tracking_view *view = NULL;
	if (node->tracking_index != NONE)
	{
		s_prop_tracking *tracking = tracking_get(node->tracking_index);
		if (tracking)
			view = &tracking->view;
	}
	if (prop->is_ignored || !prop->is_hostile || node->state <= _prop_unnoticed ||
		(observation->has_depleted_body && observation->depleted_body_ticks * g_game_time_globals->seconds_per_tick >= k_dead_target_seconds) ||
		object_get(node->object_index)->type == k_untargetable_object_type ||
		(node->type != _prop_enemy && node->type != _prop_enemy_body))
		return 0.0f;

	// Swarms get no range bonus. Other actors get none for targets marked unreachable.
	short awareness_score = 0;
	short range_score = 0;
	real current_bonus = 0.0f;
	short priority_bonus = 0;
	real strength_bonus = 0.0f;
	real rider_bonus = 0.0f;
	if (actor->is_swarm)
		range_score = 0;
	else if (prop_is_marked_unreachable(*prop_reference))
		range_score = 0;
	else if (actor->in_boarding_seat)
		range_score = actor->vehicle_index == observation->vehicle_index ? k_same_vehicle_or_melee_score : 0;
	else if (!actor_can_fire(*actor_reference))
	{
		real attack_distance = 0.0f;
		// The character settings lookups below return untyped addresses.
		s_character_melee_settings *settings = (s_character_melee_settings *)actor_get_character_melee_settings(actor_index);
		if (settings)
			attack_distance = settings->initiation_range;
		if (node->distance < k_point_blank_range && !(node->state == _prop_remembered && view && view->is_last_position_checked))
			range_score = k_same_vehicle_or_melee_score;
		else if (observation->vehicle_index != NONE)
			range_score = 0;
		else if (observation->is_submerged != actor->is_submerged)
			range_score = k_same_vehicle_or_melee_score;
		else if (attack_distance > node->distance)
			range_score = k_same_vehicle_or_melee_score;
	}
	else
	{
		// The actor's style can override the weapon's preferred range.
		byte *settings = (byte *)actor_get_current_weapon_settings(actor_index);
		if (node->distance < k_point_blank_range && !(node->state == _prop_remembered && view && view->is_last_position_checked))
			range_score = k_point_blank_score;
		else if (settings)
		{
			real maximum_range = WEAPON_RANGE(settings, default_maximum_range);
			s_ai_style *style = actor_find_style(actor_index);
			if (style)
			{
				switch (ai_style_weapon_range_index(style))
				{
				case _weapon_range_first_override:
					maximum_range = WEAPON_RANGE(settings, first_override_maximum_range);
					break;
				case _weapon_range_second_override:
					maximum_range = WEAPON_RANGE(settings, second_override_maximum_range);
					break;
				}
			}
			if (maximum_range > node->distance)
				range_score = k_preferred_range_score;
			else if (WEAPON_RANGE(settings, maximum_firing_range) > node->distance)
				range_score = k_firing_range_score;
		}
	}

	// A non-swarm actor gives living recent attackers the highest awareness score.
	if (observation->has_depleted_body)
		awareness_score = k_minimum_awareness_score;
	else if (view && !actor->is_swarm && view->is_recent_attacker)
		awareness_score = k_recent_attacker_score;
	else if (node->state >= _prop_perceived)
	{
		if (actor->is_swarm)
			awareness_score = k_low_awareness_score;
		else if (view && (view->visibility == _perception_full || view->visibility == _perception_limited))
			awareness_score = observation->has_fired_recently && view->facing_category <= _facing_closely ?
				k_recent_fire_and_close_facing_score : k_full_or_limited_sight_score;
		else if (node->state >= _prop_remembered)
			awareness_score = !view || view->is_last_position_checked ?
				k_minimum_awareness_score : k_low_awareness_score;
		else
			awareness_score = k_perceived_or_just_lost_score;
	}

	// Holding the current target, a priority flag and a stronger opponent can each add points.
	if (*prop_reference == actor->current_target_prop_ref_index && actor->alert_state >= k_target_bonus_alert_threshold &&
		!observation->has_depleted_body)
		current_bonus = actor->reduces_target_bonus ? k_current_target_bonus_reduced : k_current_target_bonus_full;
	if (observation->has_target_priority_bonus)
		priority_bonus = k_target_priority_bonus;
	if (view)
	{
		strength_bonus = (real)(view->strength_advantage * k_strength_bonus_scale);
		if (strength_bonus < 0.0f)
			strength_bonus = 0.0f;
		else if (strength_bonus > k_strength_bonus_limit)
			strength_bonus = k_strength_bonus_limit;
	}

	// Favor targets the rider wants to face. Without tracking, distance scales the bonus.
	real distance_bonus = k_target_distance_weight / (node->distance * k_target_distance_scale + 1.0f);
	if (actor->vehicle_index != NONE && actor->team != NONE && !team_is_enemy(actor->team, k_ai_player_team))
	{
		long rider_index;
		vehicle_find_player_rider(actor->vehicle_index, &rider_index);
		if (rider_index != NONE)
		{
			// The unit record supplies the rider's intended facing.
			s_unit_record const *rider = (s_unit_record const *)object_get(rider_index);
			vector3f delta;
			if (view)
				delta = view->direction_to_object;
			else
			{
				vector3d_from_points3d(&actor->position, &observation->position, &delta);
			}
			rider_bonus = 0.0f > dot3f(&rider->facing_goal, &delta) * k_rider_facing_weight ?
				0.0f : dot3f(&rider->facing_goal, &delta) * k_rider_facing_weight;
		}
	}
	return ((real)(range_score + awareness_score) + (real)priority_bonus + rider_bonus) + distance_bonus + strength_bonus + current_bonus;
}

// Rates how well the actor hears a sound. Returns _detection_none (0) for an inaudible sound,
// _detection_high (3) for an audible type of 3 or higher and _detection_clear (2) for other audible sounds.
// Type 0 is silent. Types 1 through 4 use 45%, 100%, 70% and 20% of hearing range, respectively.
// Sounds behind the actor, low or intermediate activity and poor visibility reduce hearing range.
// perception_mode is the line of sight to the source, as the caller rates it.
// Any value other than full (0) or limited (1) means a blocked view and also reduces the range.
// @retail 0x263ed0
short actor_rate_audibility(long actor_index, s_actor_perception_origin const *origin, point3f const *point,
	s_location const *location, short sound_type, short perception_mode)
{
	short const *type_reference = &sound_type;
	short const *mode_reference = &perception_mode;
	s_actor_view *actor = actor_get(actor_index);
	s_sight_range_settings *settings = (s_sight_range_settings *)actor_get_character_perception_settings(actor_index);
	short result = 0;
	if (settings && sound_type && origin->location.cluster_index != NONE && location->cluster_index != NONE)
	{
		vector3f delta;
		vector3d_from_points3d(&origin->sight_point, point, &delta);
		real range = settings->hearing_range;
		real distance_squared = length_sq3f(&delta);
		if (dot3f(&origin->object_forward, &delta) < 0.0f)
			range *= k_sound_behind_scale;
		if (actor->activity_mode == _activity_intermediate)
			range *= k_intermediate_hearing_scale;
		else if (actor->activity_mode == _activity_low)
			range *= k_low_activity_hearing_scale;
		if (*type_reference == _sound_20_percent_hearing)
			range *= k_sound_short_hearing_scale;
		else if (*type_reference == _ai_sound_dialogue)
			range *= k_dialogue_hearing_scale;
		else if (*type_reference == _sound_70_percent_hearing)
			range *= k_sound_reduced_hearing_scale;
		if (location_is_hard_to_see_in(&origin->location) || location_is_hard_to_see_in(location))
			range *= k_poor_visibility_hearing_scale;
		if (*mode_reference != _perception_full && *mode_reference != _perception_limited)
			range *= k_restricted_hearing_scale;

		// The direct distance and the path through the level must both fit inside the adjusted range.
		if (range * range > distance_squared)
		{
			long listener_cluster = origin->location.cluster_index;
			long sound_cluster = location->cluster_index;
			s_structure_bsp_tag *bsp = g_loaded_level_section;
			if (!sound_cluster_pair_is_blocked(bsp, sound_cluster, listener_cluster))
			{
				// The path through clusters (areas of the level) counts a third extra.
				// The direct distance sets the minimum.
				real distance = sound_cluster_pair_distance(bsp, sound_cluster, listener_cluster) * k_sound_path_scale;
				real direct_distance = (real)sqrt(distance_squared);
				distance = distance > direct_distance ? distance : direct_distance;
				if (range > distance)
					result = *type_reference >= _sound_70_percent_hearing ? _detection_high : _detection_clear;
			}
		}
	}
	return result;
}

// Gives the two ranges of sight at an angle from straight ahead: primary, within which the actor sees
// something at all, and the shorter secondary, within which it sees well. Both are zero beyond the field of
// view. Angles are in radians.
// @retail 0x263d70
void actor_interpolate_sight_ranges(long actor_index, real angle, real forward_range, real scale, real *secondary, real *primary)
{
	s_sight_range_settings *settings = (s_sight_range_settings *)actor_get_character_perception_settings(actor_index);
	real primary_range = 0.0f;
	real secondary_range = 0.0f;
	if (settings)
	{
		if (angle > settings->maximum_angle)
		{
			primary_range = 0.0f;
			secondary_range = 0.0f;
		}
		else
		{
			real near_range = forward_range * scale;
			real far_range = settings->peripheral_range * scale;
			real near_secondary = near_range * k_secondary_sight_scale;
			real far_secondary = far_range * k_secondary_sight_scale;
			// Clear peripheral sight extends at most 3.5 units.
			if (far_secondary > k_peripheral_clear_limit)
				far_secondary = k_peripheral_clear_limit;
			if (angle > settings->far_angle)
			{
				primary_range = far_range;
				secondary_range = far_secondary;
			}
			else
			{
				// The actor sees the full distance inside the near angle.
				real near_angle = settings->near_angle;
				real secondary_angle = near_angle * k_secondary_angle_scale;
				if (angle < near_angle)
					primary_range = near_range;
				else
				{
					real angle_span = settings->far_angle - near_angle;
					if (angle_span <= 0.0f)
						primary_range = far_range;
					else
					{
						real fraction = (angle - near_angle) / angle_span;
						primary_range = (1.0f - fraction) * near_range + fraction * far_range;
					}
				}
				// Clear sight starts to fade at a smaller angle.
				if (angle < secondary_angle)
					secondary_range = near_secondary;
				else
				{
					real angle_span = settings->far_angle - secondary_angle;
					if (angle_span <= 0.0f)
						secondary_range = far_secondary;
					else
					{
						real fraction = (angle - secondary_angle) / angle_span;
						secondary_range = (1.0f - fraction) * near_secondary + fraction * far_secondary;
					}
				}
			}
		}
	}
	*primary = primary_range;
	*secondary = secondary_range;
}

// Gives the two ranges of sight for a direction, with the axes of the eyes: forward, left and up. Both are
// zero for more than 30 degrees up or 45 degrees down.
// @retail 0x263740
void actor_get_directional_sight_ranges(long actor_index, vector3f const *direction, vector3f const *eye_forward,
	vector3f const *eye_left, vector3f const *eye_up, real forward_range, real scale, real *secondary, real *primary)
{
	vector3f components;
	components.i = dot3f(eye_forward, direction);
	components.j = dot3f(eye_left, direction);
	components.k = dot3f(eye_up, direction);
	real vertical = (real)atan2(components.k, sqrt(components.i * components.i + components.j * components.j));
	if (vertical > k_sight_up_limit || vertical < -k_quarter_pi)
	{
		*secondary = 0.0f;
		*primary = 0.0f;
	}
	else
		actor_interpolate_sight_ranges(actor_index, (real)fabs(atan2(components.j, components.i)), forward_range, scale, secondary, primary);
}

// Rates sight from 0 (unseen) to 1 (barely visible), 2 (clear) or 3 (clear and closer than 6 units).
// Full sight allows all ratings, limited sight allows at most 1 and blocked sight gives 0.
// Only a failed distance test against the base or posture-adjusted range sets out_of_range.
// The caller must clear it.
// @retail 0x263810
short actor_rate_visual_detection(point3f const *origin, long actor_index, point3f const *point, point3f const *endpoint, char posture, short perception_mode, bool use_facing, bool *out_of_range)
{
	long result = _detection_none;
	if (perception_mode == _perception_full || perception_mode == _perception_limited)
	{
		s_actor_view *actor = actor_get(actor_index);
		s_sight_range_settings *settings = (s_sight_range_settings *)actor_get_character_perception_settings(actor_index);
		if (settings)
		{
			real range = settings->forward_range;
			vector3f delta;
			delta.i = point->x - origin->x;
			delta.j = point->y - origin->y;
			delta.k = point->z - origin->z;
			// For a non-swarm actor, move along the segment as far as eye level or the endpoint.
			if (endpoint && !actor->is_swarm)
			{
				vector3f motion;
				vector3d_from_points3d(point, endpoint, &motion);
				if (length_sq3f(&motion) > k_sight_segment_minimum_squared)
				{
					plane3f plane;
					plane.n = actor->look_upward;
					plane.d = origin->y * plane.n.j + origin->z * plane.n.k + origin->x * plane.n.i;
					real amount;
					if (line_plane_intersection_parameter(point, &motion, &plane, &amount))
					{
						amount = PIN(amount, 0.0f, 1.0f);
						if (amount > 0.0f)
						{
							point3f clipped;
							clipped.x = motion.i * amount + point->x;
							clipped.y = motion.j * amount + point->y;
							clipped.z = motion.k * amount + point->z;
							vector3d_from_points3d(origin, &clipped, &delta);
						}
					}
				}
			}

			real distance_squared = length_sq3f(&delta);
			if (range * range > distance_squared)
			{
				real scale = 1.0f;
				// Some characters see equally far regardless of the target's posture.
				if (!(settings->flags & k_unrestricted_posture_flag))
				{
					switch (posture)
					{
					case _posture_30_percent_sight:
						scale = k_posture_short_sight_scale;
						break;
					case _posture_70_percent_sight:
						scale = k_posture_reduced_sight_scale;
						break;
					}
				}
				real scaled_range = scale * range;
				if (scaled_range * scaled_range > distance_squared)
				{
					real secondary, primary;
					// Swarms and actors that ignore facing see equally far in all directions.
					if (!actor->is_swarm && use_facing)
					{
						actor_get_directional_sight_ranges(actor_index, &delta, &actor->look_direction,
							&actor->look_left, &actor->look_upward,
							range, scale, &secondary, &primary);
						long object_index = actor->vehicle_index;
						if (object_index != NONE)
						{
							// Seated players can extend sight from the actor's viewpoint along their own gaze.
							s_object_seat seats[k_vehicle_seat_capacity];
							short count = unit_get_seat_list(object_index, seats, k_vehicle_seat_capacity);
							for (short i = 0; i < count; ++i)
							{
								s_object_seat const *seat = &seats[i];
								long occupant = unit_seat_find_seated_child(seat->object_index, seat->seat_index);
								if (occupant != NONE)
								{
									// The direct lookup matches the original's code.
									s_slot_object_view *object = (s_slot_object_view *)
										((s_object_header_view *)g_object_headers->data)[
											occupant & k_object_pool_index_mask].object;
									if (object->player_index != NONE)
									{
										vector3f side, up;
										cross3f(g_real_math_up3d, &object->look_direction, &side);
										vector3f_normalize_get_length(&side);
										cross3f(&object->look_direction, &side, &up);
										real rider_secondary, rider_primary;
										actor_get_directional_sight_ranges(actor_index, &delta, &object->look_direction,
											&side, &up, range, scale, &rider_secondary, &rider_primary);
										if (rider_secondary > secondary)
											secondary = rider_secondary;
										if (rider_primary > primary)
											primary = rider_primary;
									}
								}
							}
						}
					}
					else
					{
						primary = scaled_range;
						secondary = scaled_range * k_secondary_sight_scale;
					}

					// Limited perception allows only a glimpse, even up close.
					if (perception_mode == _perception_full && secondary * secondary > distance_squared)
					{
						if (distance_squared < k_close_detection_range_squared)
							result = _detection_high;
						else
							result = _detection_clear;
					}
					else if (primary * primary > distance_squared)
						result = _detection_faint;
				}
				else
				{
					if (out_of_range)
						*out_of_range = true;
				}
			}
			else
			{
				if (out_of_range)
					*out_of_range = true;
			}
		}
	}
	return result;
}

/* Each threat level requests an alert state, in e_prop_threat_level order. */
short const g_actor_threat_alert_table[k_prop_threat_level_count] =
{
	k_alert_baseline,             // No threat
	k_alert_baseline,             // Dead enemy
	k_alert_hazard,               // Search complete
	k_alert_fast_notice,          // Last position checked
	k_alert_for_remembered_enemy,
	k_alert_for_recent_sighting,
	k_actor_combat_alertness,     // Perceived enemy
	k_alert_for_nearby_or_facing, // Nearby
	k_alert_for_nearby_or_facing, // Facing the actor
	k_highest_threat_alert,       // Off-axis fire
	k_highest_threat_alert,       // Aimed fire
	k_highest_threat_alert,       // Point blank
	k_highest_threat_alert        // Recent hit
};
/* The clump sets a minimum alert request unless a script overrides it.
   The clump's states are idle, postcombat, alert and combat. */
short g_actor_clump_minimum_alertness_table[k_clump_state_count] =
{
	k_alert_inactive, k_alert_inactive, k_alert_hazard, k_alert_fast_notice
};
/* The style can keep alertness from dropping below this level once reached. */
short g_actor_style_minimum_alertness_table[k_style_alertness_count] =
{
	k_alert_baseline, k_alert_hazard, k_alert_fast_notice
};

// Update alertness from the greatest threat, clump and hazards unless a script overrides it.
// An order can raise a low request. Otherwise the style can preserve a level already reached.
// A rise from below 2 to at least 3 requests a brief wait, even under script control.
// @retail 0x2662f0
void actor_update_alert_state(long actor_index)
{
	long const *actor_reference = &actor_index;
	s_actor_view *actor = actor_get(*actor_reference);
	short desired;
	long script_index = actor->first_command_script_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		// Scripts and orders store the alert state plus one, so that zero can mean none.
		if (script->alertness_override > 0)
		{
			desired = script->alertness_override - 1;
			actor->alert_decay_ticks = 0;
			goto update;
		}
	}

	// Threat sets the starting level. The clump and nearby hazards can raise it.
	desired = g_actor_threat_alert_table[actor->threat_level];
	{
		short clump_minimum = k_alert_baseline;
		short hazard_minimum = k_alert_inactive;
		if (actor->clump_index != NONE)
		{
			s_clump *clump = clump_get_by_index(actor->clump_index);
			clump_minimum = g_actor_clump_minimum_alertness_table[clump->state];
		}
		if (actor->vehicle_index == NONE && desired == k_alert_baseline && actor->alert_state == k_alert_inactive)
			desired = k_alert_inactive;
		if (actor->hazard_type > _hazard_none)
			hazard_minimum = k_alert_hazard;
		desired = MAX(desired, MAX(clump_minimum, hazard_minimum));
	}

	// Cap the current level at 3 before applying the order or style to a lower request.
	if (desired < k_alert_fast_notice)
	{
		if (actor->alert_state > k_alert_fast_notice)
		{
			actor->alert_state = k_alert_fast_notice;
			actor->alert_decay_ticks = 0;
		}
		{
			s_scenario_order *definition = NULL;
			if (actor->squad_index != NONE)
			{
				s_squad_datum *squad = squad_get(actor->squad_index);
				// Byte addressing of orders[squad->order_index] preserves the code around the null test.
				definition = squad->order_index != NONE ?
					(s_scenario_order *)(g_scenario->order_data + squad->order_index * (int)sizeof(s_scenario_order)) : NULL;
			}
			if (definition && desired < definition->minimum_alertness - 1)
				desired = definition->minimum_alertness - 1;
			else
			{
				s_ai_style *style = actor_find_style(*actor_reference);
				if (style)
				{
					short level = g_actor_style_minimum_alertness_table[style->minimum_alertness_index];
					if (actor->alert_state >= level && desired < level)
						desired = level;
				}
			}
		}

		if (desired < actor->alert_state)
		{
			short timer = actor->alert_decay_ticks_low;
			desired = actor->alert_state;
			switch (actor->alert_state)
			{
			// A drop to 2 falls through to the 15-second test for 1, even if 2 was requested.
			case k_alert_fast_notice:
				if (timer * g_game_time_globals->seconds_per_tick >= 0.0f)
					desired = k_alert_hazard;
				else
					break;
			case k_alert_hazard:
				if (timer * g_game_time_globals->seconds_per_tick >= k_alert_decay_seconds)
					desired = k_alert_baseline;
				break;
			}
		}
		else
			actor->alert_decay_ticks = 0;
	}
	else
		actor->alert_decay_ticks = 0;
update:
	// An unchanged level adds a tick even after a reset. Only pending drops accumulate time.
	if (actor->alert_state != desired)
	{
		if (desired >= k_alert_fast_notice && actor->alert_state < k_alert_hazard)
			actor_behavior_queue_request(*actor_reference, _behavior_wait, k_wait_request_ticks,
				k_actor_priority_high, _behavior_top, _behavior_cover_group, k_insert_wait_after_cover_group);
		actor->alert_decay_ticks = 0;
		actor->alert_state = desired;
	}
	else
		++actor->alert_decay_ticks;
	if (actor->alert_state >= k_actor_combat_alertness)
		actor->has_reached_combat_alertness = true;
}

// Gives one of three tiers for how fast the actor notices props: 2 from alert state 3 on, else 1 from
// activity mode 4 on, else 0.
// @retail 0x263d30
long actor_get_detection_tier(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long result;
	if (actor->alert_state >= k_alert_fast_notice)
		result = k_fast_notice_tier;
	else
		result = actor->activity_mode >= _activity_alert;
	return result;
}

// Returns the tracking view by reference index, or NULL. The expanded pool lookup
// keeps the index and pointer checks together in the caller.
PRIVATE __forceinline s_prop_tracking_view *actor_tracked_prop_view(long prop_ref_index)
{
	s_prop_node_view *node = prop_node_get(prop_ref_index);
	s_prop_tracking_view *result = NULL;
	if (node->tracking_index != NONE)
	{
		byte *base = g_prop_trackings->data +
			(node->tracking_index & k_record_pool_index_mask) * sizeof(s_prop_tracking);
		if (base)
			result = &((s_prop_tracking *)base)->view;
	}
	return result;
}

// Sets or clears the unreachable mark and rescores the prop if it has a tracking record.
// @retail 0x265c30
void prop_mark_unreachable(long prop_ref_index, long actor_index, bool active)
{
	s_prop_tracking_view *view = actor_tracked_prop_view(prop_ref_index);
	if (view)
	{
		if (active)
			view->unreachable_time = g_game_time_globals->game_time;
		else
			view->unreachable_time = NONE;
		view->target_score = actor_score_target(actor_index, prop_ref_index);
	}
}

// Set the target or clear it for NONE. Rescore the old and new targets if tracked.
// @retail 0x267770
void actor_change_combat_focus(long prop_ref_index, long actor_index)
{
	long const *actor_reference = &actor_index;
	s_actor_view *actor = actor_get(actor_index);
	long previous = actor->current_target_prop_ref_index;
	actor->current_target_prop_ref_index = prop_ref_index;
	if (previous != NONE)
	{
		s_prop_tracking_view *view = actor_tracked_prop_view(previous);
		if (view)
			view->target_score = actor_score_target(*actor_reference, previous);
	}
	if (prop_ref_index != NONE)
	{
		s_prop_tracking_view *view = actor_tracked_prop_view(prop_ref_index);
		if (view)
			view->target_score = actor_score_target(*actor_reference, actor->current_target_prop_ref_index);
	}
}

// Return the prop's threat level and save it if tracked. A noticed living enemy requires tracking.
// Recent attackers outrank other living enemies even when remembered.
// Other remembered enemies lose urgency as the search progresses.
// @retail 0x267180
short prop_update_threat_level(s_prop_ref *node)
{
	s_prop_tracking_view *view = NULL;
	if (node->tracking_index != NONE)
	{
		s_prop_tracking *tracking = tracking_get(node->tracking_index);
		if (tracking)
			view = &tracking->view;
	}
	long result;
	short state = node->state;
	if (!state)
		result = _threat_none;
	else if (node->type != _prop_enemy && node->type != _prop_enemy_body)
		result = _threat_none;
	else if (prop_observation_get_from_ref(node)->has_depleted_body)
		result = _threat_dead;
	else if (view->is_recent_attacker)
		result = _threat_recent_hit;
	else if (state >= _prop_perceived && state <= _prop_just_lost)
	{
		// Beyond point-blank range, recent fire counts only if the enemy faces the actor.
		result = _threat_perceived;
		if (node->visual_detection_level >= _detection_faint)
		{
			if (node->distance < k_point_blank_range)
				result = _threat_point_blank;
			else
			{
				if (node->distance < k_nearby_threat_range)
					result = _threat_nearby;
				char facing = view->facing_category;
				if (facing <= _facing_toward)
				{
					result = _threat_facing;
					if (prop_observation_get_from_ref(node)->has_fired_recently)
					{
						result = _threat_off_axis_fire;
						if (facing <= _facing_closely)
							result = _threat_aimed_fire;
					}
				}
			}
		}
	}
	else if (state >= _prop_remembered)
	{
		// An unchecked position can keep the higher rating for one second after the last sighting.
		if (view->is_search_complete)
			result = _threat_search_complete;
		else if (view->is_last_position_checked)
			result = _threat_position_checked;
		else if ((g_game_time_globals->game_time - view->last_seen_time) * g_game_time_globals->seconds_per_tick <
			k_recent_sighting_seconds && view->threat_level >= _threat_recently_seen)
			result = _threat_recently_seen;
		else
			result = _threat_remembered;
	}
	if (view)
		view->threat_level = (short)result;
	return (short)result;
}

// Recalculates the target score for every prop the actor tracks.
// @retail 0x265cb0
void actor_refresh_target_scores(long actor_index)
{
	s_iterator iterator;
	iterator.next = actor_get(actor_index)->first_prop_ref_index;
	s_prop_node_view *node;
	while ((node = actor_next_prop(&iterator)) != NULL)
	{
		s_prop_view_fields *view = prop_node_view(node);
		if (view)
			view->target_score = actor_score_target(actor_index, iterator.index);
	}
}

// Clears the recent attacker flag and its timer for every prop the actor tracks.
// @retail 0x265bb0
void actor_clear_recent_attacker_flags(long actor_index)
{
	s_iterator iterator;
	iterator.next = actor_get(actor_index)->first_prop_ref_index;
	s_prop_node_view *node;
	while ((node = actor_next_prop(&iterator)) != NULL)
	{
		s_prop_tracking_view *view = actor_tracked_prop_view(iterator.index);
		if (view)
		{
			view->is_recent_attacker = false;
			view->attacker_age_ticks = NONE;
		}
	}
}

/* Return combat strength, or zero for NONE, a dead unit or a nonunit.
   An actor uses its character's strength. Without an actor, a player can use the strength
   set in the AI globals. The base is zero otherwise. Add the seat strength and both weapon strengths.
   An actor in aggressive pursuit also gets a bonus if the AI globals supply it.
   A gunner can use the weapon holder's active weapon. */
// @retail 0x267370
real unit_get_combat_strength(long object_index)
{
	real result = 0.0f;
	if (object_index != NONE)
	{
		s_unit_record *object = (s_unit_record *)object_get(object_index);
		s_ai_globals_definition *settings = NULL;
		if (g_globals_tag->ai_globals_count > 0)
			settings = g_globals_tag->ai_globals;
		// Only the common object fields are valid until the unit type check passes.
		if (!(bool)object->body_depleted && ((1 << object->object_type) & k_object_unit_mask))
		{
			s_actor_view *actor = NULL;
			long actor_index = object->actor_index;
			if (actor_index != NONE)
				actor = actor_get(actor_index);
			long primary_weapon;
			if (actor)
			{
				result = character_general_settings_get(actor->character_index)->combat_strength;
				primary_weapon = actor_find_active_weapon(actor_index);
			}
			else
			{
				primary_weapon = unit_inventory_weapon_index(object_index, object->primary_weapon_slot);
				if (object->controlling_player != NONE && settings)
					result = settings->player_combat_strength;
			}
			long secondary_weapon = unit_inventory_weapon_index(object_index, object->secondary_weapon_slot);

			// The vehicle tag stores seats as an untyped array. Each weapon has its own tag.
			if (object->parent_index != NONE)
			{
				s_slot_object_view *parent = object_get(object->parent_index);
				if (parent->type == _object_kind_vehicle && object->parent_seat_index != NONE)
				{
					s_unit_definition *tag = (s_unit_definition *)g_tag_instances[
						parent->tag_index & k_tag_index_mask].bytes;
					s_unit_seat_definition *seats = (s_unit_seat_definition *)tag->unit.seats.address;
					result = seats[object->parent_seat_index].combat_strength + result;
				}
			}
			if (primary_weapon != NONE)
				result = ((s_weapon_definition const *)g_tag_instances[
					object_get(primary_weapon)->tag_index & k_tag_index_mask].bytes)->combat_strength + result;
			if (secondary_weapon != NONE)
				result = ((s_weapon_definition const *)g_tag_instances[
					object_get(secondary_weapon)->tag_index & k_tag_index_mask].bytes)->combat_strength + result;
			if (actor && actor->is_pursuing_aggressively && settings)
				result = settings->aggressive_pursuit_bonus + result;
		}
	}
	return result;
}

// Stores how much stronger the enemy is than the actor, with a minimum of zero.
// @retail 0x267700
void prop_update_strength_advantage(long actor_index, s_prop_ref *node, s_ai_prop *prop, s_prop_tracking_view *view)
{
	s_prop_ref *const *node_reference = &node;
	s_actor_view *actor = actor_get(actor_index);
	real advantage;
	if (prop->actor_index != NONE)
		advantage = actor_get(prop->actor_index)->combat_strength;
	else
		advantage = unit_get_combat_strength((*node_reference)->object_index);
	advantage -= actor->combat_strength;
	if (advantage < 0.0f)
		view->strength_advantage = 0.0f;
	else
		view->strength_advantage = advantage;
}

// Rate a position as 2 in the line of fire, 1 nearby or 0 outside.
// The position must be within 30 horizontal degrees of the firing direction.
// Project the horizontal displacement from the shooter onto the horizontal firing direction.
// Travel that distance along the original firing direction. Measure the horizontal gap
// and the height of the position relative to the resulting point.
// A horizontal gap below 0.6 units and height between -0.5 and 0.9 give 2.
// A gap below 1.1 and height between -0.8 and 1.2 give at least 1.
// All bounds are strict. Other positions score 0.
// @retail 0x267a80
short ai_rate_firing_line_proximity(point3f const *point, vector3f const *direction, point3f const *position, real *distance, vector3f *offset_to_line)
{
	long result = 0;
	vector3f *offset = offset_to_line;
	if (distance)
		*distance = 0.0f;
	if (offset)
		*offset = *g_real_math_zero_vector3d;
	// The optional outputs give horizontal distance from point and, inside the cone, the offset toward the line.
	// Both stay zero if the firing direction has no appreciable horizontal component.
	point2f planar = direction->xy;
	real magnitude = (real)sqrt(planar.x * planar.x + planar.y * planar.y);
	if (fabs(magnitude) < k_real_epsilon)
		magnitude = 0.0f;
	else
	{
		real scale = 1.0f / magnitude;
		planar.x *= scale;
		// The volatile read forces the original reload after scaling the first component.
		planar.y = ((point2f volatile *)&planar)->y * scale;
	}
	if (magnitude > 0.0f)
	{
		vector3f delta;
		delta.i = position->x - point->x;
		delta.j = position->y - point->y;
		delta.k = position->z - point->z;
		real length = (real)sqrt(delta.i * delta.i + delta.j * delta.j);
		if (distance)
			*distance = length;

		// The cone test uses horizontal distance, but the projected shot can rise or fall.
		real projection = delta.i * planar.x + delta.j * planar.y;
		if (projection > length * k_cosine_30_degrees)
		{
			real scale = 0.0f - projection;
			delta.i = direction->i * scale + delta.i;
			delta.j = direction->j * scale + delta.j;
			delta.k = direction->k * scale + delta.k;
			if (offset)
			{
				offset->i = 0.0f - delta.i;
				offset->j = 0.0f - delta.j;
				offset->k = 0.0f - delta.k;
			}
			if (delta.k > k_direct_line_bottom && delta.k < k_direct_line_top)
				result = k_line_direct;
			else if (delta.k > k_near_line_bottom && delta.k < k_near_line_top)
				result = k_line_near;
			else
				goto done;
			real squared = delta.i * delta.i + delta.j * delta.j;
			if (squared < k_direct_line_radius_squared)
				goto done;
			if (squared < k_near_line_radius_squared)
			{
				result = k_line_near;
				goto done;
			}
		}
	}
	result = 0;
done:
	return (short)result;
}

// Returns true with the direction of a possible shot for the friendly fire check.
// A player needs an AI player record and either recent fire or aim less than 60 degrees
// from a noticed hostile while the observer counts hostiles. An AI actor must be in combat
// with a firing target, a tracked threat above _threat_perceived and a nonzero combat direction.
// On false, a player can supply aim and an actor can write zero. Swarms leave direction untouched.
// @retail 0x267840
bool prop_get_firing_direction(long actor_index, long prop_ref_index, vector3f *direction)
{
	s_actor_view *actor = actor_get(actor_index);
	s_prop_ref *node = prop_ref_get(prop_ref_index);
	s_ai_prop *prop = prop_get(node->prop_index);
	s_actor_object_observation *observation = prop_observation_get_from_ref(node);
	bool result = false;
	if (!prop->is_swarm)
	{
		if (prop->is_player_controlled)
		{
			s_slot_object_view *object = object_get(prop->object_index);
			s_ai_player *player;
			if (object->player_index != NONE && (player = ai_player_get(object->player_index)) != NULL)
			{
				// Even a shot tick of zero counts for the first 2.5 seconds.
				if (observation->has_fired_recently)
					result = true;
				else
				{
					long now = g_game_time_globals->game_time;
					long rounded = real_to_long((real)g_game_time_globals->ticks_per_second * k_recent_player_shot_seconds);
					long elapsed = now - player->last_shot_time;
					result = false;
					if (elapsed < rounded)
						result = true;
				}

				unit_get_aim_direction(node->object_index, direction);
				// Aim less than 60 degrees from a noticed hostile also counts.
				if (!result && actor->hostile_prop_count > 0)
				{
					s_iterator iterator;
					actor_prop_iterator_begin(actor_index, &iterator);
					s_prop_ref *other;
					while ((other = actor_prop_iterator_step(&iterator)) != NULL)
					{
						if (other->state >= _prop_perceived && prop_get(other->prop_index)->is_hostile)
						{
							s_actor_object_observation *other_observation = prop_observation_get_from_ref(other);
							vector3f delta;
							vector3d_from_points3d(&observation->position, &other_observation->position, &delta);
							if (vector3f_normalize_get_length(&delta) > 0.0f &&
								direction->i * delta.i + direction->j * delta.j + direction->k * delta.k > k_cosine_60_degrees)
							{
								result = true;
								break;
							}
						}
					}
				}
			}
		}
		else if (prop->actor_index != NONE)
			result = actor_get_firing_direction(prop->actor_index, direction);
	}
	else
		result = false;
	return result;
}

// Checks whether the base strength of the character meets the global actor threshold.
// @retail 0x267550
bool actor_has_high_base_strength(long actor_index)
{
	s_actor_creation_definition *definition = character_general_settings_get(actor_get(actor_index)->character_index);
	bool result = false;
	if (definition && g_globals_tag->ai_globals_count > 0)
		result = definition->combat_strength >= g_globals_tag->ai_globals->actor_threshold;
	return result;
}

// Return true if the selected weapon's combat strength meets or exceeds the global weapon threshold.
// The header table is read after the empty slot check to match the original's code.
// @retail 0x2675f0
bool unit_weapon_is_high_threat(long object_index)
{
	// The unit record gives the selected inventory slot and the weapon in it.
	s_unit_record *object = (s_unit_record *)object_get(object_index);
	long held_index = NONE;
	short selected = object->primary_weapon_slot;
	if (selected != NONE)
		held_index = object->weapon_object_indices[selected];
	bool result = false;
	if (held_index != NONE && g_globals_tag->ai_globals_count > 0)
	{
		s_ai_globals_definition *thresholds = g_globals_tag->ai_globals;
		real held_strength = ((s_weapon_definition const *)g_tag_instances[
			((s_object_header_datum *)((s_record_pool volatile *)g_object_headers)->data)
				[held_index & k_object_pool_index_mask].object->definition_index & k_tag_index_mask].bytes)->combat_strength;
		result = thresholds->object_threshold <= held_strength;
	}
	return result;
}

#pragma inline_depth(0)
// Returns the threat level of the actor's current target, or no threat if the actor has no tracked target.
// The target lookup stays out of line to match the original's code.
// @retail 0x2684f0
short actor_get_target_threat_level(s_actor_view *actor)
{
	if (actor->current_target_prop_ref_index != NONE)
	{
		s_prop_view_fields *view = prop_view_fields_get(actor->current_target_prop_ref_index);
		if (view)
			return view->threat_level;
	}
	return _threat_none;
}
#pragma inline_depth(255)

// Update threat, friendly fire warnings and activity. Threat rises faster than it falls.
// Moving toward recent player fire can cancel the movement goal.
// @retail 0x267c50
void actor_update_threat_and_friendly_fire(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	// The second pointer to the same actor preserves the original's code.
	s_actor_view *situation = actor;

	// Recent damage distinguishes the most urgent threats.
	situation->felt_threat = 0.0f;
	short level = situation->threat_level;
	s_tag_header_globals *globals = g_globals_tag;
	if (globals && globals->ai_globals_count > 0)
	{
		s_ai_globals_definition *ai_globals = globals->ai_globals;
		if (level >= _threat_recent_hit)
		{
			real body_threshold = k_default_heavy_damage, shield_threshold = k_default_heavy_damage;
			s_character_vitality_settings *settings = (s_character_vitality_settings *)character_vitality_settings_get(actor->character_index);
			if (settings)
			{
				if (settings->heavy_body_damage_threshold > 0.0f)
					body_threshold = settings->heavy_body_damage_threshold;
				if (settings->heavy_shield_damage_threshold > 0.0f)
					shield_threshold = settings->heavy_shield_damage_threshold;
			}
			if (situation->recent_body_damage > body_threshold)
				situation->felt_threat = ai_globals->heavy_body_damage_threat;
			else if (situation->recent_body_damage > 0.0f)
				situation->felt_threat = ai_globals->light_body_damage_threat;
			else if (situation->recent_shield_damage > shield_threshold)
				situation->felt_threat = ai_globals->heavy_shield_damage_threat;
			else
				situation->felt_threat = ai_globals->recent_hit_threat;
		}
		else if (level >= _threat_point_blank)
			situation->felt_threat = ai_globals->point_blank_threat;
		else if (level >= _threat_aimed_fire)
			situation->felt_threat = ai_globals->aimed_fire_threat;
		else if (level >= _threat_off_axis_fire)
			situation->felt_threat = ai_globals->off_axis_fire_threat;
		else if (level >= _threat_facing)
			situation->felt_threat = ai_globals->facing_enemy_threat;
		else
			situation->felt_threat = 0.0f;
	}

	// The half-life is a quarter second rising and one second falling, rounded to ticks.
	real decay;
	if (situation->felt_threat > situation->smoothed_threat)
		decay = expf(k_negative_log_two / real_to_long((real)g_game_time_globals->ticks_per_second * k_threat_rise_half_life_seconds));
	else
		decay = expf(k_negative_log_two / real_to_long((real)g_game_time_globals->ticks_per_second));
	real difference = situation->felt_threat - situation->smoothed_threat;
	real blend = 1.0f - decay;
	situation->smoothed_threat += difference * blend;

	// Only actors on foot whose team is not an enemy of the players check for friendly fire.
	// Aggressive pursuit, a command script, retreat or melee suspends the check and clears the warnings.
	if (actor->team != NONE && !team_is_enemy(actor->team, k_ai_player_team) &&
		situation->vehicle_index == NONE && !situation->is_pursuing_aggressively && actor->first_command_script_index == NONE &&
		actor_behavior_find_level(actor_index, _behavior_retreat_group) == NONE &&
		actor_behavior_find_level(actor_index, _behavior_melee) == NONE &&
		actor_behavior_find_level(actor_index, _behavior_leap_melee) == NONE)
	{
		bool moving_toward = false, in_player_line = false;
		bool check_target = actor_get_target_threat_level(actor) > _threat_perceived;
		vector3f target_direction;
		if (check_target)
		{
			s_prop_tracking_view *view = prop_view_get_by_index(situation->current_target_prop_ref_index);
			if (view)
				target_direction = view->direction_to_object;
		}

		// At high alert, check the ally's line of fire and the actor's own line through its target.
		if (actor->alert_state > k_friendly_fire_alert_threshold)
		{
			s_iterator iterator;
			actor_prop_iterator_begin(actor_index, &iterator);
			s_prop_ref *node;
			while ((node = actor_prop_iterator_step(&iterator)) != NULL)
			{
				s_actor_object_observation *observation = prop_observation_get_from_ref(node);
				if (!prop_get(node->prop_index)->is_hostile && !prop_observation_get_from_ref(node)->has_depleted_body &&
					!prop_get(node->prop_index)->is_swarm &&
					(prop_get(node->prop_index)->is_player_controlled || observation->vehicle_index == NONE))
				{
					vector3f direction;
					if (prop_get_firing_direction(actor_index, iterator.index, &direction))
					{
						bool recent_fire = false;
						vector3f offset = {0.0f, 0.0f, 0.0f};
						short proximity = ai_rate_firing_line_proximity(&observation->position, &direction,
							&situation->position, NULL, &offset);
						if (proximity >= k_line_near)
						{
							situation->in_friendly_firing_line = true;
							if (prop_get(node->prop_index)->is_player_controlled)
							{
								situation->in_player_firing_line = true;
								in_player_line = true;
							}
						}
						if (observation->has_fired_recently)
							recent_fire = true;
						else
						{
							long player_index = object_get(node->object_index)->player_index;
							s_ai_player *player;
							if (player_index != NONE && (player = ai_player_get(player_index)) != NULL)
								recent_fire = game_time_clock_tick_count() - player->last_shot_time <
									real_to_long((real)g_game_time_globals->ticks_per_second * k_recent_player_shot_seconds);
						}

						// Look 0.4 units ahead to see whether the actor is about to cross player fire.
						if (prop_get(node->prop_index)->is_player_controlled && recent_fire)
						{
							real distance_squared = offset.k * offset.k + offset.j * offset.j + offset.i * offset.i;
							if (distance_squared < k_firing_line_check_radius_squared && situation->is_moving)
							{
								vector3f movement = situation->path_direction;
								if (vector3f_normalize_get_length(&movement) > 0.0f)
								{
									point3f ahead;
									ahead.x = movement.i * k_firing_line_lookahead + situation->position.x;
									ahead.y = movement.j * k_firing_line_lookahead + situation->position.y;
									ahead.z = movement.k * k_firing_line_lookahead + situation->position.z;
									short projected = ai_rate_firing_line_proximity(&observation->position, &direction, &ahead, NULL, NULL);
									if ((projected > proximity ? projected : proximity) >= k_line_near)
									{
										real dot = movement.k * offset.k + movement.j * offset.j + movement.i * offset.i;
										if (dot > (distance_squared < k_firing_line_inner_radius_squared ? 0.0f : k_cosine_30_degrees))
										{
											situation->entering_player_firing_line = true;
											moving_toward = true;
										}
									}
								}
							}
						}
					}
					if (check_target && ai_rate_firing_line_proximity(&situation->position, &target_direction,
						&observation->position, NULL, NULL) >= k_line_direct)
						situation->friend_blocks_target = true;
				}
			}
		}

		// Approaching player fire cancels the movement goal and starts both timers, one second for the pause and 1.5 for crouching.
		// The actor adds its claimed firing position to its history if it has one and it is new.
		if (moving_toward)
		{
			actor_remember_firing_position(actor_index, situation->claimed_firing_position, true);
			actor_reset_movement_goal(actor_index);
			situation->firing_line_pause_ticks = (short)real_to_long((real)g_game_time_globals->ticks_per_second);
		}
		else if (situation->firing_line_pause_ticks > 0)
			--situation->firing_line_pause_ticks;
		else
			situation->entering_player_firing_line = false;

		// Just being in the player's line of fire renews only the crouch timer. Expiry can erase a new ally warning.
		if (in_player_line || moving_toward)
			situation->firing_line_crouch_ticks = (short)real_to_long((real)g_game_time_globals->ticks_per_second * k_firing_line_crouch_seconds);
		else if (situation->firing_line_crouch_ticks > 0)
			--situation->firing_line_crouch_ticks;
		else
		{
			situation->in_player_firing_line = false;
			situation->entering_player_firing_line = false;
			situation->in_friendly_firing_line = false;
			situation->friend_blocks_target = false;
		}
	}
	else
	{
		situation->in_friendly_firing_line = false;
		situation->in_player_firing_line = false;
		situation->friend_blocks_target = false;
		situation->entering_player_firing_line = false;
		situation->firing_line_pause_ticks = 0;
		situation->firing_line_crouch_ticks = 0;
	}

	// Below alert level 3, activity determines how quickly the actor notices new props.
	if (actor->alert_state >= k_alert_hazard)
		actor->activity_mode = _activity_alert;
	else
		actor->activity_mode = actor->alert_state >= k_alert_baseline ? _activity_intermediate : _activity_low;
}

// Checks whether the actor behind a prop meets the global threshold for base strength.
// @retail 0x2675b0
bool prop_has_strong_actor(long prop_ref_index)
{
	s_prop_node_view *node = prop_node_get(prop_ref_index);
	s_ai_prop *prop = prop_get(node->prop_index);
	bool result = false;
	if (prop->actor_index != NONE)
		result = actor_has_high_base_strength(prop->actor_index);
	return result;
}

// Checks whether the unit behind a prop has a selected weapon that meets the global strength threshold.
// The prop lookup and the header read that checks the object type stay separate to match the original's code.
// @retail 0x267680
bool prop_has_powerful_weapon(long prop_ref_index)
{
	s_prop_node_view volatile *node = prop_node_get(prop_ref_index);
	long object_index = node->object_index;
	long type = ((s_object_header_view *)g_object_headers->data)[object_index & k_object_pool_index_mask].type;
	bool result = false;
	if ((1 << type) & k_object_unit_mask)
		result = unit_weapon_is_high_threat(object_index);
	return result;
}

// Checks whether the actor's unit has a selected weapon that meets the global strength threshold.
// The unit index is read before the weapon lookup to match the original's code.
// @retail 0x2676d0
bool actor_has_powerful_weapon(long actor_index)
{
	s_actor_view volatile *actor = actor_get(actor_index);
	long object_index = actor->unit_index;
	bool result = false;
	if (object_index != NONE)
		result = unit_weapon_is_high_threat(object_index);
	return result;
}

// Estimates how much attention an enemy pays to the actor on a scale from 0 to 1.
// Recent attackers score 1. Others score less as they turn away and zero if they face away
// or the actor cannot see them clearly. Stored attention rises at once and declines gradually.
// @retail 0x2672e0
void prop_update_enemy_attention(s_prop_tracking_view *view, s_prop_ref const *node)
{
	// The extra indirection keeps the node pointer on the stack.
	s_prop_ref const *const *node_reference = &node;
	if (view->enemy_attention > 1.0f)
		view->enemy_attention = 1.0f;
	real attention = 1.0f;
	if (!view->is_recent_attacker)
	{
		if ((*node_reference)->visual_detection_level < _detection_clear || view->facing_category == _facing_away)
			attention = 0.0f;
		else if (view->facing_category == _facing_sideways)
			attention = k_sideways_attention;
		else if (view->facing_category == _facing_toward)
			attention = k_facing_attention;
		else
			attention = k_close_facing_attention;
	}
	if (!(attention >= view->enemy_attention))
		attention = attention * (1.0f - k_attention_retained_per_tick) + view->enemy_attention * k_attention_retained_per_tick;
	view->enemy_attention = attention;
}

// Returns the private tracking view for this reference, or NULL if it has none.
PRIVATE inline s_prop_tracking_view *prop_tracking_view_if_present(s_prop_ref *node)
{
	s_prop_tracking_view *result = NULL;
	if (node->tracking_index != NONE)
	{
		s_prop_tracking *tracking = tracking_get(node->tracking_index);
		if (tracking)
			result = &tracking->view;
	}
	return result;
}

// Advance the prop's event, death and sight timers and the time since it hit the actor.
// The timer clears the recent attacker flag at 1.5 seconds unless it was cleared earlier.
// @retail 0x263670
void prop_ref_tick_timers(s_prop_ref *node)
{
	short *countdown = &node->event_remaining_ticks;
	if (*countdown > 0)
	{
		--*countdown;
		if (*countdown == 0)
			node->recent_event_type = NONE;
	}
	s_actor_object_observation *observation = prop_observation_get_from_ref(node);
	s_prop_tracking_view *view = prop_tracking_view_if_present(node);
	// The timer uses a byte offset to preserve the observation reads and match the original's code.
	if (observation->has_depleted_body)
		++*(short *)((byte *)observation + offsetof(s_actor_object_observation, depleted_body_ticks));
	else
		*(short *)((byte *)observation + offsetof(s_actor_object_observation, depleted_body_ticks)) = 0;
	if (view)
	{
		short *age = &view->attacker_age_ticks;
		if (*age != NONE)
		{
			++*age;
			if ((real)*age * g_game_time_globals->seconds_per_tick >= k_recent_attacker_seconds)
			{
				view->is_recent_attacker = false;
				*age = NONE;
			}
		}
		short *remaining = &view->lost_sight_grace_ticks;
		if (*remaining > 0)
			--*remaining;
		short *duration = &view->visible_ticks;
		if (node->visual_detection_level >= _detection_faint)
		{
			if (*duration < k_maximum_prop_ticks)
				++*duration;
		}
		else
			*duration = 0;
	}
}

// Return true if a destroyed object has a body part awaiting a check for the next damage stage.
// If requested, give the ticks remaining for the first such part, or NONE if there is none.
// @retail 0x2651e0
bool object_has_pending_region_damage(long object_index, short *remaining_ticks_out)
{
	s_object_common_datum *object = ((s_object_header_datum *)g_object_headers->data)[
		object_index & k_object_pool_index_mask].object;
	bool result = false;
	short remaining_ticks = NONE;
	if (TEST_FIELD_BIT(object->body_depleted))
	{
		long count = (dword)(long)object->region_states_size / sizeof(s_object_region_state);
		// The damage states of the body parts start at a byte offset from the object.
		s_object_region_state *states = (s_object_region_state *)((byte *)object + object->region_states_offset);
		remaining_ticks = k_maximum_prop_ticks;
		for (short i = 0; i < count; i++)
		{
			s_object_region_state *state = &states[i];
			if ((state->pending & k_pending_ticks_mask) > 0)
			{
				if (state->pending_ticks < (word)remaining_ticks)
				{
					remaining_ticks = state->pending >> k_pending_ticks_shift;
					result = true;
				}
				break;
			}
		}
	}
	short *output = remaining_ticks_out;
	if (output)
	{
		if (result)
			*output = remaining_ticks;
		else
			*output = NONE;
	}
	return result;
}

// Rate how directly a prop faces the actor. Supply two unit vectors. direction points
// from the actor to the prop and facing points where the prop looks.
// Measure the angle between facing and the direction back to the actor.
// Return 4 for an angle of 90 degrees or more. Otherwise return 0 for aim within
// about 7 degrees or a miss under 0.5 units, 1 within about 25 degrees or a miss under
// 1.5 units, 2 for an angle under 60 degrees and 3 for the remaining angles.
// @retail 0x264260
long prop_classify_facing(vector3f const *direction, vector3f const *facing, real distance)
{
	real cosine = 0.0f - (direction->k * facing->k + direction->j * facing->j + direction->i * facing->i);
	real lateral;
	if (cosine <= 0.0f)
		lateral = k_no_forward_intersection;
	else if (cosine >= 1.0f)
		lateral = 0.0f;
	else
		lateral = (real)(sqrt(1.0f - cosine * cosine) * distance);

	if (cosine > k_direct_facing_cosine || lateral < k_direct_facing_distance)
		return _facing_directly;
	if (cosine > k_close_facing_cosine || lateral < k_close_facing_distance)
		return _facing_closely;
	if (cosine > k_cosine_60_degrees)
		return _facing_toward;
	if (cosine > 0.0f)
		return _facing_sideways;
	return _facing_away;
}

/* Rows are actor detection tiers. Columns run from no detection through faint, clear and high.
   actor_get_detection_tier selects only the first three rows. */
short const g_actor_prop_notice_rate_table[k_notice_table_rows][k_detection_level_count] =
{
	{k_notice_never, k_notice_never,           k_first_notice_duration,  k_third_notice_duration},
	{k_notice_never, k_first_notice_duration,  k_second_notice_duration, k_third_notice_duration},
	{k_notice_never, k_second_notice_duration, k_third_notice_duration,  k_notice_immediate},
	{k_notice_never, k_third_notice_duration,  k_notice_immediate,       k_notice_immediate}
};

// Returns progress per tick toward noticing or reacquiring a prop, or zero without perception settings.
// Allies, projectiles, vehicles without actors and enemies in vehicles get 1, enough to notice at once.
// Enemies without a recorded vehicle and bodies use the timing table.
// No object gets type 5 or 8. _prop_kind_body_timing (5) would use the table and
// _prop_kind_immediate_notice (8) would get 1.
// @retail 0x2683f0
real actor_get_prop_notice_increment(long actor_index, long prop_ref_index, short detection_level)
{
	real result = 0.0f;
	s_sight_range_settings *definition = (s_sight_range_settings *)actor_get_character_perception_settings(actor_index);
	if (definition)
	{
		s_prop_ref *node = prop_ref_get(prop_ref_index);
		switch (node->type)
		{
		case _prop_ally:
			result = 1.0f;
			break;
		case _prop_projectile:
			result = 1.0f;
			break;
		case _prop_vehicle_without_actor:
			result = 1.0f;
			break;
		case _prop_kind_immediate_notice:
			result = 1.0f;
			break;
		case _prop_enemy:
			if (prop_observation_get_from_ref(node)->vehicle_index != NONE)
			{
				result = 1.0f;
				break;
			}
		case _prop_kind_body_timing:
		case _prop_enemy_body:
		case _prop_ally_body:
			// Enemies with no recorded vehicle fall through to the body timing table.
			switch (g_actor_prop_notice_rate_table[(short)actor_get_detection_tier(actor_index)][detection_level])
			{
			case k_notice_never:
				break;
			case k_first_notice_duration:
				result = definition->notice_durations[0] > 0.0f ? g_game_time_globals->seconds_per_tick / definition->notice_durations[0] : 1.0f;
				break;
			case k_second_notice_duration:
				result = definition->notice_durations[1] > 0.0f ? g_game_time_globals->seconds_per_tick / definition->notice_durations[1] : 1.0f;
				break;
			case k_third_notice_duration:
				result = definition->notice_durations[2] > 0.0f ? g_game_time_globals->seconds_per_tick / definition->notice_durations[2] : 1.0f;
				break;
			case k_notice_immediate:
				result = 1.0f;
				break;
			default:
				__assume(0);
			}
			break;
		}
	}
	return result;
}

// Returns the object index of the current target, which the caller has already checked.
static __forceinline long target_object(s_actor_view const *actor)
{
	return prop_ref_get(actor->current_target_prop_ref_index)->object_index;
}

// Count the prop if it passes the caller's detection or distance test.
static inline void count_prop(char *count, bool test)
{
	if (test)
		++*count;
}

// Converts the whole seconds in the stare delays to game ticks.
static inline long wait_in_ticks(long seconds)
{
	return g_game_time_globals->ticks_per_second * seconds;
}

// Requests a spoken line from the actor to the player who stares at it.
static __forceinline void request_stare_line(short type, long actor_index, short slot)
{
	long player_index = g_ai_player_records[slot].player_index;
	s_player_datum *player = event_player_get(player_index);
	ai_dialogue_request_actor_line(type, actor_index, NULL, player->unit_index, NONE);
}

// Rounds the vehicle occupant's attention interval to game ticks.
static inline long rounded_wait_in_ticks(real seconds)
{
	return real_to_long((real)g_game_time_globals->ticks_per_second * seconds);
}

// Returns whether the actor is watching a player. The slot indexes the AI's player records.
static inline bool any_slot_chosen(s_actor_view const *actor)
{
	return actor->attention_player_slot != NONE;
}

// Return true for the selected slot, including NONE when no player is selected.
static inline bool slot_chosen(s_actor_view const *actor, short slot)
{
	return actor->attention_player_slot == slot;
}

// Return true if another slot is selected. For NONE, any selected player counts.
static __forceinline bool other_slot_chosen(s_actor_view const *actor, short slot)
{
	return any_slot_chosen(actor) && actor->attention_player_slot != slot;
}

// Restarts both attention timers without changing the selected player.
static inline void clear_player_counters(s_actor_view *actor)
{
	actor->player_attention_ticks = 0;
	actor->player_attention_loss_ticks = 0;
}

// Stops watching the selected player and clears both attention timers.
static inline void reset_choice(s_actor_view *actor)
{
	clear_player_counters(actor);
	actor->attention_player_slot = NONE;
}

// Returns true after normalizing velocity and writing its projection along direction.
// If the speed is below k_real_epsilon, returns false and leaves the output unchanged.
static inline bool project_movement(vector3f *velocity, vector3f const *direction, real *component)
{
	if (!(vector3f_normalize_get_length(velocity) > 0.0f))
		return false;
	*component = dot3f(velocity, direction);
	return true;
}

// Counts enemies and nearby allies and finds the greatest threat among noticed, tracked living props.
// Allies fighting the same target can count as close even at a distance.
// The tracked prop with the highest positive score wins. If none scores above zero, the actor drops its target.
// The actor updates its alertness, reacts to stares and, in certain vehicles, can watch a player on foot.
// @retail 0x266640
void actor_assess_combat_situation(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long best_target = NONE, most_threatening = NONE;
	// Byte addressing keeps the counter updates separate from the other actor fields.
	byte *actor_bytes = (byte *)actor;
	short highest_threat = _threat_none;
	real best_score = 0.0f;
	// This clears the counters, last tick's threat selection and the four bytes after it.
	memset(&actor->hostile_prop_count, 0, k_actor_threat_summary_bytes);

	// The same pass measures danger and compares the target scores already on record.
	s_iterator iterator;
	actor_prop_iterator_begin(actor_index, &iterator);
	s_prop_ref *entry;
	while ((entry = actor_prop_iterator_step(&iterator)) != NULL)
	{
		s_prop_ref *node = entry;
		long index = iterator.index;
		s_prop_tracking_view *view = prop_view_get_from_ref(node);
		s_actor_object_observation *observation = prop_observation_get_from_ref(node);
		s_ai_prop *prop = prop_get(node->prop_index);
		if (node->state >= _prop_perceived)
		{
			if (!view)
				continue;
			if (!prop_observation_get_from_ref(node)->has_depleted_body)
			{
				short level = prop_update_threat_level(node);
				if (level > highest_threat)
				{
					highest_threat = level;
					most_threatening = index;
				}
				if (prop_get(node->prop_index)->is_hostile)
				{
					prop_update_enemy_attention(view, node);
					prop_update_strength_advantage(actor_index, node, prop, view);
					count_prop(&actor->detected_hostile_count, node->visual_detection_level >= _detection_faint);
					++ASSESSMENT_FIELD(actor_bytes, char, hostile_prop_count);
				}
				else if (node->type == _prop_ally)
				{
					s_slot_object_view *object = object_get(node->object_index);
					s_actor_view *other = object->actor_index == NONE ? NULL : actor_get(object->actor_index);
					bool close = false;
					bool nearby = false;
					// Distant allies fighting the same target also count as close.
					if (node->distance < k_close_ally_distance)
						close = true;
					else if (observation->has_combat_behavior && other &&
						actor->current_target_prop_ref_index != NONE && other->current_target_prop_ref_index != NONE &&
						target_object(actor) == target_object(other))
						close = true;
					if (view->visibility == _perception_full || view->visibility == _perception_limited)
						nearby = node->distance < k_nearby_ally_distance;
					count_prop(&actor->close_ally_count, close);
					count_prop(&actor->nearby_ally_count, nearby);
				}
			}
		}

		// A remembered enemy can still be the best target. Even a body competes on its stored score.
		if (view && view->target_score > best_score)
		{
			best_target = index;
			best_score = view->target_score;
		}
	}

	// The greatest threat sets the initial alert request unless a script overrides it.
	actor->threat_level = highest_threat;
	actor->highest_threat_prop_ref_index = most_threatening;
	if (best_target != actor->current_target_prop_ref_index)
		actor_change_combat_focus(best_target, actor_index);
	actor_call_out_attacker(actor_index);
	actor->has_checked_target_marker = false;
	actor_update_alert_state(actor_index);

	// The character can override the timing of both responses to a stare.
	// A shot in the last three seconds resets the stare timer. Tick zero does not count.
	if (actor->watched_by_player && actor->watching_player_index >= 0 &&
		actor->watching_player_index < k_stare_player_slots && actor->alert_state < k_stare_alert_limit)
	{
		s_ai_player *player = &g_ai_player_records[actor->watching_player_index];
		if (player->last_shot_time <= 0 ||
			game_time_clock_tick_count() - player->last_shot_time > wait_in_ticks(k_stare_shot_grace_seconds))
		{
			short first_delay = wait_in_ticks(k_first_stare_seconds);
			short second_delay = wait_in_ticks(k_second_stare_seconds);
			s_player_stare_delays *settings = (s_player_stare_delays *)character_get_player_stare_delays(actor->character_index);
			if (settings)
			{
				first_delay = (short)game_time_seconds_to_ticks(settings->first_line_seconds);
				second_delay = (short)game_time_seconds_to_ticks(settings->second_line_seconds);
			}
			short elapsed = ++actor->player_gaze_ticks;
			if (elapsed == first_delay)
			{
				if (player->player_index != NONE)
					request_stare_line(_dialogue_first_stare, actor_index, actor->watching_player_index);
			}
			else if (elapsed == second_delay && player->player_index != NONE)
				request_stare_line(_dialogue_second_stare, actor_index, actor->watching_player_index);
		}
		else
			actor->player_gaze_ticks = 0;
	}
	else
		actor->player_gaze_ticks = 0;

	// Only actors friendly or neutral to players with both a unit and a vehicle watch for players.
	// The unit itself can be the vehicle.
	if (actor->vehicle_index == NONE || actor->unit_index == NONE ||
		(actor->team != k_ai_player_team && team_is_enemy(actor->team, k_ai_player_team)))
	{
		reset_choice(actor);
		return;
	}
	s_slot_object_view *vehicle = object_get(actor->vehicle_index);
	s_vehicle_tag_definition const *vehicle_tag = (s_vehicle_tag_definition *)g_tag_instances[
		vehicle->tag_index & k_tag_index_mask].bytes;
	if (vehicle_tag->type != _vehicle_differential_drive &&
		vehicle_tag->type != _vehicle_wheel_drive &&
		vehicle_tag->type != _vehicle_skating)
	{
		reset_choice(actor);
		return;
	}

	// In vehicles with differential drive, wheel drive or skating, watch one player on foot.
	// Players score only under 15 units. Initially require facing from one unit out
	// and approach beyond 3.5 units. An existing prop reference requires at least faint sight initially.
	s_data_datum_iterator players;
	players.data = g_player_records;
	players.index = NONE;
	players.datum_index = NONE;
	while (data_datum_iterator_next(&players))
	{
		s_ai_player *player = NULL;
		long player_table_index = ai_player_index_get(players.datum_index);
		if (player_table_index != NONE)
			player = &g_ai_player_records[player_table_index];
		// Look up the slot again for the actor's attention counters, separately from the player record.
		short player_slot = ai_player_index_get(players.datum_index);
		real score = 0.0f;
		long attention_threshold = rounded_wait_in_ticks(k_established_attention_seconds);
		if (player && ((s_player_datum *)players.datum)->unit_index != NONE)
		{
			long unit_index = ((s_player_datum *)players.datum)->unit_index;
			if (other_slot_chosen(actor, player_slot))
				continue;
			s_slot_object_view *unit = object_get(unit_index);
			if (unit->seat_index == NONE)
			{
				real approach = 0.0f, facing = 0.0f;
				vector3f forward;
				object_get_forward(unit_index, &forward);
				point3f point;
				object_get_world_position(unit_index, &point);
				vector3f direction;
				vector3d_from_points3d(&point, &actor->position, &direction);
				real distance = vector3f_normalize_get_length(&direction);
				bool established = slot_chosen(actor, player_slot) && actor->player_attention_ticks > (short)attention_threshold;
				bool retain = true;
				if (!(distance > 0.0f))
					continue;
				bool passes_sight_test = true;
				long prop_ref_index = actor_resolve_object_prop(unit_index, actor_index, false);

				// Compare ground and vehicle-relative motion by direction alone and take the closer approach.
				vector3f velocity = unit->velocity;
				vector3f relative;
				vector3d_from_points3d(&vehicle->velocity.xyz, &unit->velocity.xyz, &relative);
				project_movement(&velocity, &direction, &approach);
				real relative_approach;
				if (project_movement(&relative, &direction, &relative_approach) && relative_approach > approach)
					approach = relative_approach;

				// A missing reference lets the player earn facing points without a sighting.
				// The facing score runs from 0 at 30 degrees off to 1 for a look straight at the actor.
				// Under one unit away, a player facing 30 degrees or more off gets 1 if the sight test passes.
				if (prop_ref_index != NONE && prop_ref_get(prop_ref_index)->visual_detection_level < _detection_faint)
					passes_sight_test = false;
				if (distance < k_player_watch_distance)
				{
					if (passes_sight_test)
					{
						facing = dot3f(&direction, &forward);
						if (facing > k_cosine_30_degrees)
							score = (facing - k_cosine_30_degrees) * k_facing_score_scale;
						else if (distance < k_ignore_facing_distance)
							score = 1.0f;
						if (!established && distance > k_require_approach_distance && approach < k_cosine_60_degrees)
							score = 0.0f;
					}
					// Once attention is established, proximity alone can sustain it.
					if (established)
					{
						if (distance < k_full_attention_distance)
							score += 1.0f;
						else if (!(distance > k_require_approach_distance))
						{
							real decrease = distance - k_full_attention_distance;
							if (decrease < 0.0f)
								decrease = 0.0f;
							score += 1.0f - decrease;
						}
						if (approach > k_cosine_60_degrees)
							score += 1.0f;
					}
				}

				// A zero score ends attention immediately below two seconds, otherwise after
				// more than four seconds of loss. Scoring bonuses start above two seconds.
				// Loss doubles when the chosen movement points away from the actor.
				// Attention grows even during loss. It grows twice as fast if the player passes
				// the sight test, faces the actor and is closer than 2.5 units.
				// Losing the unit or taking a seat ends attention immediately.
				if (score > 0.0f)
				{
					if (other_slot_chosen(actor, player_slot))
						continue;
					if (!any_slot_chosen(actor))
						clear_player_counters(actor);
					else if (ASSESSMENT_FIELD(actor_bytes, short, player_attention_loss_ticks) > 0)
						ASSESSMENT_FIELD(actor_bytes, short, player_attention_loss_ticks) -= k_attention_loss_recovery_ticks;
					actor->attention_player_slot = player_slot;
				}
				else
				{
					if (!slot_chosen(actor, player_slot))
						continue;
					++actor->player_attention_loss_ticks;
					if (approach < 0.0f)
						++actor->player_attention_loss_ticks;
					if (actor->player_attention_loss_ticks > rounded_wait_in_ticks(k_attention_timeout_seconds)
						|| actor->player_attention_ticks < (short)attention_threshold)
						retain = false;
				}
				if (slot_chosen(actor, player_slot))
				{
					++actor->player_attention_ticks;
					if (facing > k_cosine_30_degrees && distance < k_full_attention_distance)
						++actor->player_attention_ticks;
				}
				if (retain)
					continue;
			}
		}
		if (slot_chosen(actor, player_slot))
		{
			actor->attention_player_slot = NONE;
			clear_player_counters(actor);
		}
	}
}

// Fills the sample with the actor's sight point, position, facing, location and velocity and returns true.
// The actor uses the sight point for hearing too.
// A swarm samples the creature nearest the point by cached position. Its world position is its sight point.
// With no creature, returns false and leaves the sample untouched.
// @retail 0x2641c0
bool __stdcall actor_get_perception_origin(long actor_index, s_actor_perception_origin *sample, point3f const *point)
{
	s_actor_view *actor = actor_get(actor_index);
	if (actor->is_swarm && actor->swarm_index != NONE)
		return swarm_sample_nearest_creature(actor->swarm_index, point, sample);
	// The observation starts at the head and includes position, facing, location and velocity.
	memcpy(sample, &actor->head_position, sizeof(*sample));
	return true;
}

// The pragma keeps the origin lookup and tracking update out of line to match the original's code.
#pragma inline_depth(0)
// Requests immediate tracking of one prop even without detection. Sleeping actors skip tracking.
// prop_ref_update_tracking makes that sleep check, after the observer is sampled here.
// A swarm samples the creature nearest the prop's last known position by cached position.
// No creature means no update. An observation refreshes at most once per tick.
// @retail 0x264210
void actor_force_prop_update(long actor_index, long prop_ref_index)
{
	// The direct pool lookup supplies the full reference for the observation.
	s_prop_ref *reference = &((s_prop_ref *)g_prop_references->data)[prop_ref_index & k_record_pool_index_mask];
	s_actor_perception_origin context;
	if (actor_get_perception_origin(actor_index, &context, &prop_observation_get_from_ref(reference)->position))
		prop_ref_update_tracking(actor_index, prop_ref_index, &context, NULL, true);
}
#pragma inline_depth(255)
