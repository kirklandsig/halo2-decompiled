// @flags /O2 /arch:SSE /Gr
// A driver charges while tracking the target, then commits to a fixed heading for the ram.
// Start at actor_behavior_vehicle_charging_evaluate, which decides when to switch from charging to ramming.

#include "base_definitions.h"
#include "tag_links.h"
#include "slot_handler.h"
#include "ai_actor.h"
#include "vector_products.h"
#include "path_sector_traces.h"
#include "real_math_types.h"
#include "actor_driver_pursuit_and_ramming.h"
#include "path_node_bindings.h"
#include "game_time_conversion.h"
#include "actor_movement_goals.h"
#include "vector_magnitudes.h"
#include "actor_unit_management.h"
#include "actor_props.h"
#include "random_fraction.h"
#include "actor_state_and_controls.h"
#include "character_tag_accessors.h"
#include "game_difficulty_table.h"
#include "x87_round.h"
#include "actor_path_movement.h"
#include "ai_path_locations.h"
#include "actor_behavior.h"
#include "actor_firing_patterns.h"
#include "actor_path_maneuvers.h"
#include "actor_threat_assessment.h"
#include "props.h"
#include "vehicle_tag_definition.h"

enum
{
	k_charge_priority = 4,
	k_default_ram_recovery_seconds = 2,
	k_ram_player_on_foot_chance_row = 0x1f,
	// A bit of s_pathfinding_edge::flags. An obstacle can still be shoved across such an edge
	// (k_smash_passable_edge_high_flag in actor_behavior_smash_obstacle.cpp).
	k_edge_stops_ram_flag = 0x400,
	k_charge_driver_mask = 0xbc0
};

#define k_ram_lead_seconds 0.5f
#define k_default_ram_seconds 2.5f
#define k_ram_movement_scale 20.0f
#define k_relaxed_alignment_scale 0.8f
#define k_default_alignment_range 15.0f
#define k_charge_alignment_cosine 0.5f
#define k_ram_trace_distance 3.5f

// The ram behavior keeps its timers and heading in a slot, its own part of the actor's behavior stack.
// Recovery starts when the drive ends. Until then recovery_ticks is NONE.
struct s_vehicle_ram_slot
{
	s_slot_header header;
	short drive_ticks;
	byte unknown0e[2];
	vector3f direction;
	byte unknown1c[4];
	short recovery_ticks;
	byte unknown22[0x40 - 0x22];
};

CHECK_SIZE(s_vehicle_ram_slot, sizeof(s_slot));

#define vehicle_tag_record(object_index) \
	((s_vehicle_tag_definition *)g_tag_instances[ai_object_get(object_index)->definition_index & k_tag_index_mask].bytes)

// Gives a ram high priority if a ground driver perceives or has just lost sight of a target
// outside a vehicle or in a vehicle of equal or lower hazard rank. Otherwise gives it no priority.
// A prop reference links the driver to a known object or swarm and records whether it is in sight.
// @retail 0x1ab3d0
short __stdcall actor_behavior_vehicle_ram_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = k_actor_priority_none;

	if (!actor->is_flying && actor->current_target_prop_ref_index != NONE)
	{
		// The node lookup stays for inlining. The full reference gives the sighting state and observation.
		s_prop_ref *prop_ref = (s_prop_ref *)prop_node_get(actor->current_target_prop_ref_index);
		if (prop_ref->state >= _prop_perceived && prop_ref->state <= _prop_just_lost)
		{
			s_actor_object_observation *state = prop_observation_get_from_ref(prop_ref);
			if (state->vehicle_index == NONE ||
				vehicle_tag_record(actor->vehicle_index)->ai_hazard_rank >= vehicle_tag_record(state->vehicle_index)->ai_hazard_rank)
			{
				result = k_actor_priority_high;
			}
		}
	}
	return result;
}

// Gives the vector from the actor to where the target will be after lead_seconds.
PRIVATE __forceinline vector3f *actor_target_lead_vector(vector3f const *target_velocity, real lead_seconds,
	point3f const *target_position, point3f const *actor_position, vector3f *direction_out)
{
	point3f lead_position;
	lead_position.x = target_velocity->i * lead_seconds + target_position->x;
	lead_position.y = target_velocity->j * lead_seconds + target_position->y;
	lead_position.z = target_velocity->k * lead_seconds + target_position->z;
	scaled_difference3f(actor_position->n, lead_position.n, 1.0f, direction_out->n);
	return direction_out;
}

