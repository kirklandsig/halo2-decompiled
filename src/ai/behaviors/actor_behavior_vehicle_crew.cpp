// @flags /O2 /arch:SSE /Gr
// Drivers stop for players, pick up gunners and seek firing positions.
// Crew members decide when to leave an idle or threatened vehicle.
// Start with the five handler tables below actor_behavior_vehicle_combat_control.
// They list the callbacks for each behavior. actor_behavior_vehicle_collect.cpp decides
// when the driver stops approaching an ally and hands over to vehicle entry.

#include "unit_request_dispatch.h"
#include "base_definitions.h"
#include "unit_record.h"
#include "props.h"
#include "player_datum.h"
#include "vehicle_tag_definition.h"
#include "ai_team_sides.h"
#include "firing_position_ownership.h"
#include "actor_movement_goals.h"
#include "units.h"
#include "data_array.h"
#include "actor_movement.h"
#include "actor_firing_position_request.h"
#include "actor_shared_records.h"

#include "actor_behavior_vehicle_crew.h"
#include "actor_vehicle_slots.h"
#include "actor_behavior_vehicle_enter.h"
#include "object_queries.h"
#include "unit_requests.h"
#include "quaternion_and_segment_math.h"
#include "actor_path_movement.h"
#include "x87_round.h"
#include "actor_behavior_vehicle_collect.h"
#include "actor_behavior_deploy_weapon.h"
#include "actor_behavior.h"
#include "ai_path_locations.h"
#include "actor_path_planning.h"
#include "ai.h"
#include "simulation_entity_create.h"

enum
{
	k_alert_passenger_mask = 0x13fe,
	k_alert_driver_or_passenger_mask = 0x1bfe,
	k_combat_driver_mask = 0xb80
};

#define k_escape_body_vitality 0.1f
#define k_halt_attention_seconds 2.0f
#define k_initial_ally_distance 3.4028235e38f
#define k_combat_approach_radii 2.0f
#define k_player_proximity_squared 6.25f
#define k_nearby_player_delay_seconds 3.0f
#define k_alert_gunner_delay_seconds 10.0f

CHECK_OFFSET(s_prop_node_view, detection_level, offsetof(s_prop_ref, detection_level));

struct s_vehicle_halt_slot
{
	s_slot_header header;
	long prop_ref_index;
	byte unknown10[sizeof(s_slot) - 0x10];
};
CHECK_SIZE(s_vehicle_halt_slot, sizeof(s_slot));
CHECK_OFFSET(s_vehicle_halt_slot, prop_ref_index, 0xc);

short __stdcall actor_behavior_vehicle_exit_trigger(long actor_index, s_slot *slot);

// Requests that the crew member escape a threatened vehicle unless scripted or in a boarding seat.
// Low body vitality or a passing hazard prompts escape only if the vehicle has neither a driver nor an actor
// of its own. A projectile attached to the crew member or vehicle prompts escape even with a driver.
// The trigger always returns NONE. The exit request goes straight to the unit.
// @retail 0x1bc2a0
short __stdcall actor_behavior_vehicle_escape_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	if (actor->first_command_script_index != NONE)
		goto done;

	{
		long vehicle_index = actor->vehicle_index;
		if (vehicle_index == NONE || actor->is_in_boarding_seat)
			goto done;

		// The unit record identifies the driver separately from the vehicle's own actor.
		s_unit_record *vehicle = (s_unit_record *)object_get(vehicle_index);
		if (vehicle->driver_index == NONE && vehicle->actor_index == NONE)
		{
			if ((actor->hazard_type == _hazard_projectile || actor->hazard_type == _hazard_damaged_vehicle) &&
				prop_node_get(actor->hazard_prop_ref_index)->state >= _prop_perceived)
			{
				vector3f direction;
				point3f const *end = &actor->predicted_hazard_position;
				point3f const *start = &actor->hazard_position;
				direction.i = end->x - start->x;
				direction.j = end->y - start->y;
				direction.k = end->z - start->z;
				real radius = actor->hazard_radius;
				if (point_to_segment_distance_squared(&actor->position, start, &direction) < radius * radius)
					goto trigger;
			}
			if (vehicle->body_vitality < k_escape_body_vitality)
				goto trigger;
		}
		if (actor->hazard_type == _hazard_projectile)
		{
			s_slot_object_view *object = (s_slot_object_view *)object_try_get(actor->hazard_object_index, NONE);
			if (object && (object->parent_index == actor->unit_index || object->parent_index == vehicle_index))
				goto trigger;
		}
	}
	goto done;
trigger:
	unit_request_by_type(actor->unit_index, _unit_request_vehicle_exit);
