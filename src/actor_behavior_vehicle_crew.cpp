// @flags /O2 /arch:SSE /Gr
/* Behaviors of actors in vehicles: getting out on their own (triggers 0x5b and 0x5c), halting for a friendly
   player (0x5a), fetching an ally on foot (0x59) and driving in combat (0x51). */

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
#include "object_surface_lighting.h"
#include "actor_firing_position_request.h"
#include "actor_shared_records.h"

#include "actor_behavior_vehicle_crew.h"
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
	k_vehicle_behavior_priority = 3,
	k_vehicle_combat_perception = 2,
	_firing_position_search_combat = 0,
	_steering_mode_forward_flight = 4,
	_steering_mode_arc = 5,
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

struct s_vehicle_halt_slot
{
	s_slot_header header;
	long prop_ref_index;
	byte unknown10[0x40 - 0x10];
};

short __stdcall actor_behavior_vehicle_exit_trigger(long actor_index, s_slot *slot);

// Skips scripted actors and boarding seats. In a vehicle with neither a driver nor an actor of its
// own, requests exit below 10% body vitality or in the path of a projectile or damaged vehicle.
// A projectile attached to the actor or vehicle triggers exit even with a driver.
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

		s_slot_object_view *vehicle = object_get(vehicle_index);
		if (((s_unit_record *)vehicle)->driver_index == NONE && vehicle->actor_index == NONE)
		{
			if ((actor->hazard_type == _hazard_projectile || actor->hazard_type == _hazard_damaged_vehicle) && prop_node_get(actor->hazard_prop_ref_index)->state >= _prop_perceived)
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

struct s_vehicle_collect_slot
{
	s_slot_header header;
	real unknown0c;
	long ally_index;
	bool is_initialized;
	bool can_change_target;
	bool unknown16;
	bool has_started_approach;
	byte unknown18[0x40 - 0x18];
};

inline real distance3d_fast(point3f const *from, point3f const *to)
{
	real dx = from->x - to->x;
	real dy = from->y - to->y;
	real dz = from->z - to->z;

	return (real)sqrt(dy * dy + (dx * dx + dz * dz));
}

// Priority 3 if the actor is not hostile to team 1 and has paid attention to a player for
// more than two seconds.
// @retail 0x1bc420
short __stdcall actor_behavior_vehicle_halt_priority(long actor_index)
{
	short result = 0;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->team == k_ai_player_team || !team_is_enemy(actor->team, k_ai_player_team))
	{
		if (actor->attention_player_index != NONE)
		{
			if (actor->player_attention_ticks > real_to_long(g_game_time_globals->ticks_per_second * k_halt_attention_seconds))
				result = k_vehicle_behavior_priority;
		}
	}
	return result;
}

// Stops the actor. Fails when its team is an enemy of the players' team (1).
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

// Ends the halt when no player holds the actor's attention any more or the state has no prop.
// @retail 0x1bc580
short __stdcall actor_behavior_vehicle_halt_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_vehicle_halt_slot *state = (s_vehicle_halt_slot *)slot;
	short result = g_actor_behavior_result_continue;

	if (state->prop_ref_index == NONE || actor_get(actor_index)->attention_player_index == NONE)
		result = g_actor_behavior_result_none;
	return result;
}

// Finds the nearest actor of the actor's group that is not in a vehicle, except ignore_index, or NONE.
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

// Fetch a gunner only if no weapon seat is occupied and one is available to a clump member.
// @retail 0x1bc6d0
short __stdcall actor_behavior_vehicle_collect_priority(long actor_index)
{
	short result = 0;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->clump_index == NONE)
		return 0;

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
				else if (!actor_vehicle_seat_is_reserved(actor_index, seats[seat_index].object_index, seats[seat_index].seat_index, false) && controls_weapon)
				{
					free_weapon_seats++;
				}
			}
		}
		if (occupied_weapon_seats == 0 && free_weapon_seats > 0)
			result = k_vehicle_behavior_priority;
	}
	return result;
}

// Chooses the nearest ally on foot to drive to. Fails when there is none.
// @retail 0x1bc810
bool __stdcall actor_behavior_vehicle_collect_start(long actor_index, s_slot *slot)
{
	s_vehicle_collect_slot *state = (s_vehicle_collect_slot *)slot;
	bool result = true;

	if (!state->is_initialized)
	{
		state->can_change_target = true;
		state->unknown0c = 0.0f;
		state->ally_index = actor_find_nearest_ally_afoot(actor_index, NONE);
		state->unknown16 = true;
		state->is_initialized = true;
		result = state->ally_index != NONE;
	}
	state->has_started_approach = false;
	return result;
}