// Starts a ground driver's ram and returns true when it saves a fixed horizontal heading and drive time.
// Returns false for a flying driver, a missing target, a target neither perceived nor just lost,
// or a heading with no usable horizontal component.
// Aim half a second ahead. If that points backward, use the target's current position.
// @retail 0x1ab4b0
bool __stdcall actor_behavior_vehicle_ram_start(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;

	if (!actor->is_flying && actor->current_target_prop_ref_index != NONE)
	{
		// The node lookup stays for inlining. The full reference gives the sighting state and observation.
		s_prop_ref *prop_ref = (s_prop_ref *)prop_node_get(actor->current_target_prop_ref_index);
		if (prop_ref->state >= _prop_perceived && prop_ref->state <= _prop_just_lost)
		{
			s_actor_object_observation *state = prop_observation_get_from_ref(prop_ref);
			s_vehicle_ram_slot *slot_state = (s_vehicle_ram_slot *)slot;

			vector3f *direction = actor_target_lead_vector(&state->velocity, k_ram_lead_seconds,
				&state->position, &actor->position, &slot_state->direction);
			vector3f const &facing = actor->forward;
			if (0.0f > facing.k * direction->k + facing.j * direction->j + direction->i * facing.i)
			{
				vector3d_from_points3d(&actor->position, &state->position, direction);
			}
			slot_state->direction.k = 0.0f;
			if (vector3f_normalize_get_length(direction) > g_math_real_zero)
			{
				s_character_vehicle_entry *settings = actor_get_character_vehicle_entry(actor_index,
					ai_object_get(actor->vehicle_index)->definition_index);
				short ticks;
				if (!settings || (ticks = (short)game_time_seconds_to_ticks(settings->ram_time)) <= 0)
				{
					real default_ticks = (real)g_game_time_globals->ticks_per_second * k_default_ram_seconds;
					long rounded = real_to_long(default_ticks);
					ticks = (short)rounded;
				}
				slot_state->drive_ticks = ticks;
				slot_state->recovery_ticks = NONE;
				result = true;
			}
		}
	}
	return result;
}

// Keep the behavior running through the drive and recovery. End it when recovery expires.
// A recovery time of zero ends the behavior as soon as the drive ends.
// Recovery begins when the target reference is cleared or the drive timer runs out.
// Losing sight alone leaves the committed heading in effect.
// @retail 0x1ab690
short __stdcall actor_behavior_vehicle_ram_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	s_actor_view *actor = actor_get(actor_index);
	s_vehicle_ram_slot *state = (s_vehicle_ram_slot *)slot;
	short result = g_actor_behavior_result_continue;

	if (state->recovery_ticks == NONE)
	{
		if (actor->current_target_prop_ref_index != NONE && state->drive_ticks > 0)
			return result;

		s_character_vehicle_entry *settings = actor_get_character_vehicle_entry(actor_index,
			ai_object_get(actor->vehicle_index)->definition_index);
		if (settings)
		{
			state->recovery_ticks = (short)real_to_long((real)g_game_time_globals->ticks_per_second * settings->ram_recovery_time);
		}
		else
		{
			state->recovery_ticks = g_game_time_globals->ticks_per_second * k_default_ram_recovery_seconds;
		}
		if (state->recovery_ticks != 0)
			return result;
		return g_actor_behavior_result_none;
	}
	if (--state->recovery_ticks <= 0)
		return g_actor_behavior_result_none;
	return result;
}

// Drives along the fixed heading and requests boost during the ram.
// During recovery, asks the driver to hold position and aim straight ahead.
// @retail 0x1ab880
void __stdcall actor_behavior_vehicle_ram_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_vehicle_ram_slot *state = (s_vehicle_ram_slot *)slot;

	if (state->recovery_ticks == NONE)
	{
		actor->has_direct_movement = true;
		actor->direct_movement_vector.i = state->direction.i * k_ram_movement_scale;
		actor->direct_movement_vector.j = state->direction.j * k_ram_movement_scale;
		actor->direct_movement_vector.k = state->direction.k * k_ram_movement_scale;
		state->drive_ticks--;
		actor_set_boost(actor_index, true);
		actor->aiming_mode = _actor_aim_to_fire;
		actor->aiming_direction_type = _actor_direction_path;
	}
	else
	{
		actor_hold_position(actor_index);
		actor->aiming_mode = _actor_aim_to_fire;
		actor->aiming_direction_type = _actor_direction_vector;
		actor->aiming_target.vector = actor->forward;
	}
}