done:
	return g_actor_behavior_result_none;
}

// Measures the distance from the driver to a possible gunner, including height.
inline real distance3d_fast(point3f const *from, point3f const *to)
{
	real dx = from->x - to->x;
	real dy = from->y - to->y;
	real dz = from->z - to->z;

	return (real)sqrt(dy * dy + (dx * dx + dz * dz));
}

// Gives stopping for a player high priority once a nonhostile driver's attention counter exceeds two seconds
// worth of ticks. A nearby player on foot can draw this attention. The counter can advance twice per tick
// when the player faces the driver from less than 2.5 units away.
// actor_assess_combat_situation chooses the player and counts the ticks.
// @retail 0x1bc420
short __stdcall actor_behavior_vehicle_halt_priority(long actor_index)
{
	short result = k_actor_priority_none;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->team == k_ai_player_team || !team_is_enemy(actor->team, k_ai_player_team))
	{
		if (actor->attention_player_slot != NONE)
		{
			if (actor->player_attention_ticks > real_to_long(g_game_time_globals->ticks_per_second * k_halt_attention_seconds))
				result = k_actor_priority_high;
		}
	}
	return result;
}

// Clears the driver's movement goal and path and returns true if the driver's team is friendly
// or neutral to the player team. A hostile driver keeps the goal and path and returns false.
// @retail 0x1bc4f0
bool __stdcall actor_behavior_vehicle_halt_start(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;

	if (actor->team == k_ai_player_team || !team_is_enemy(actor->team, k_ai_player_team))
	{
		actor_reset_movement_goal(actor_index);
		result = true;
	}
	return result;
}

// Ends the halt when no player holds the driver's attention or the halt slot's reference
// to an observed object (prop_ref_index) is NONE.
// @retail 0x1bc580
short __stdcall actor_behavior_vehicle_halt_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	s_vehicle_halt_slot *state = (s_vehicle_halt_slot *)slot;
	short result = g_actor_behavior_result_continue;

	// As in the original, halt start leaves prop_ref_index at zero, which passes the test against NONE.
	if (state->prop_ref_index == NONE || actor_get(actor_index)->attention_player_slot == NONE)
		result = g_actor_behavior_result_none;
	return result;
}

// Returns the nearest actor on foot in the caller's clump, a group of nearby teammates, or NONE.
// Skips the caller and the actor named by ignore_index.
// @retail 0x1bc5d0
long actor_find_nearest_ally_afoot(long actor_index, long ignore_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long result = NONE;

	if (actor->clump_index != NONE)
	{
		real best_distance = k_initial_ally_distance;
		s_clump_member_iterator iterator;
		iterator.next_index = clump_get_by_index(actor->clump_index)->first_actor_index;
		s_actor_view *other;

		while ((other = clump_next_member(&iterator)) != NULL)
		{
			long other_index = iterator.index;
			if (other_index != actor_index && other_index != ignore_index && other->vehicle_index == NONE)
			{
				real distance = distance3d_fast(&actor->position, &other->position);

				if (best_distance > distance)
				{
					best_distance = distance;
					result = other_index;
				}
			}
		}
	}
	return result;
}

// Gives a gunner pickup high priority if the clump has another member, no weapon seat is occupied
// and at least one weapon seat is free and unreserved. Otherwise returns zero.
// Boarding seats never count. The start callback checks for an ally on foot.
// @retail 0x1bc6d0
short __stdcall actor_behavior_vehicle_collect_priority(long actor_index)
{
	short result = k_actor_priority_none;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->clump_index == NONE)
		return k_actor_priority_none;

	if (clump_get_by_index(actor->clump_index)->member_count > 1)
	{
		s_object_seat seats[k_vehicle_seat_capacity];
		short occupied_weapon_seats = 0;
		short free_weapon_seats = 0;
		short seat_count;
		{
			short seats_listed = 0;

			unit_collect_seats(actor->vehicle_index, seats, &seats_listed, k_vehicle_seat_capacity);
			seat_count = seats_listed;
		}
		for (short seat_index = 0; seat_index < seat_count; seat_index++)
		{
			s_unit_seat_definition *definition = seats[seat_index].definition;

			if (!TEST_FIELD_BIT(definition->flags.is_boarding_seat))
			{
				bool controls_weapon = TEST_FIELD_BIT(definition->flags.controls_weapon);

				if (unit_seat_find_seated_child(seats[seat_index].object_index, seats[seat_index].seat_index) != NONE)
				{
					if (controls_weapon)
						occupied_weapon_seats++;
				}
				else if (!actor_vehicle_seat_is_reserved(actor_index, seats[seat_index].object_index,
					seats[seat_index].seat_index, false) && controls_weapon)
				{
					free_weapon_seats++;
				}
			}
		}
		if (occupied_weapon_seats == 0 && free_weapon_seats > 0)
			result = k_actor_priority_high;
	}
	return result;
}

