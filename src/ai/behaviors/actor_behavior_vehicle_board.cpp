// @flags /O2 /arch:SSE /Gr
/* An actor boards a vehicle to attack a rider (_behavior_boarding_vehicle, 0x50).
   Start at actor_behavior_vehicle_board_priority to see when it tries. The start callback chooses
   a boarding seat and the move callback handles the approach and the attack aboard.
   actor_behavior_vehicle_board_control in actor_behavior.cpp aims the actor during the approach.
   A prop reference records what the actor knows about the rider. s_prop_node_view and s_prop_ref
   are two views of this record. The code casts to s_prop_ref for the tracking lookup. */

#include "object_kinds.h"
#include "unit_request_dispatch.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "layout_checks.h"
#include "actor_datum.h"
#include "actor_behavior.h"
#include "props.h"
#include "actor_threat_assessment.h"
#include "object_tag_definitions.h"
#include "real_math_types.h"
#include "units.h"
#include "actor_path_movement.h"
#include "unit_requests.h"
#include "actor_behavior_vehicle_board.h"
#include "character_tag_accessors.h"
#include "unit_animation_layers.h"
#include "actor_unit_management.h"
#include "vehicle_boarding_seats.h"
#include "actor_behavior_deploy_weapon.h"
#include "actor_behavior_vehicle_enter.h"
#include "vehicle_approach.h"
#include "actor_movement_goals.h"

enum
{
	k_vehicle_board_states = 0x1ff0, // Alert states 4 through 9 on foot or in a vehicle.
	k_vertical_boarding_flag = 1
};

#define k_boarding_abort_speed_scale 1.2f
#define k_boarding_aim_distance 1.5f

struct s_character_boarding_settings
{
	byte flags;
	byte unknown01[3];
	real boarding_start_distance;
	real boarding_abort_distance;
	real maximum_boarding_speed;
};

CHECK_OFFSET(s_character_boarding_settings, maximum_boarding_speed, 0xc);

bool __stdcall actor_behavior_vehicle_board_start(long actor_index, s_slot *slot);
bool __stdcall actor_behavior_vehicle_board_move(long actor_index, s_slot *slot);

// Returns the unit definition that lists the boarding seats.
inline s_unit_definition *vehicle_board_unit_tag_get(s_slot_object_view *unit)
{
	return (s_unit_definition *)g_tag_instances[unit->tag_index & k_tag_index_mask].bytes;
}

// Returns the actor's tracking view of the target, including its threat level, or null without a record.
// The null test uses the tracking record's address because its view starts 0x70 bytes into the record.
inline s_prop_tracking_view *vehicle_board_prop_view_get(long tracking_index)
{
	s_prop_tracking_view *view = NULL;

	if (tracking_index != NONE)
	{
		// Keep the signed stride in this lookup. tracking_get uses unsigned arithmetic.
		s_prop_tracking *tracking = (s_prop_tracking *)(g_prop_trackings->data +
			(tracking_index & k_record_pool_index_mask) * (long)sizeof(s_prop_tracking));

		if (tracking)
			view = &tracking->view;
	}
	return view;
}

// Gives boarding high priority when the target rides in a vehicle slow enough to board and a boarding seat
// is available. Only actors able to shoot check the distance to the target before starting to board.
// @retail 0x1bf990
short __stdcall actor_behavior_vehicle_board_priority(long actor_index)
{
	short result = k_actor_priority_none;
	s_actor_view *actor = actor_get(actor_index);

	if (!actor->avoids_vehicles && actor->current_target_prop_ref_index != NONE && actor->vehicle_index == NONE && actor->unit_index != NONE)
	{
		s_character_boarding_settings *character =
			(s_character_boarding_settings *)character_vehicle_settings_get(actor->character_index);

		if (character)
		{
			s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);

			if (node->state >= _prop_perceived && node->state <= _prop_just_lost &&
				(!actor_can_fire(actor_index) || character->boarding_start_distance > node->distance))
			{
				s_prop_observation_view *state = prop_node_observation(node);

				if (prop_view_get_from_ref((s_prop_ref *)node) && state->vehicle_index != NONE)
				{
					s_slot_object_view *vehicle = object_get(state->vehicle_index);

					if (length_sq3f(&vehicle->velocity) < character->maximum_boarding_speed * character->maximum_boarding_speed)
					{
						s_slot_object_view *rider = object_get(node->object_index);

						if (rider->parent_index != NONE &&
							vehicle_has_boarding_seat(actor_index, rider->seat_index, rider->parent_index))
							result = k_actor_priority_high;
					}
				}
			}
		}
	}
	return result;
}