// Drives to the chosen ally. If setting the goal fails and the actor may switch targets, it
// picks the nearest other ally on foot. A missing sector fails the move without a retry.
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
			result = actor_set_point_goal(actor_index, &other->path_location.point, other->path_location.sector_index, NONE, false);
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

// Makes the actor look along its path while it moves.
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

// Priority 3 when the target has a perception priority of 2 or more.
// @retail 0x1bca60
short __stdcall actor_behavior_vehicle_combat_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = 0;

	if (actor->prop_ref_index != NONE && prop_node_get(actor->prop_ref_index)->perception_priority >= k_vehicle_combat_perception)
		result = k_vehicle_behavior_priority;
	return result;
}

// On arrival, adds the actor's position to its recent ones.
// @retail 0x1bcc10
void __stdcall actor_behavior_vehicle_combat_tick(long actor_index, s_slot *slot)
{
	bool has_arrived = actor_get(actor_index)->route_status == k_route_arrived;
	s_actor_view *actor = actor_get(actor_index);

	if (has_arrived)
		actor_remember_firing_position(actor_index, actor->claimed_firing_position, false);
}

// Chooses a combat position for the driver. Records the claimed position as recent if the actor
// has no path to follow or has less than twice the arrival radius left to travel. Otherwise the
// request includes the current claim. A position the driver cannot adopt also goes into the history.
// @retail 0x1bcab0
bool __stdcall actor_behavior_vehicle_combat_move(long actor_index, s_slot *slot)
{
	bool result = true;
	s_actor_view *actor = actor_get(actor_index);
	if (actor->can_update_path)
	{
		s_firing_position_request request;
		memset(&request, 0, sizeof(request));
		request.type = _firing_position_search_combat;
		if (actor->steering_mode == _steering_mode_forward_flight || actor->steering_mode == _steering_mode_arc)
			request.prefers_forward_positions = true;
		if (!REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none) &&
			(!actor_is_following_path(actor_index) || actor_get_remaining_path_length(actor_index) < actor_get_arrival_radius(actor_index) * k_combat_approach_radii))
		{
			actor_remember_firing_position(actor_index, actor->claimed_firing_position, false);
		}
		else
		{
			request.has_preferred_position = true;
			request.preferred_reference = actor->claimed_firing_position;
		}
		byte *scratch = ai_scratch_buffer_get();
		long owner_index;
		bool has_search_path;
		s_reference reference = firing_position_search_with_fallback((s_firing_position_search *)&request, actor_index, NULL, &owner_index, scratch, &has_search_path);
		if (REFERENCE_EQUAL(reference, g_firing_position_none))
		{
			result = false;
		}
		else
		{
			s_reference found = reference;
			reference = actor_adopt_firing_position(actor_index, found, owner_index, scratch, has_search_path, true);
			if (REFERENCE_EQUAL(reference, g_firing_position_none))
				actor_remember_firing_position(actor_index, found, false);
		}
		if (!result)
			actor_get(actor_index)->can_update_path = false;
		ai_scratch_buffer_release(scratch);
	}
	return result;
}

// Aims at the target, allows fire and lets the vehicle pass through its goal without stopping.
// @retail 0x1bcc50
void __stdcall actor_behavior_vehicle_combat_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	actor->aiming_mode = _actor_aim_while_moving;
	actor->aiming_direction_type = _actor_direction_target;
	actor->can_pass_through = true;
	actor->wants_to_fire = true;
}

// Alert states 1 to 9, riding along.
long g_actor_behavior_vehicle_exit_trigger_mask = k_alert_passenger_mask;

s_slot_handler_0 g_actor_behavior_vehicle_exit =
{
	_behavior_vehicle_exit, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_vehicle_exit_trigger
};
static c_slot_mask_initializer actor_vehicle_exit_initialize_mask(g_actor_behavior_vehicle_exit.mask, g_actor_behavior_vehicle_exit_trigger_mask);

// Alert states 1 to 9, driving or riding along.
long g_actor_behavior_vehicle_escape_trigger_mask = k_alert_driver_or_passenger_mask;

s_slot_handler_0 g_actor_behavior_vehicle_escape =
{
	_behavior_vehicle_escape, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_vehicle_escape_trigger
};
static c_slot_mask_initializer actor_vehicle_escape_initialize_mask(g_actor_behavior_vehicle_escape.mask, g_actor_behavior_vehicle_escape_trigger_mask);

s_slot_handler_2 g_actor_behavior_vehicle_halt =
{
	{
		_behavior_vehicle_halt, _slot_with_callbacks, k_any_alert_driver_mask, k_initial_decision_stamp, 0,
		actor_behavior_vehicle_halt_priority, actor_behavior_vehicle_halt_evaluate, actor_behavior_vehicle_halt_start, slot_proc_nothing, NONE, {0},
		0, actor_behavior_release_prop, 0, 0, 0, 0, 0
	},
	(t_slot_proc)slot_start_true, 0, slot_proc_nothing
};

