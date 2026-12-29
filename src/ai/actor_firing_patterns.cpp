// @flags /O2 /Ob1 /arch:SSE /Gr
// Supplies the firing rules and shot directions used by actor_update_weapon_fire and the weapon.
// Start with actor_can_attempt_special_fire for special attacks and actor_blend_firing_patterns
// for burst and recovery settings. In a special attack the actor holds the primary trigger until a firing tick
// or requests the second barrel for the next burst. The barrel request can fail its final check.
// special_mode in the weapon settings selects which. The weapon calls actor_get_shot_aim for direction and spread.
// actor_try_set_grenade_target checks whether the actor can redirect a pending grenade throw.

#include <math.h>
#include "angles.h"
#include "actor_shared_records.h"
#include "actor_threat_assessment.h"
#include "vehicle_tag_definition.h"
#include "game_loop.h"
#include "collision_flags.h"
#include "object_kinds.h"
#include "base_definitions.h"
#include "tag_links.h"
#include "actor_datum.h"
#include "unit_record.h"
#include "globals.h"
#include "actor_path_movement.h"
#include "real_math_types.h"
#include "slot_handler.h"
#include "props.h"
#include "vector_products.h"

#include "actor_firing_patterns.h"
#include "path_node_bindings.h"
#include "actor_props.h"
#include "actor_unit_management.h"
#include "game_difficulty_table.h"
#include "creature_object_type.h"
#include "unit_object_type.h"
#include "character_tag_accessors.h"
#include "actor_targeting.h"
#include "vector_magnitudes.h"
#include "vector_angle_and_perpendicular.h"
#include "collision_queries.h"

enum
{
	k_initial_fire_delay_row = 13,
	k_burst_recovery_row = 14,
	k_gunner_minimum_enemies = 3
};

#define k_delayed_special_seconds 2.5f
#define k_gunner_enemy_radius 6.0f
#define k_one_minus_cosine_30_degrees 0.13397461f
#define k_sine_30_degrees 0.5f
#define k_scatter_height 1.5f
#define k_scatter_half_turn k_unit_half_turn
#define k_scatter_clearance 0.1f

// Returns true if the actor can attempt delayed special fire. The actor must have no firing target,
// still track a threat at least as high as _threat_remembered and have lost contact at least 2.5 seconds ago.
PRIVATE __forceinline bool actor_can_use_delayed_special(s_actor_moving *actor)
{
	bool result = false;
	s_prop_tracking_view *view;
	result = actor->target_type == _actor_target_none && actor->current_target_prop_ref_index != NONE &&
		(view = prop_view_get_by_index(actor->current_target_prop_ref_index)) != NULL && view->threat_level >= _threat_remembered &&
		(real)actor->lost_contact_ticks * g_game_time_globals->seconds_per_tick >= k_delayed_special_seconds;
	return result;
}

// Returns true if the actor meets the conditions for a chance roll for this kind of special attack.
// The conditions depend on the firing target, the tracked threat and, for a gunner attack, the actor's role.
// A prop is an object or swarm the actor knows about. Its reference links to the group's shared
// observation and, when available, the actor's own tracking record.
// @retail 0x1fdbf0
bool actor_can_attempt_special_fire(long actor_index, short special_type)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	bool result = false;
	s_prop_tracking_view *view;

	switch (special_type)
	{
	case _special_fire_at_prop:
		result = actor->target_type == k_actor_target_prop && actor->current_target_prop_ref_index != NONE &&
			(view = prop_view_get_by_index(actor->current_target_prop_ref_index)) != NULL && view->threat_level >= _threat_perceived;
		break;
	case _special_fire_delayed:
		result = actor_can_use_delayed_special(actor);
		break;
	case _special_fire_gunner:
		result = actor->target_type == k_actor_target_prop && actor->current_target_prop_ref_index != NONE &&
			(view = prop_view_get_by_index(actor->current_target_prop_ref_index)) != NULL && view->threat_level >= _threat_perceived &&
			actor->is_gunner;
		break;
	}
	return result;
}

// Tells whether the actor has a firing target and is in the middle of a burst.
// @retail 0x1fdd90
bool actor_is_firing_at_target(long actor_index)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	bool result = false;

	if (actor->target_type > _actor_target_none)
		result = actor->firing_state == _actor_firing_burst;
	return result;
}

// Returns the definition of the current weapon or null if the actor has no weapon.
// @retail 0x1fe0e0
s_weapon_definition *actor_lookup_equipped_weapon_tag(long actor_index)
{
	s_weapon_definition *result = NULL;
	long weapon_index = actor_find_active_weapon(actor_index);

	if (weapon_index != NONE)
	{
		s_moving_object *weapon = moving_object_get(weapon_index);

		result = (s_weapon_definition *)g_tag_instances[weapon->tag_index & k_tag_index_mask].bytes;
	}
	return result;
}