// Leave the boarding seat unless the boarding animation is playing. Force an exit if the normal request fails.
// @retail 0x1bfc30
void __stdcall actor_behavior_vehicle_board_stop(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_object_view *unit = object_get(actor->unit_index);

	if (unit->parent_index != NONE && unit->seat_index != NONE)
	{
		s_unit_definition *tag = vehicle_board_unit_tag_get(object_get(unit->parent_index));

		if (TEST_FIELD_BIT(((s_unit_seat_definition *)tag->unit.seats.address)[unit->seat_index].flags.is_boarding_seat))
		{
			long animation_mode;
			long animation_action = NONE;

			unit_animation_get_current_names(actor->unit_index, &animation_mode, &animation_action);
			if (animation_action != _animation_board && !unit_request_by_type(actor->unit_index, _unit_request_vehicle_exit))
				unit_request_by_type(actor->unit_index, _unit_request_vehicle_exit_immediate);
		}
	}
}

// Decides whether to continue the approach or the attack from the boarding seat.
// The actor must still target the same rider and perceive it, have just lost it or regard it
// as a recent threat. On approach the abort speed is higher than the speed allowed at the start.
// Once aboard, the actor waits for entry to finish before it attacks.
PRIVATE __forceinline word actor_behavior_vehicle_board_status(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	s_actor_view *actor = actor_get(actor_index);
	s_vehicle_board_slot_state *state = (s_vehicle_board_slot_state *)slot;
	short result = g_actor_behavior_result_none;

	if (actor->current_target_prop_ref_index == state->boarding.prop_ref_index && state->boarding.vehicle_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);
		s_prop_tracking_view *view = vehicle_board_prop_view_get(node->tracking_index);

		if ((node->state >= _prop_perceived && node->state <= _prop_just_lost) ||
			(view && view->threat_level >= _threat_recently_seen))
		{
			s_slot_object_view *unit;
			s_slot_object_view *target;
			bool target_still_seated;

			result = g_actor_behavior_result_continue;
			unit = object_get(actor->unit_index);
			target = object_get(node->object_index);
			target_still_seated = target->parent_index == state->boarding.vehicle_index &&
				target->seat_index == state->boarding.target_seat_index;

			// On foot, abandon the route if the rider leaves or the vehicle gets away.
			if (actor->vehicle_index == NONE)
			{
				state->boarding.entry_complete = false;
				if (target_still_seated)
				{
					s_character_boarding_settings *character =
						(s_character_boarding_settings *)character_vehicle_settings_get(actor->character_index);

					if (character && (!actor_can_fire(actor_index) || !(node->distance > character->boarding_abort_distance)))
					{
						s_prop_observation_view *prop_sighting = prop_node_observation(node);

						if (prop_view_get_from_ref((s_prop_ref *)node) && prop_sighting->vehicle_index != NONE)
						{
							s_slot_object_view *vehicle = object_get(prop_sighting->vehicle_index);
							real speed = character->maximum_boarding_speed * k_boarding_abort_speed_scale;

							if (!(length_sq3f(&vehicle->velocity) > speed * speed))
								return result;
						}
					}
				}
				actor_reset_movement_goal(actor_index);
				result = g_actor_behavior_result_none;
			}
			else if (unit->parent_index == state->boarding.vehicle_index && unit->seat_index == state->boarding.boarding_seat_index)
			{
				// Wait for entry to finish before attacking from the boarding seat.
				if (state->boarding.entry_complete)
				{
					if (!target_still_seated && state->boarding.requested_boarding_action)
						result = g_actor_behavior_result_none;
				}
				else
				{
					long animation_mode;
					long animation_action;

					if (unit_animation_get_current_names(actor->unit_index, &animation_mode, &animation_action))
					{
						if (animation_action != _animation_enter)
							state->boarding.entry_complete = true;
					}
					else
					{
						result = g_actor_behavior_result_none;
					}
				}
			}
			else
			{
				result = g_actor_behavior_result_none;
			}
		}
	}
	return result;
}