// Starts a pickup and returns true unless the first start fails to find an ally on foot.
// The first start chooses the nearest such clump member. Later starts keep the chosen ally.
// Every start clears the flag that says the approach has begun.
// @retail 0x1bc810
bool __stdcall actor_behavior_vehicle_collect_start(long actor_index, s_slot *slot)
{
	s_vehicle_collect_slot *state = (s_vehicle_collect_slot *)slot;
	bool result = true;

	if (!state->is_initialized)
	{
		state->can_change_target = true;
		state->unused_pickup_value = 0.0f;
		state->ally_index = actor_find_nearest_ally_afoot(actor_index, NONE);
		state->unused_pickup_flag = true;
		state->is_initialized = true;
		result = state->ally_index != NONE;
	}
	state->has_started_approach = false;
	return result;
}

// Guides the driver toward the chosen ally and returns true while the pickup can continue.
// If setting the goal fails and the actor may switch targets, choosing the nearest other ally
// on foot counts as success. The driver tries the new goal on a later path update.
// A missing ally fails the move without a retry. So does an ally whose position has no known sector,
// a patch of walkable ground.
// @retail 0x1bc980
bool __stdcall actor_behavior_vehicle_collect_move(long actor_index, s_slot *slot)
{
	s_vehicle_collect_slot *state = (s_vehicle_collect_slot *)slot;
	bool result = true;

	if (state->ally_index == NONE)
		return false;
	if (actor_get(actor_index)->can_update_path)
	{
		s_actor_view *other = actor_get(state->ally_index);

		state->has_started_approach = true;
		actor_update_path_location(state->ally_index);
		if (other->path_location.sector_index != NONE)
		{
			result = actor_set_point_goal(actor_index, &other->path_location.point,
				other->path_location.sector_index, NONE, false);
			if (!result && state->can_change_target)
			{
				state->ally_index = actor_find_nearest_ally_afoot(actor_index, state->ally_index);
				state->has_started_approach = false;
				result = state->ally_index != NONE;
			}
		}
		else
			result = false;
	}
	return result;
}

// Makes the driver look along its path while it has a valid path.
// @retail 0x1bca20
void __stdcall actor_behavior_vehicle_collect_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->has_valid_path)
	{
		actor->aiming_mode = _actor_aim_requested;
		actor->aiming_direction_type = _actor_direction_path;
	}
}

// Gives vehicle combat high priority when detection of the target is at least clear.
// Sound or a recent event can count as clear detection even without a sighting.
// @retail 0x1bca60
short __stdcall actor_behavior_vehicle_combat_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = k_actor_priority_none;

	if (actor->current_target_prop_ref_index != NONE && prop_node_get(actor->current_target_prop_ref_index)->detection_level >= _detection_clear)
		result = k_actor_priority_high;
	return result;
}

// Adds the driver's claimed firing position to its history when the route reports arrival.
// The history holds the four positions the actor remembers. Later searches normally skip them.
// @retail 0x1bcc10
void __stdcall actor_behavior_vehicle_combat_tick(long actor_index, s_slot *slot)
{
	bool has_arrived = actor_get(actor_index)->route_status == k_route_arrived;
	s_actor_view *actor = actor_get(actor_index);

	if (has_arrived)
		actor_remember_firing_position(actor_index, actor->claimed_firing_position, false);
}