// Starts a charge and returns true if the driver has a target. Selecting a _special_fire_gunner attack
// blocks another special attack until the driver attempts three charges with such a weapon.
// Each attempt counts even if the driver has no target.
// @retail 0x1abcf0
bool __stdcall actor_behavior_vehicle_charging_start(long actor_index, s_slot *slot)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);
	long weapon_index = actor_find_active_weapon(actor_index);

	if (weapon_index != NONE)
	{
		s_character_weapon_settings *entry = (s_character_weapon_settings *)actor_get_character_weapon_settings(actor_index,
			ai_object_get(weapon_index)->definition_index);
		if (entry && entry->special_type == _special_fire_gunner && actor->remaining_vehicle_charge_attempts > 0)
			actor->remaining_vehicle_charge_attempts--;
	}
	if (actor->current_target_prop_ref_index != NONE)
		result = true;
	return result;
}

// Records when the charge ended; the next one has to wait for charge_cooldown_time from then.
// @retail 0x1abd70
void __stdcall actor_behavior_vehicle_charging_stop(long actor_index, s_slot *slot)
{
	actor_get(actor_index)->last_vehicle_charge_time = g_game_time_globals->game_time;
}

// Sends the driver after its target. Returns true if there is a target and the driver either sets the charge
// goal or cannot update the path this tick.
// Returns false without a target or if setting the goal fails. In the latter case the driver
// tries to hold position and disables further path updates for this tick.
// @retail 0x1abfa0
bool __stdcall actor_behavior_vehicle_charging_move(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = true;

	if (actor->current_target_prop_ref_index == NONE)
	{
		result = false;
	}
	else if (actor->can_update_path && !actor_set_prop_goal(actor_index, actor->current_target_prop_ref_index, 0.0f, true))
	{
		actor_hold_position(actor_index);
		actor_get(actor_index)->can_update_path = false;
		result = false;
	}
	return result;
}

// Requests precise facing toward the target. The driver requests fire unless the weapon requires a stop.
// @retail 0x1ac010
void __stdcall actor_behavior_vehicle_charging_update_controls(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	actor->aiming_mode = _actor_aim_to_fire;
	actor->aiming_direction_type = _actor_direction_target;
	actor->requests_precise_facing = true;
	actor->wants_to_fire = true;
	long weapon_index = actor_find_active_weapon(actor_index);
	if (weapon_index != NONE)
	{
		s_character_weapon_settings *entry = (s_character_weapon_settings *)actor_get_character_weapon_settings(actor_index,
			ai_object_get(weapon_index)->definition_index);
		if (entry)
			actor->wants_to_fire = !TEST_FIELD_BIT(entry->requires_stationary_fire);
	}
}

// Returns true if the driver has a tracking record and the target is either outside the
// alignment range or close enough to straight ahead to charge.
// The tracking record supplies the direction to the target. The range test uses the predicted distance.
// Continuing a charge reduces both the range and the required cosine.
// @retail 0x1ab950
bool actor_vehicle_has_charge_angle(long actor_index, long prop_ref_index, s_character_vehicle_entry *settings,
	real closing_distance, bool is_relaxed)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);
	s_prop_node_view *prop_ref = prop_node_get(prop_ref_index);
	s_prop_view_fields *view = prop_node_view(prop_ref);

	if (view)
	{
		real distance = prop_ref->distance - closing_distance;
		real range_scale = is_relaxed ? k_relaxed_alignment_scale : 1.0f;
		real facing_scale = is_relaxed ? k_relaxed_alignment_scale : 1.0f;
		real range = k_default_alignment_range;

		if (settings->alignment_range > 0.0f)
			range = settings->alignment_range;
		if (settings->alignment_range_override > 0.0f)
			range = settings->alignment_range_override;
		real cosine = dot3f(&actor->forward, &view->direction_to_object);
		result = true;
		if (range * range_scale > distance && facing_scale * k_charge_alignment_cosine > cosine)
			result = false;
	}
	return result;
}