// Sets the wait before the first burst and returns true if the caller should keep the initial delay.
// The wait is random and scales with difficulty. Forced fire and target prop states at or above
// the remembered threshold clear the timer and return false. The caller can then start a burst
// immediately if the aim is close enough. Otherwise missing settings give zero ticks but still return true.
// @retail 0x1fee20
bool actor_start_initial_fire_delay(long actor_index, s_character_weapon_settings const *weapon_settings)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	bool skip_delay = actor->is_fire_forced;

	if (actor->target_type == k_actor_target_prop && prop_node_get(actor->target_prop_ref_index)->state >= _prop_remembered)
		skip_delay = true;
	if (!skip_delay && weapon_settings)
	{
		real seconds = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__,
			weapon_settings->initial_fire_delay_lower, weapon_settings->initial_fire_delay_upper);
		seconds *= game_lookup_difficulty_modifier(g_current_game->game_mode == _game_mode_campaign_level ?
			g_current_game->difficulty : _game_difficulty_normal, k_initial_fire_delay_row);
		actor->firing_state_ticks = (short)real_to_long(seconds * (real)g_game_time_globals->ticks_per_second);
	}
	else
	{
		actor->firing_state_ticks = 0;
	}

	return !skip_delay;
}

// Starts the wait before the next burst. Draws it at random between the pattern's minimum and maximum
// separation time, scales it by the team's difficulty modifier and stores it in firing_state_ticks.
// @retail 0x1fed70
void actor_set_recovery_time(long actor_index, s_firing_pattern const *pattern)
{
	// Keep the movement lookup for code generation. The full actor also gives the team.
	s_actor_view *actor = (s_actor_view *)actor_moving_get(actor_index);
	double upper = pattern->maximum_separation_time;
	double lower = pattern->minimum_separation_time;
	real seconds = (real)(lower + (upper - lower) * slot_random());
	seconds *= game_get_allegiance_modifier(k_burst_recovery_row, actor->team);
	actor->firing_state_ticks = (short)real_to_long((real)g_game_time_globals->ticks_per_second * seconds);
}

// Gets the direction the weapon points, using the unit's aim within its limits.
// A gunner uses the weapon holder's aim when available. Some vehicles fire along their facing instead.
// @retail 0x1fe120
void actor_resolve_aim_direction(long actor_index, vector3f *direction)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	long object_index = actor->unit_index;
	if (actor->is_gunner)
	{
		if (actor->weapon_holder_index != NONE)
		{
			object_index = actor->weapon_holder_index;
			s_object_header_view *header = object_header_get(actor->weapon_holder_index);
			if (header->type == _object_kind_vehicle)
			{
				s_moving_object *object = (s_moving_object *)header->object;
				s_vehicle_tag_definition *definition = (s_vehicle_tag_definition *)g_tag_instances[object->tag_index & k_tag_index_mask].bytes;
				if ((bool)((definition->flags >> (long)k_vehicle_aim_along_facing_bit) & 1))
				{
					object_get_facing_vector(actor->weapon_holder_index, direction);
					return;
				}
			}
		}
	}
	*direction = ((s_unit_record *)object_header_get(object_index)->object)->aim_direction;
	unit_clamp_aim_direction(object_index, direction, false);
}