// Chooses a firing position for the driver in combat and returns true unless the search finds no position.
// An empty search stops further path updates this tick. Skipping the search counts as success.
// A position the driver cannot adopt goes into the history, but the move still succeeds.
// @retail 0x1bcab0
bool __stdcall actor_behavior_vehicle_combat_move(long actor_index, s_slot *slot)
{
	bool result = true;
	s_actor_view *actor = actor_get(actor_index);
	if (actor->can_update_path)
	{
		// Favor positions ahead of vehicles that steer by turning into the path.
		s_firing_position_request request;
		memset(&request, 0, sizeof(request));
		request.type = _firing_position_search_combat;
		if (actor->steering_mode == _actor_steer_forward_flight || actor->steering_mode == _actor_steer_by_arc)
			request.prefers_forward_positions = true;

		// Keep a claim as a preference while following a path with room left to travel.
		if (!REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none) &&
			(!actor_is_following_path(actor_index) ||
			 actor_get_remaining_path_length(actor_index) < actor_get_arrival_radius(actor_index) * k_combat_approach_radii))
		{
			actor_remember_firing_position(actor_index, actor->claimed_firing_position, false);
		}
		else
		{
			request.has_preferred_position = true;
			request.preferred_reference = actor->claimed_firing_position;
		}

		// A failed search can fall back to a reusable claim. Only a fresh search can supply a path in scratch.
		byte *scratch = ai_scratch_buffer_get();
		long owner_index;
		bool has_search_path;
		s_reference reference = firing_position_search_with_fallback((s_firing_position_search *)&request, actor_index,
			NULL, &owner_index, scratch, &has_search_path);
		if (REFERENCE_EQUAL(reference, g_firing_position_none))
		{
			result = false;
		}
		else
		{
			s_reference candidate = reference;
			reference = actor_adopt_firing_position(actor_index, candidate, owner_index, scratch, has_search_path, true);
			if (REFERENCE_EQUAL(reference, g_firing_position_none))
				actor_remember_firing_position(actor_index, candidate, false);
		}
		if (!result)
			actor_get(actor_index)->can_update_path = false;
		ai_scratch_buffer_release(scratch);
	}
	return result;
}

// Aims at the target, requests fire and lets the vehicle pass through its goal without stopping.
// @retail 0x1bcc50
void __stdcall actor_behavior_vehicle_combat_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	actor->aiming_mode = _actor_aim_while_moving;
	actor->aiming_direction_type = _actor_direction_target;
	actor->can_pass_through = true;
	actor->wants_to_fire = true;
}

// Alert states 1 to 9, riding along. The handler gets this mask at startup, as in the original.
long g_actor_behavior_vehicle_exit_trigger_mask = k_alert_passenger_mask;

s_slot_trigger_handler g_actor_behavior_vehicle_exit =
{
	_behavior_vehicle_exit, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_vehicle_exit_trigger
};
static c_slot_mask_initializer actor_vehicle_exit_initialize_mask(
	g_actor_behavior_vehicle_exit.mask, g_actor_behavior_vehicle_exit_trigger_mask);

// Alert states 1 to 9, driving or riding along. The handler gets this mask at startup, as in the original.
long g_actor_behavior_vehicle_escape_trigger_mask = k_alert_driver_or_passenger_mask;

s_slot_trigger_handler g_actor_behavior_vehicle_escape =
{
	_behavior_vehicle_escape, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_vehicle_escape_trigger
};
static c_slot_mask_initializer actor_vehicle_escape_initialize_mask(
	g_actor_behavior_vehicle_escape.mask, g_actor_behavior_vehicle_escape_trigger_mask);

s_slot_action_handler g_actor_behavior_vehicle_halt =
{
	{
		_behavior_vehicle_halt, _slot_action, k_any_alert_driver_mask, k_initial_decision_stamp, 0,
		actor_behavior_vehicle_halt_priority, actor_behavior_vehicle_halt_evaluate,
		actor_behavior_vehicle_halt_start, slot_proc_nothing, NONE, {0},
		0, actor_behavior_release_prop, 0, 0, 0, 0, 0
	},
	slot_start_true, 0, slot_proc_nothing
};

