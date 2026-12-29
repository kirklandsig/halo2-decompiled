// @flags /O2 /arch:SSE /Gr
// The actor's movement update steers its unit or vehicle along a path or in a directly ordered direction.
// It checks for lack of progress, decides whether to crouch and updates idle animations.
// An actor that stops making progress can try another route.

#include "object_kinds.h"
#include "unit_record.h"
#include "base_definitions.h"
#include "actor_datum.h"
#include "globals.h"
#include "real_math_types.h"
#include "actor_path_movement.h"
#include "slot_handler.h"

#include "actor_movement.h"
#include "actor_aim_and_gaze.h"
#include "actor_unit_management.h"
#include "character_tag_accessors.h"
#include "actor_behavior.h"
#include "actor_path_following.h"
#include "actor_vehicle_turns.h"
#include "actor_forward_flight.h"
#include "actor_flight_movement.h"
#include "actor_vehicle_strafing.h"
#include "actor_path_maneuvers.h"
#include "actor_biped_steering.h"

enum
{
	k_requires_stationary_fire_flag = 1, // The bit s_character_weapon_settings::requires_stationary_fire as a mask.
	k_isolated_search_limit = 5,
	k_recovery_request_priority = 3
};

#define k_stuck_distance_squared 0.0009f
#define k_stuck_seconds 2.0f