// Returns true if it writes the current weapon's firing pattern to pattern_out.
// Copies a lone pattern or blends the first two, from the first at blend 0 to the second at 1.
// Without an active weapon or a matching pattern, returns false and leaves pattern_out alone.
// @retail 0x1fe1e0
bool actor_blend_firing_patterns(long actor_index, real blend, s_firing_pattern *pattern_out)
{
	bool result = false;
	long weapon_index = actor_find_active_weapon(actor_index);
	if (weapon_index != NONE)
	{
		s_character_weapon_firing_patterns *block = (s_character_weapon_firing_patterns *)actor_get_character_firing_pattern_settings(
			actor_index, moving_object_get(weapon_index)->tag_index);
		if (block && block->firing_patterns.count > 0)
		{
			// A lone pattern supplies all values without interpolation.
			s_firing_pattern const *lower = &block->firing_patterns.values[0];
			result = true;
			if (block->firing_patterns.count < 2)
				*pattern_out = *lower;
			else
			{
				s_firing_pattern const *upper = &block->firing_patterns.values[1];
				/* Written this way to match the original's code. */
				real blended_rate = *(real const volatile *)&upper->firing_rate;
				blended_rate *= blend;
				blended_rate += lower->firing_rate * (1.0f - blend);
				pattern_out->firing_rate = blended_rate;
				pattern_out->tracking_fraction = lower->tracking_fraction * (1.0f - blend) + upper->tracking_fraction * blend;
				pattern_out->lead_fraction = lower->lead_fraction * (1.0f - blend) + upper->lead_fraction * blend;
				pattern_out->origin_radius = lower->origin_radius * (1.0f - blend) + upper->origin_radius * blend;
				pattern_out->origin_angle = lower->origin_angle * (1.0f - blend) + upper->origin_angle * blend;
				pattern_out->minimum_return_length = lower->minimum_return_length * (1.0f - blend) + upper->minimum_return_length * blend;
				pattern_out->maximum_return_length = lower->maximum_return_length * (1.0f - blend) + upper->maximum_return_length * blend;
				pattern_out->return_angle = lower->return_angle * (1.0f - blend) + upper->return_angle * blend;
				pattern_out->minimum_burst_time = lower->minimum_burst_time * (1.0f - blend) + upper->minimum_burst_time * blend;
				pattern_out->maximum_burst_time = lower->maximum_burst_time * (1.0f - blend) + upper->maximum_burst_time * blend;
				pattern_out->minimum_separation_time = lower->minimum_separation_time * (1.0f - blend) + upper->minimum_separation_time * blend;
				pattern_out->maximum_separation_time = lower->maximum_separation_time * (1.0f - blend) + upper->maximum_separation_time * blend;
				pattern_out->damage_scale = lower->damage_scale * (1.0f - blend) + upper->damage_scale * blend;
				pattern_out->projectile_error = lower->projectile_error * (1.0f - blend) + upper->projectile_error * blend;
				pattern_out->angular_velocity = lower->angular_velocity * (1.0f - blend) + upper->angular_velocity * blend;
				pattern_out->maximum_error_angle = lower->maximum_error_angle * (1.0f - blend) + upper->maximum_error_angle * blend;
			}
		}
	}
	return result;
}

// Returns true if the target qualifies for the gunner's special attack.
// A target in a vehicle qualifies immediately. A target on foot must be a nonplayer with at least
// three enemies of the gunner within six units of its position. Each nearby swarm contributes its creature count.
PRIVATE __forceinline bool actor_has_special_fire_target(long actor_index)
{
	bool result = true;
	s_actor_view *actor = actor_get(actor_index);
	s_prop_ref *node = (s_prop_ref *)prop_node_get(actor->target_prop_ref_index); // Node lookup retained for inlining.
	s_actor_object_observation *state = prop_observation_get_from_ref(node); // Takes the full prop reference.
	if (state->vehicle_index != NONE)
		return true;
	s_ai_prop *prop = prop_get(node->prop_index);
	if (prop->player_controlled_flag)
		return false;
	short count = 0;
	actor_is_blast_area_safe(actor_index, &state->position, k_gunner_enemy_radius, 0.0f, &count);
	result = count >= k_gunner_minimum_enemies;
	return result;
}

// Returns true if the special attack passes the final target check. Only gunner attacks need a valid target reference.
// @retail 0x1fdce0
bool actor_can_commit_special_fire(long actor_index, short special_type)
{
	bool result = true;
	if (special_type == _special_fire_gunner)
	{
		result = actor_has_special_fire_target(actor_index);
	}
	return result;
}

// Returns true if the actor redirects the pending grenade throw. The old target stands if grenade
// settings are missing or a nonhostile actor or player is inside the friendly blast radius.
// @retail 0x1fef40
bool actor_try_set_grenade_target(s_path_node_position const *target, long actor_index)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);
	s_character_grenade_settings *grenade_settings =
		(s_character_grenade_settings *)actor_get_current_grenade_settings(actor_index);
	point3f point;
	if (target->binding_index != NONE)
	{
		if (!path_node_point_to_world(target->binding_index, &target->point, &point))
			point = target->point;
	}
	else
	{
		point = target->point;
	}
	if (grenade_settings && actor_is_blast_area_safe(actor_index, &point, grenade_settings->enemy_radius,
		grenade_settings->friend_radius, NULL))
	{
		actor->planned_destination = *target;
		result = true;
	}
	return result;
}