// The chooser passes the next slot's address through evaluate_argument.
// The usual bool parameter exposes only the low byte of that address.
// The pickup evaluator uses the full address to write the vehicle index into the next slot.
s_slot_action_handler g_actor_behavior_vehicle_collect =
{
	{
		_behavior_vehicle_collect, _slot_action, k_any_alert_driver_mask, k_initial_decision_stamp, 0,
		actor_behavior_vehicle_collect_priority, (t_slot_evaluate)actor_behavior_vehicle_collect_evaluate,
		actor_behavior_vehicle_collect_start, 0, NONE, {0},
		actor_behavior_clear_matching_slot_index, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_vehicle_collect_move, 0, actor_behavior_vehicle_collect_control
};

// Alert states 7 to 9, driving. The handler gets this mask at startup, as in the original.
long g_actor_behavior_vehicle_combat_mask = k_combat_driver_mask;

s_slot_action_handler g_actor_behavior_vehicle_combat =
{
	{
		_behavior_vehicle_combat, _slot_action, 0, k_initial_decision_stamp, 0,
		actor_behavior_vehicle_combat_priority, actor_behavior_evaluate_continue, 0, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_vehicle_combat_move, actor_behavior_vehicle_combat_tick, actor_behavior_vehicle_combat_control
};
static c_slot_mask_initializer actor_vehicle_combat_initialize_mask(
	g_actor_behavior_vehicle_combat.head.mask, g_actor_behavior_vehicle_combat_mask);

// Requests a passenger exit when the driver is gone and the exit delay has expired.
// Gunners in vehicles without driver controls skip the driver and player checks.
// Such a gunner can leave immediately if the gun cannot face a current or just-lost target.
// The trigger always returns NONE, even when it requests an exit.
// @retail 0x1bbf40
short __stdcall actor_behavior_vehicle_exit_trigger(long actor_index, s_slot *slot)
{
	bool allow_exit = false;
	s_actor_view *actor = actor_get(actor_index);
	if (actor->first_command_script_index == NONE && actor->vehicle_index != NONE && !actor->is_in_boarding_seat)
	{
		s_vehicle_tag_definition *vehicle =
			(s_vehicle_tag_definition *)g_tag_instances[object_get(actor->vehicle_index)->tag_index & k_tag_index_mask].bytes;
		bool fixed_gunner;
		if (vehicle->type == _vehicle_no_drive && actor->is_gunner)
			fixed_gunner = true;
		else
		{
			fixed_gunner = false;

			// Passengers stay if the steering seat lookup finds a rider. On an attached unit it can miss the driver.
			// Nonhostile passengers also honor a player's reservation.
			if (vehicle_get_steering_unit(actor->vehicle_index) != NONE)
				goto done;
			long seat_object_index = NONE;
			short driver_seat = vehicle_find_driver_seat(actor->vehicle_index, &seat_object_index);
			allow_exit = true;
			if (!team_is_enemy(actor->team, k_ai_player_team))
			{
				// A reservation or the passenger's attention gives the player time to board.
				s_data_datum_iterator iterator;
				iterator.data = g_player_records;
				iterator.index = NONE;
				iterator.datum_index = NONE;
				while (data_datum_iterator_next(&iterator))
				{
					if (iterator.datum_index == NONE)
						continue;
					s_ai_player *player = ai_player_get(iterator.datum_index);
					short player_index = ai_player_index_get(iterator.datum_index);
					if (player)
					{
						// As in the original, driver_seat can differ from the reserved seat number on an attached unit.
						if (player->reserved_vehicle_index == seat_object_index && player->reserved_seat_index == driver_seat &&
							player->seat_reservation_ticks > 0)
							goto done;
						if (actor->attention_player_slot == player_index)
							goto done;
					}

					// Give a nearby player time to board even without a reservation.
					long unit_index = ((s_player_datum *)iterator.datum)->unit_index;
					if (unit_index != NONE)
					{
						point3f vehicle_point;
						point3f unit_point;
						object_get_world_position(actor->vehicle_index, &vehicle_point);
						object_get_world_position(unit_index, &unit_point);
						real dx = unit_point.x - vehicle_point.x;
						real dy = unit_point.y - vehicle_point.y;
						real dz = unit_point.z - vehicle_point.z;
						if (dx * dx + dy * dy + dz * dz < k_player_proximity_squared)
						{
							short minimum_ticks = (short)real_to_long(
								(real)g_game_time_globals->ticks_per_second * k_nearby_player_delay_seconds);
							if (actor->vehicle_exit_delay_ticks < minimum_ticks)
								actor->vehicle_exit_delay_ticks = minimum_ticks;
							goto done;
						}
					}
				}
			}
			/* This empty statement is here to match the original's code. */
			do
			{
			}
			while (false);
		}

		// At alert state 3 or higher, gunners raise the exit timer to at least ten seconds.
		if (actor->is_gunner)
		{
			if (actor->alert_state >= k_alert_fast_notice)
			{
				short minimum_ticks = (short)real_to_long(
					(real)g_game_time_globals->ticks_per_second * k_alert_gunner_delay_seconds);
				if (actor->vehicle_exit_delay_ticks < minimum_ticks)
					actor->vehicle_exit_delay_ticks = minimum_ticks;
				allow_exit = false;
			}
			else
				allow_exit = true;
		}

		// A fixed gunner requests exit immediately if the gun cannot face a current or just-lost target.
		if (fixed_gunner && actor->current_target_prop_ref_index != NONE)
		{
			s_prop_node_view *prop = prop_node_get(actor->current_target_prop_ref_index);
			if (prop->state >= _prop_perceived && prop->state <= _prop_just_lost &&
				!vehicle_gun_can_face_prop(actor->vehicle_index, actor->current_target_prop_ref_index))
			{
				actor->vehicle_exit_delay_ticks = 0;
				allow_exit = true;
			}
		}
		if (allow_exit && actor->vehicle_exit_delay_ticks <= 0)
			unit_request_by_type(actor->unit_index, _unit_request_vehicle_exit);
	}
done:
	return g_actor_behavior_result_none;
}