// Steer the actor, check its progress, choose whether to crouch and update its idle animation.
// Direct movement bypasses path advancement. Otherwise the actor can reach several waypoints in one
// tick while it keeps moving. Vehicle and flight steering save the previous tick's values on pass 0.
// @retail 0x1f38c0
void actor_update_movement(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short pass = k_first_steering_pass;

	actor_update_movement_aim(actor_index);
	actor->reference_facing = actor->forward;
	actor->requires_precise_facing = false;
	actor->can_turn_freely = true;

	// Direct movement supplies its own direction and initially disables free turns to follow the aim.
	vector3f override_direction;
	if (actor->has_movement_override && actor_get_movement_override(actor_index, &override_direction))
	{
		actor->has_direct_movement = true;
		actor->direct_movement_vector = override_direction;
	}
	if (actor->has_direct_movement)
	{
		actor->path_direction = actor->direct_movement_vector;
		actor->is_moving = true;
		actor->can_turn_freely = false;
	}

	// A pause or a weapon that needs a stationary burst can stop the move.
	if (actor->movement_pause_ticks > 0)
	{
		actor->movement_pause_ticks--;
		actor->should_stop_moving = true;
	}
	if (actor->should_stop_moving)
	{
		actor->is_moving = false;
	}
	else
	{
		long weapon_index = actor_find_active_weapon(actor_index);
		if (weapon_index != NONE)
		{
			s_character_weapon_settings const *weapon = (s_character_weapon_settings const *)
				actor_get_character_weapon_settings(actor_index, object_get(weapon_index)->tag_index);
			if (weapon && (weapon->flags_low & k_requires_stationary_fire_flag) && actor->firing_state == _actor_firing_burst)
				actor->is_moving = false;
		}
	}

	// Steer again if this tick carries the actor past an intermediate waypoint.
	do
	{
		switch (actor->steering_mode)
		{
		case _actor_steer_by_arc:
			actor_vehicle_steer_by_arc(actor_index, actor->vehicle_index, &actor->path_direction, &actor->reference_facing,
				&actor->movement_axis, &actor->movement.i, &actor->is_steering_blocked, &actor->has_reached_waypoint, pass);
			break;
		case _actor_steer_forward_flight:
			actor_update_forward_flight(actor_index, actor->vehicle_index, &actor->path_direction, &actor->reference_facing,
				&actor->movement_axis, &actor->movement, &actor->is_steering_blocked, &actor->has_reached_waypoint, pass);
			break;
		case _actor_steer_flight:
			actor_update_flight_movement(actor_index, actor->vehicle_index, &actor->path_direction, &actor->reference_facing,
				&actor->movement_axis, &actor->movement, &actor->is_steering_blocked, &actor->has_reached_waypoint, pass);
			break;
		case _actor_steer_strafing_vehicle:
			actor_update_strafing_vehicle(actor_index, actor->vehicle_index, &actor->path_direction, &actor->reference_facing,
				&actor->movement_axis, &actor->movement, &actor->is_steering_blocked, &actor->has_reached_waypoint, pass);
			break;
		case _actor_steer_unit:
			// A biped can enter flight or a vertical climb through its physics mode.
			if (actor->is_flying)
			{
				actor_update_flight_movement(actor_index, actor->unit_index, &actor->path_direction, &actor->reference_facing,
					&actor->movement_axis, &actor->movement, &actor->is_steering_blocked, &actor->has_reached_waypoint, pass);
			}
			else
			{
				long unit_index = actor->unit_index;
				s_biped_record const *unit = (s_biped_record const *)object_get(unit_index);
				if (unit->object_type == _object_kind_biped)
				{
					switch (unit->physics_mode)
					{
					case _biped_physics_flying:
						actor_update_flight_movement(actor_index, unit_index, &actor->path_direction, &actor->reference_facing,
							&actor->movement_axis, &actor->movement, &actor->is_steering_blocked, &actor->has_reached_waypoint, pass);
						break;
					case _biped_physics_vertical_animation:
						actor_update_vertical_movement(actor_index, &actor->path_direction, &actor->reference_facing,
							&actor->movement_axis, &actor->movement, &actor->has_reached_waypoint);
						break;
					default:
						actor_update_biped_movement(actor_index, &actor->path_direction, &actor->reference_facing,
							&actor->movement_axis, &actor->movement, &actor->is_steering_blocked, &actor->has_reached_waypoint);
						break;
					}
				}
			}
			break;
		default:
			actor->is_moving = false;
			actor->has_reached_waypoint = false;
			actor->movement_axis = _movement_axis_forward;
			break;
		}
		pass++;
	}
	while (!actor->has_direct_movement && actor->has_reached_waypoint && actor_path_advance(actor_index) && actor->is_moving);
	if (actor->has_reached_waypoint)
		actor->is_moving = false;

	// Count ticks within 0.03 of the reference position, even on a direct move.
	// Moving farther resets the count but leaves is_stuck set until the actor stops.
	if (actor->is_moving)
	{
		vector3f displacement;
		displacement.i = actor->stuck_reference_position.x - actor->position.x;
		displacement.j = actor->stuck_reference_position.y - actor->position.y;
		displacement.k = actor->stuck_reference_position.z - actor->position.z;
		if (k_stuck_distance_squared > displacement.k * displacement.k +
			displacement.j * displacement.j + displacement.i * displacement.i)
		{
			actor->stuck_ticks++;
		}
		else
		{
			actor->stuck_ticks = 0;
			actor->stuck_reference_position = actor->position;
		}

		// Only path followers advance the mask when stuck. Each saved link has a low bit in path_exclusion_mask
		// that excludes it from a new search. The next bit requests forced obstacle avoidance.
		// Counting up tries one combination after another.
		if (actor->stuck_ticks * g_game_time_globals->seconds_per_tick > k_stuck_seconds)
		{
			actor->is_stuck = true;
			if (actor_is_following_path(actor_index))
			{
				if (++actor->path_exclusion_mask > k_last_path_exclusion_mask)
					actor->path_exclusion_mask = 0;
				actor->stuck_ticks = 0;
			}
		}
	}
	else
	{
		actor->is_stuck = false;
		actor->stuck_reference_position = actor->position;
		actor->stuck_ticks = 0;
	}

	// Repeated ground searches with no reachable approach to a firing position can signal isolation.
	// Offer path recovery for one second. Place it after the dive trigger in the top group's child list.
	if (actor->isolated_search_count > k_isolated_search_limit)
	{
		actor_behavior_queue_request(actor_index, _behavior_path_recovery,
			(short)real_to_long((real)g_game_time_globals->ticks_per_second), k_recovery_request_priority,
			_behavior_top, _behavior_dive_trigger, _insertion_after);
		actor->isolated_search_count = 0;
	}
	if (actor->is_moving)
		actor->can_turn_freely = false;

	// Choose the moving or resting stance, then pass it to the unit.
	s_character_movement_view const *character = (s_character_movement_view const *)
		character_movement_settings_get(actor->character_index);
	bool should_crouch = false;
	if ((!character || !(character->flags & k_movement_no_crouch_flag)) && !actor->is_passenger)
	{
		if (actor_get(actor_index)->has_valid_path && actor->is_moving)
			should_crouch = actor->should_crouch_while_moving;
		else
			should_crouch = actor->should_crouch_at_rest;
	}
	// Fetch the actor again for the unit request to preserve the original lookup.
	s_actor_view *current = actor_get(actor_index);
	current->is_crouching = should_crouch;
	if (should_crouch)
		current->unit_action_requests |= k_actor_crouch_request_flag;
	else
		current->unit_action_requests &= ~k_actor_crouch_request_flag;

	actor_update_idle_animation(actor_index);
}