// Gives the direction, spread and speed of a shot. Returns true for a burst or primary-only fire.
// Primary-only fire needs no target. It requests primary shots until the timer expires or firing stops early.
// The firing rate can space the trigger presses.
// A burst supplies direction and spread, and a ballistic burst also supplies speed.
// Primary-only fire and failure leave all three alone.
// The optional object index gets the burst target's object index when available.
// All other cases set it to NONE, even on failure.
// @retail 0x1fddd0
bool actor_get_shot_aim(long actor_index, point3f const *origin, vector3f *direction,
	real *out_speed, real *out_spread, long *out_object)
{
	// Keep the movement lookup for code generation. The full actor holds the launch and aim data.
	s_actor_view *actor = (s_actor_view *)actor_moving_get(actor_index);
	long object_index = NONE;
	bool result = false;
	short firing_state = actor->firing_state;
	if (firing_state == _actor_firing_primary_only)
		result = true;
	else if (firing_state == _actor_firing_burst)
	{
		// A point target supplies aim but no object for the shot.
		result = true;
		if (actor->target_type == k_actor_target_prop && actor->target_prop_ref_index != NONE)
		{
			s_prop_node_view *node = prop_node_get(actor->target_prop_ref_index);
			if (node->state >= _prop_perceived)
				object_index = node->object_index;
		}

		// Start with the ballistic launch direction or aim from the supplied origin.
		// The angle limit below applies to both.
		if (actor->ballistic_arc_flag)
		{
			*direction = actor->launch_direction;
			if (out_speed)
				*out_speed = actor->projectile_speed;
		}
		else
		{
			point3f *target = &actor->aim_point;
			direction->i = target->x - origin->x;
			direction->j = target->y - origin->y;
			direction->k = target->z - origin->z;
			vector3f_normalize_get_length(direction);
		}

		// Keep the shot within thirty degrees of the weapon direction.
		vector3f forward;
		actor_resolve_aim_direction(actor_index, &forward);
		real dot = direction->k * forward.k;
		dot += direction->j * forward.j;
		dot += direction->i * forward.i;
		if (dot < k_cosine_30_degrees)
		{
			vector3f axis;
			bool valid = true;
			cross3f(&forward, direction, &axis);
			if (vector3f_normalize_get_length(&axis) == 0.0f)
			{
				vector3f_get_any_perpendicular(&forward, &axis);
				if (vector3f_normalize_get_length(&axis) == 0.0f)
					valid = false;
			}
			*direction = forward;
			if (valid)
			{
				// Rotate the weapon direction toward the shot around their common perpendicular.
				real axis_i = axis.i;
				real along_axis = (direction->k * axis.k + direction->j * axis.j + direction->i * axis_i) * k_one_minus_cosine_30_degrees;
				real cross_i = direction->j * axis.k - direction->k * axis.j;
				real cross_j = direction->k * axis_i - direction->i * axis.k;
				real cross_k = direction->i * axis.j - direction->j * axis_i;
				direction->i = along_axis * axis_i + direction->i * k_cosine_30_degrees - cross_i * k_sine_30_degrees;
				direction->j = direction->j * k_cosine_30_degrees + along_axis * axis.j - cross_j * k_sine_30_degrees;
				direction->k = direction->k * k_cosine_30_degrees + along_axis * axis.k - cross_k * k_sine_30_degrees;
			}
		}
		*out_spread = actor->projectile_error;
	}
	if (out_object)
		*out_object = object_index;
	return result;
}

// Moves the aim point by the given distance in a random horizontal direction and raises it 1.5 units.
// If the rise is blocked, the trace starts at the original height but still aims at the raised destination.
// A hit leaves the point at the trace's starting height and stops horizontal travel 0.1 units short
// of the hit, without moving backward.
// @retail 0x1fe410
void actor_scatter_aim_point(point3f *point, real distance)
{
	point3f start;
	start.x = g_real_math_up3d->i * k_scatter_height + point->x;
	start.y = g_real_math_up3d->j * k_scatter_height + point->y;
	start.z = g_real_math_up3d->k * k_scatter_height + point->z;
	real angle = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__,
		-k_scatter_half_turn, k_scatter_half_turn);
	vector3f radial;
	radial.i = (real)cos(angle);
	radial.j = (real)sin(angle);
	radial.k = 0.0f;
	point3f destination;
	destination.x = radial.i * distance + start.x;
	destination.y = radial.j * distance + start.y;
	destination.z = radial.k * distance + start.z;
	vector3f direction;
	vector3d_from_points3d(point, &start, &direction);
	s_collision_test_result collision;
	collision.material_type = NONE;
	if (collision_trace_line(k_collision_ai_sight_any_hit_mask, point, &direction, NONE, NONE,
		&collision))
		start = *point;
	vector3d_from_points3d(&start, &destination, &direction);
	if (collision_trace_line(k_collision_ai_sight_mask, &start, &direction, NONE, NONE,
		&collision))
	{
		distance = collision.t * distance - k_scatter_clearance;
		if (distance < 0.0f)
			distance = 0.0f;
		destination.x = radial.i * distance + start.x;
		destination.y = radial.j * distance + start.y;
		destination.z = radial.k * distance + start.z;
	}
	*point = destination;
}