// Returns the boarding decision as the signed result expected by the handler.
// The status check ignores the low byte of the proposed slot's address.
// @retail 0x1bfd00
short __stdcall actor_behavior_vehicle_board_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	return (short)actor_behavior_vehicle_board_status(actor_index, slot, candidate_slot_byte);
}

// The states in which an actor may board. The initializer after the handler copies them into its mask at startup.
long g_actor_behavior_vehicle_board_mask = k_vehicle_board_states;

s_slot_action_handler g_actor_behavior_vehicle_board =
{
	{
		_behavior_boarding_vehicle, _slot_action, 0, k_initial_decision_stamp, 0,
		actor_behavior_vehicle_board_priority, actor_behavior_vehicle_board_evaluate,
			actor_behavior_vehicle_board_start, actor_behavior_vehicle_board_stop, NONE, {0},
		0, actor_behavior_release_prop, actor_behavior_clear_matching_slot_index, 0, 0, 0, 0
	},
	actor_behavior_vehicle_board_move, 0, actor_behavior_vehicle_board_control
};
static c_slot_mask_initializer actor_vehicle_board_initialize_mask(g_actor_behavior_vehicle_board.head.mask,
	g_actor_behavior_vehicle_board_mask);

// Returns true if the actor finds a boarding seat and saves the rider, vehicle and both seats.
// The boarding seat must target the rider's seat or have no designated target.
// The move callback handles entry.
// @retail 0x1bfb10
bool __stdcall actor_behavior_vehicle_board_start(long actor_index, s_slot *slot)
{
	bool result = false;
	s_vehicle_board_slot_state *state = (s_vehicle_board_slot_state *)slot_state_get(slot);
	s_actor_view *actor = actor_get(actor_index);
	s_slot_object_view *rider = object_get(prop_node_get(actor->current_target_prop_ref_index)->object_index);
	long vehicle_index = rider->parent_index;
	if (object_header_get(vehicle_index)->type == _object_kind_vehicle)
	{
		s_character_movement_view *movement =
			(s_character_movement_view *)character_movement_settings_get(actor->character_index);
		s_character_boarding_settings *boarding =
			(s_character_boarding_settings *)character_vehicle_settings_get(actor->character_index);
		bool vertical = (boarding->flags & k_vertical_boarding_flag) &&
			(actor->is_flying || (movement && (movement->flags & k_movement_flight_flag)));
		short seat = vehicle_choose_boarding_seat(actor_index, vehicle_index, rider->seat_index, vertical);
		if (seat != NONE)
		{
			state->boarding.prop_ref_index = actor->current_target_prop_ref_index;
			state->boarding.vehicle_index = rider->parent_index;
			state->boarding.target_seat_index = rider->seat_index;
			state->boarding.boarding_seat_index = seat;
			state->boarding.entry_complete = false;
			state->boarding.requested_boarding_action = false;
			state->boarding.has_aim_direction = false;
			state->boarding.approach_vertically = vertical;
			result = true;
		}
	}
	return result;
}