s_slot_handler_2 g_actor_behavior_vehicle_collect =
{
	{
		_behavior_vehicle_collect, _slot_with_callbacks, k_any_alert_driver_mask, k_initial_decision_stamp, 0,
		actor_behavior_vehicle_collect_priority, (t_slot_evaluate)actor_behavior_vehicle_collect_evaluate, actor_behavior_vehicle_collect_start, 0, NONE, {0},
		actor_behavior_clear_matching_slot_index, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_vehicle_collect_move, 0, actor_behavior_vehicle_collect_control
};

// Alert states 7 to 9, driving.
long g_actor_behavior_vehicle_combat_mask = k_combat_driver_mask;

s_slot_handler_2 g_actor_behavior_vehicle_combat =
{
	{
		_behavior_vehicle_combat, _slot_with_callbacks, 0, k_initial_decision_stamp, 0,
		actor_behavior_vehicle_combat_priority, actor_behavior_evaluate_continue, 0, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_vehicle_combat_move, actor_behavior_vehicle_combat_tick, actor_behavior_vehicle_combat_control
};
static c_slot_mask_initializer actor_vehicle_combat_initialize_mask(g_actor_behavior_vehicle_combat.head.mask, g_actor_behavior_vehicle_combat_mask);

// Passengers wait for the driver to leave and the exit delay to expire. A friendly player's driver seat
// reservation or attention from the actor blocks exit. A friendly player within 2.5 units keeps
// at least three seconds on the timer. Fixed gunners skip these driver and player checks.
// @retail 0x1bbf40
short __stdcall actor_behavior_vehicle_exit_trigger(long actor_index, s_slot *slot)
{
	bool allow_exit = false;
	s_actor_view *actor = actor_get(actor_index);
	if (actor->first_command_script_index == NONE && actor->vehicle_index != NONE && !actor->is_in_boarding_seat)
	{
		s_vehicle_tag_definition *vehicle =
			(s_vehicle_tag_definition *)g_tag_instances[object_get(actor->vehicle_index)->tag_index & 0xffff].bytes;
		bool fixed_gunner;
		if (vehicle->type == k_vehicle_type_without_driver_controls && actor->is_gunner)
			fixed_gunner = true;
		else
		{
			fixed_gunner = false;
			// Passengers wait for the driver, including a player reserving the seat.
			if (vehicle_get_steering_unit(actor->vehicle_index) != NONE)
				goto done;
			long seat_object = NONE;
			short seat = vehicle_find_driver_seat(actor->vehicle_index, &seat_object);
			allow_exit = true;
			if (!team_is_enemy(actor->team, k_ai_player_team))
			{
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
						if (player->unit_index == seat_object && player->reserved_seat_index == seat &&
							player->seat_reservation_ticks > 0)
							goto done;
						if (actor->attention_player_index == player_index)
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
						real x = unit_point.x - vehicle_point.x;
						real y = unit_point.y - vehicle_point.y;
						real z = unit_point.z - vehicle_point.z;
						if (x * x + y * y + z * z < k_player_proximity_squared)
						{
							short minimum_ticks = (short)real_to_long((real)g_game_time_globals->ticks_per_second * k_nearby_player_delay_seconds);
							if (actor->vehicle_exit_delay_ticks < minimum_ticks)
								actor->vehicle_exit_delay_ticks = minimum_ticks;
							goto done;
						}
					}
				}
			}
			/* This empty statement is here to match the original's code. */
			do {} while (false);
		}
		// At alert state 3 or higher, gunners keep at least ten seconds on the exit timer.
		if (actor->is_gunner)
		{
			if (actor->alert_state >= k_alert_fast_notice)
			{
				short minimum_ticks = (short)real_to_long((real)g_game_time_globals->ticks_per_second * k_alert_gunner_delay_seconds);
				if (actor->vehicle_exit_delay_ticks < minimum_ticks)
					actor->vehicle_exit_delay_ticks = minimum_ticks;
				allow_exit = false;
			}
			else
				allow_exit = true;
		}
		// A fixed gunner can leave immediately if the gun cannot face a current or just-lost target.
		if (fixed_gunner && actor->prop_ref_index != NONE)
		{
			s_prop_node_view *prop = prop_node_get(actor->prop_ref_index);
			if (prop->state >= _prop_perceived && prop->state <= _prop_just_lost && !vehicle_gun_can_face_prop(actor->vehicle_index, actor->prop_ref_index))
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