// Estimates whether a gap remains using only the velocities along the direction to the tracked position.
// The prediction covers closing_speed_scale seconds, or one second if the setting is not positive.
// The gap leaves out the bounding radius of the driver's vehicle and of the target's vehicle, if it has one.
// The optional output receives the projected closing distance, negative when the gap is growing.
// Without a tracking view, the test fails and leaves the output untouched.
// @retail 0x1aba50
bool actor_vehicle_has_closing_room(long actor_index, long prop_ref_index, real *closing_distance_out)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_object_view *vehicle = object_get(actor->vehicle_index);
	bool result = false;
	s_character_vehicle_entry *settings = actor_get_character_vehicle_entry(actor_index, vehicle->tag_index);
	s_prop_node_view *prop_ref = prop_node_get(prop_ref_index);
	// The full observation includes the target's velocity.
	s_actor_object_observation *state = (s_actor_object_observation *)prop_node_observation(prop_ref);
	s_prop_view_fields *view = prop_node_view(prop_ref);

	if (view)
	{
		real prediction_seconds = 1.0f;
		real combined_radius = vehicle->bounds_radius;
		real closing_distance;

		if (state->vehicle_index != NONE)
			combined_radius = object_get(state->vehicle_index)->bounds_radius + combined_radius;
		// A positive component points from the driver toward the target. A negative one points back.
		real target_velocity_along_sight_line = dot3f(&state->velocity, &view->direction_to_object);
		real vehicle_velocity_along_sight_line = dot3f(&vehicle->velocity, &view->direction_to_object);

		if (settings->closing_speed_scale > 0.0f)
			prediction_seconds = settings->closing_speed_scale;
		closing_distance = vehicle_velocity_along_sight_line - target_velocity_along_sight_line;
		closing_distance *= prediction_seconds;
		result = prop_ref->distance - combined_radius - closing_distance > 0.0f;
		if (closing_distance_out)
			*closing_distance_out = closing_distance;
	}
	return result;
}

// Gives a charge priority if the driver has vehicle settings and a target that passes the charge tests.
// Otherwise gives it no priority. Reject a target marked unreachable or a flying target for a ground driver.
// Check visibility, range, room to close, facing and the wait since the last charge.
// @retail 0x1abbc0
short __stdcall actor_behavior_vehicle_charging_priority(long actor_index)
{
	long result = k_actor_priority_none;
	real closing_distance;
	s_actor_view *actor = actor_get(actor_index);
	s_character_vehicle_entry *settings = actor_get_character_vehicle_entry(actor_index,
		ai_object_get(actor->vehicle_index)->definition_index);

	if (settings)
	{
		long prop_ref_index = actor->current_target_prop_ref_index;

		if (prop_ref_index != NONE && !prop_is_marked_unreachable(prop_ref_index))
		{
			s_prop_node_view *prop_ref = prop_node_get(prop_ref_index);

			// Only the full observation records whether the target is flying.
			if ((actor->is_flying || !((s_actor_object_observation *)prop_node_observation(prop_ref))->is_flying) &&
				(settings->charge_start_range == g_math_real_zero || settings->charge_start_range > prop_ref->distance) &&
				prop_ref->visual_detection_level >= _detection_clear &&
				actor_vehicle_has_closing_room(actor_index, actor->current_target_prop_ref_index, &closing_distance) &&
				actor_vehicle_has_charge_angle(actor_index, actor->current_target_prop_ref_index, settings, closing_distance, false))
			{
				long last_charge = actor->last_vehicle_charge_time;

				if (last_charge == NONE || (real)(g_game_time_globals->game_time - last_charge) *
					g_game_time_globals->seconds_per_tick > settings->charge_cooldown_time)
					result = k_charge_priority;
			}
		}
	}
	return result;
}

// Decides whether to continue the charge, ram, seek another firing position or end without a replacement.
// The caller must supply a live vehicle. The settings lookup reads its definition before the vehicle check.
// End without a replacement if the settings, target or tracking view are missing, if the vehicle index
// is NONE at the check or if the range, threat or facing test fails.
// Continue while there is room to close. If the target is nearer than twice the clearance radius,
// even a positive predicted gap counts as no room.
// With no room left, the ram must be enabled for this decision, fit the driver's current state and be
// allowed by the driver's behavior settings. The target must also give the ram positive priority.
// Only a player on foot requires a difficulty roll. Seek another firing position if any ram test fails.
// @retail 0x1abda0
short __stdcall actor_behavior_vehicle_charging_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	short result = g_actor_behavior_result_none;
	s_actor_view *actor = actor_get(actor_index);
	s_character_vehicle_entry *settings = actor_get_character_vehicle_entry(actor_index,
		ai_object_get(actor->vehicle_index)->definition_index);

	if (settings && actor->current_target_prop_ref_index != NONE)
	{
		s_prop_node_view *prop_ref = prop_node_get(actor->current_target_prop_ref_index);
		s_prop_view_fields *view = prop_node_view(prop_ref);

		if (view && actor->vehicle_index != NONE &&
			(settings->charge_continuation_range == g_math_real_zero ||
				settings->charge_continuation_range > prop_ref->distance) &&
			view->threat_level >= _threat_recently_seen)
		{
			real closing_distance;
			real random;
			bool has_closing_room = actor_vehicle_has_closing_room(actor_index, actor->current_target_prop_ref_index, &closing_distance);

			if (settings->clearance_radius * 2.0f > prop_ref->distance)
				has_closing_room = false;
			if (actor_vehicle_has_charge_angle(actor_index, actor->current_target_prop_ref_index, settings, closing_distance, true))
			{
				if (has_closing_room)
				{
					result = g_actor_behavior_result_continue;
				}
				else if (g_actor_behavior_handler_table[_behavior_vehicle_ram]->disabled_decision_stamp !=
						g_actor_behavior_decision_stamp &&
					(g_actor_behavior_handler_table[_behavior_vehicle_ram]->mask & g_actor_behavior_state_mask) ==
						g_actor_behavior_state_mask &&
					TEST_FIELD_BIT(SLOT_TYPE_BITS->can_ram) &&
					actor_behavior_vehicle_ram_priority(actor_index) > k_actor_priority_none &&
					(prop_node_observation(prop_ref)->vehicle_index != NONE ||
						// The shared prop holds the player flag. The expanded lookup preserves the original code.
						!((s_ai_prop *)g_props->data)[prop_ref->prop_index & k_record_pool_index_mask].is_player_controlled ||
						(random = random_draw_fraction(&g_random_seeds->deterministic_seed),
							game_get_campaign_modifier(k_ram_player_on_foot_chance_row) > random)))
				{
					result = _behavior_vehicle_ram;
				}
				else
				{
					result = _behavior_vehicle_reposition;
				}
			}
		}
	}
	return result;
}