// Handles the approach, entry and attack, and returns true while boarding can continue.
// Once idle in the boarding seat, the actor requests the boarding action once. During this action the unit
// tries to eject the rider and can take the rider's seat (unit_action_vehicle_board in unit_actions.cpp).
// Even a refused request counts as the attempt. On each later call while idle,
// the actor requests a strike if the rider is still there.
// @retail 0x1bff80
bool __stdcall actor_behavior_vehicle_board_move(long actor_index, s_slot *slot)
{
	// The original compiler keeps the return value on the stack across the requests. Returning false rules out
	// boarding for the rest of this decision.
	volatile bool result = true;
	s_actor_view *actor = actor_get(actor_index);
	long own_unit_index = actor->unit_index;
	s_slot_object_view *unit = object_get(own_unit_index);
	s_boarding_state *state = &((s_vehicle_board_slot_state *)slot)->boarding;
	s_slot_object_view *target = object_get(prop_node_get(actor->current_target_prop_ref_index)->object_index);

	// Aboard, request the boarding action once and strike on later calls.
	// Even a refused boarding request counts as the one attempt.
	if (state->entry_complete)
	{
		if (unit->parent_index == state->vehicle_index &&
			unit->seat_index == state->boarding_seat_index)
		{
			bool is_target_seated = target->parent_index == state->vehicle_index &&
				target->seat_index == state->target_seat_index;
			long animation_mode;
			long animation_action;
			if (unit_animation_get_current_names(own_unit_index, &animation_mode, &animation_action))
			{
				if (animation_action != _animation_idle)
					return result;
				if (!state->requested_boarding_action)
				{
					unit_request_by_type(own_unit_index, _unit_request_vehicle_board);
					state->requested_boarding_action = true;
					return result;
				}
				if (!is_target_seated)
					return result;
				s_unit_request strike_request;
				strike_request.type = _unit_request_melee;
				strike_request.melee_animation.animation_variant = _actor_strike_normal;
				strike_request.melee_animation.has_melee_facing = false;
				if (unit_request_dispatch(own_unit_index, &strike_request))
					return result;
			}
			result = false;
		}
	}
	else if (actor->vehicle_index == NONE)
	{
		// Enter only when close enough and facing the seat.
		s_seat_approach_result approach;
		if (actor_score_seat_approach(actor_index, state->vehicle_index, state->boarding_seat_index,
			false, true, state->approach_vertically, &approach))
		{
			if (approach.close && approach.facing)
			{
				s_unit_request entry_request;
				entry_request.type = _unit_request_vehicle_entry;
				entry_request.vehicle_entry.object_index = state->vehicle_index;
				entry_request.vehicle_entry.seat_index = state->boarding_seat_index;
				entry_request.vehicle_entry.skips_entry_animation = false;
				entry_request.vehicle_entry.forces_seat_entry = false;
				if (!unit_request_dispatch(actor->unit_index, &entry_request))
					result = false;
			}
			else
			{
				// A detour goes beside or above the vehicle. Only the final goal names the vehicle as its target.
				// Failed path searches can change which saved links the next search avoids. A failure at zero
				// jumps straight to the last mask, which excludes no links and ends retries if the actor cannot
				// set a goal. A flying actor gives up on the first failure.
				if (actor->can_update_path)
				{
					bool is_detour;
					s_path_node_position destination;
					long sector_index;
					bool has_approach_goal = vehicle_find_approach_point(actor_index, state->vehicle_index, &approach.point,
						&destination, &sector_index, state->approach_vertically, &is_detour);
					if (has_approach_goal)
					{
						if (state->approach_vertically)
							has_approach_goal = actor_set_direct_point_goal(actor_index, &destination, is_detour ? NONE :
								state->vehicle_index, false);
						else
							has_approach_goal = actor_set_point_goal(actor_index, &destination, sector_index, is_detour ? NONE :
								state->vehicle_index, false);
					}
					if (!has_approach_goal && (actor->is_flying || actor->path_exclusion_mask >= k_last_path_exclusion_mask))
						result = false;
				}

				// The control callback uses the entry direction within horizontal aiming range.
				real x_offset = approach.point.x - actor->position.x;
				real y_offset = approach.point.y - actor->position.y;
				real distance_squared = x_offset * x_offset;
				distance_squared += y_offset * y_offset;
				if ((real)sqrt(distance_squared) < k_boarding_aim_distance)
				{
					state->has_aim_direction = true;
					state->aim_direction = approach.direction.xyz;
				}
				else
					state->has_aim_direction = false;
			}
		}
	}
	return result;
}