// Checks the path ahead and always returns true. A blocking edge with k_edge_stops_ram_flag
// or a required jump inside the arrival radius clears drive_ticks so the next evaluation
// starts recovery.
// @retail 0x1ab770
bool __stdcall actor_behavior_vehicle_ram_move(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (!actor->is_flying)
	{
		actor_update_path_location(actor_index);
		if (actor->path_location.sector_index != NONE)
		{
			real radius = actor_get_arrival_radius(actor_index);
			s_structure_bsp_tag *structure = g_loaded_level_section;
			s_pathfinding_data *pathfinding = NULL;
			vector3f direction;
			s_path_trace_result trace;

			if (structure->pathfinding_count > 0)
				pathfinding = structure->pathfinding;
			path_node_vector_from_world(actor->path_location.point.binding_index, &actor->forward, &direction);
			path_trace_sectors(pathfinding, &actor->path_location.point.point, actor->path_location.sector_index,
				NONE, &direction, k_ram_trace_distance, NULL, &trace);
			// Check the blocking edge for a forced stop or a jump within the arrival radius.
			// The pointer keeps the original stack access to the trace.
			s_path_trace_result *result = &trace;
			if (result->blocked && result->edge_index != k_pathfinding_invalid_index)
			{
				s_pathfinding_edge *edge = &pathfinding->edges[result->edge_index];
				if ((edge->flags & k_edge_stops_ram_flag) ||
					((edge->flags & k_pathfinding_edge_jump_transition_flag) && radius > result->distance))
					((s_vehicle_ram_slot *)slot)->drive_ticks = 0;
			}
		}
	}
	return true;
}

/* The ram is open to drivers in alert states 1 to 9. The mask is copied into the handler at start-up. */
long g_actor_behavior_vehicle_ram_mask = k_alert_driver_mask;

s_slot_action_handler g_actor_behavior_vehicle_ram =
{
	{
		_behavior_vehicle_ram, _slot_action, 0, k_initial_decision_stamp, 0,
		actor_behavior_vehicle_ram_priority, actor_behavior_vehicle_ram_evaluate, actor_behavior_vehicle_ram_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_vehicle_ram_move, 0, actor_behavior_vehicle_ram_control
};
static c_slot_mask_initializer actor_vehicle_ram_initialize_mask(g_actor_behavior_vehicle_ram.head.mask,
	g_actor_behavior_vehicle_ram_mask);

/* The charge is open to drivers in alert states 6 to 9. */
long g_actor_behavior_vehicle_charging_mask = k_charge_driver_mask;

s_slot_action_handler g_actor_behavior_vehicle_charging =
{
	{
		_behavior_vehicle_charging, _slot_action, 0, k_initial_decision_stamp, 0,
		actor_behavior_vehicle_charging_priority, actor_behavior_vehicle_charging_evaluate,
		actor_behavior_vehicle_charging_start, actor_behavior_vehicle_charging_stop, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_vehicle_charging_move, 0, actor_behavior_vehicle_charging_update_controls
};
static c_slot_mask_initializer actor_vehicle_charge_initialize_mask(g_actor_behavior_vehicle_charging.head.mask,
	g_actor_behavior_vehicle_charging_mask);
