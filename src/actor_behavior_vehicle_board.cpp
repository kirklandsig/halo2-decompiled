// @flags /O2 /arch:SSE /Gr
/* Boarding the vehicle of a target to attack it (behavior 0x50): when to try it, the choice of a boarding
   seat, the way there, and what the actor does once aboard. */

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
	k_vertical_boarding_flag = 1,
	k_path_exclusion_mask_maximum = 0x20
};

#define k_boarding_abort_speed_scale 1.2f
#define k_boarding_aim_distance 1.5f

// Movement reads local_variables directly. The other callbacks use s_vehicle_board_slot_state.
struct s_boarding_state
{
	long prop_ref_index;
	long vehicle_index;
	short target_seat_index;
	short boarding_seat_index;
	bool entry_complete;
	bool requested_target_seat;
	bool can_approach_vertically;
	bool has_aim_direction;
	point3f aim_direction;
	byte unknown1c[sizeof(s_slot) - sizeof(s_slot_header) - 0x1c];
};

CHECK_SIZE(s_boarding_state, sizeof(s_slot) - sizeof(s_slot_header));
CHECK_OFFSET(s_boarding_state, aim_direction, 0x10);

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

inline s_unit_definition *vehicle_board_unit_tag_get(s_slot_object_view *unit)
{
	return (s_unit_definition *)g_tag_instances[unit->tag_index & 0xffff].bytes;
}

// The null test uses the tracking record's address because its view starts 0x70 bytes into the record.
inline s_prop_view_fields *vehicle_board_prop_view_get(long tracking_index)
{
	s_prop_view_fields *view = NULL;

	if (tracking_index != NONE)
	{
		byte *tracking = g_prop_trackings->data + (tracking_index & 0xffff) * (long)sizeof(s_prop_tracking);

		if (tracking)
			view = (s_prop_view_fields *)(tracking + (long)offsetof(s_prop_tracking, view));
	}
	return view;
}

// Check the rider, speed and boarding seat. Only actors able to shoot limit
// how far they will travel to start boarding.
// @retail 0x1bf990
short __stdcall actor_behavior_vehicle_board_priority(long actor_index)
{
	short result = k_actor_priority_none;
	s_actor_view *actor = actor_get(actor_index);

	if (!actor->avoids_vehicles && actor->prop_ref_index != NONE && actor->vehicle_index == NONE && actor->unit_index != NONE)
	{
		s_character_boarding_settings *character =
			(s_character_boarding_settings *)character_vehicle_settings_get(actor->character_index);

		if (character)
		{
			s_prop_node_view *node = prop_node_get(actor->prop_ref_index);

			if (node->state >= _prop_perceived && node->state <= _prop_just_lost &&
				(!actor_can_fire(actor_index) || character->boarding_start_distance > node->distance))
			{
				s_prop_state_view *state = prop_node_state(node);

				if (prop_view_get_from_node((s_prop_node *)node) && state->vehicle_index != NONE)
				{
					s_slot_object_view *object = object_get(state->vehicle_index);

					if (length_sq3f(&object->velocity) < character->maximum_boarding_speed * character->maximum_boarding_speed)
					{
						s_slot_object_view *unit = object_get(node->object_index);

						if (unit->parent_index != NONE && vehicle_has_boarding_seat(actor_index, unit->seat_index,
							unit->parent_index))
							result = k_actor_priority_high;
					}
				}
			}
		}
	}
	return result;
}

// Leave the boarding seat unless changing seats. Force an exit if the normal request fails.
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

// The actor keeps pursuing the same rider while the target is perceived, just lost, or a recent threat.
// On approach the abort speed is higher than the speed allowed at the start.
PRIVATE __forceinline word actor_behavior_vehicle_board_status(long actor_index, s_slot *slot, bool active)
{
	s_actor_view *actor = actor_get(actor_index);
	s_vehicle_board_slot_state *state = (s_vehicle_board_slot_state *)slot;
	short result = g_actor_behavior_result_none;

	if (actor->prop_ref_index == state->prop_ref_index && state->vehicle_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_ref_index);
		s_prop_view_fields *view = vehicle_board_prop_view_get(node->view_index);

		if ((node->state >= _prop_perceived && node->state <= _prop_just_lost) ||
			(view && view->threat_level >= _threat_recently_seen))
		{
			s_slot_object_view *unit;
			s_slot_object_view *target;
			bool target_still_seated;

			result = g_actor_behavior_result_continue;
			unit = object_get(actor->unit_index);
			target = object_get(node->object_index);
			target_still_seated = target->parent_index == state->vehicle_index &&
				target->seat_index == state->target_seat_index;

			// On foot, abandon the route if the rider leaves or the vehicle gets away.
			if (actor->vehicle_index == NONE)
			{
				state->entry_complete = false;
				if (target_still_seated)
				{
					s_character_boarding_settings *character =
						(s_character_boarding_settings *)character_vehicle_settings_get(actor->character_index);

					if (character && (!actor_can_fire(actor_index) || !(node->distance > character->boarding_abort_distance)))
					{
						s_prop_state_view *prop_state = prop_node_state(node);

						if (prop_view_get_from_node((s_prop_node *)node) && prop_state->vehicle_index != NONE)
						{
							s_slot_object_view *object = object_get(prop_state->vehicle_index);
							real speed = character->maximum_boarding_speed * k_boarding_abort_speed_scale;

							if (!(length_sq3f(&object->velocity) > speed * speed))
								return result;
						}
					}
				}
				actor_reset_movement_goal(actor_index);
				result = g_actor_behavior_result_none;
			}
			else if (unit->parent_index == state->vehicle_index && unit->seat_index == state->boarding_seat_index)
			{
				// Wait for entry to finish before attacking from the boarding seat.
				if (state->entry_complete)
				{
					if (!target_still_seated && state->requested_target_seat)
						result = g_actor_behavior_result_none;
				}
				else
				{
					long animation_mode;
					long animation_action;

					if (unit_animation_get_current_names(actor->unit_index, &animation_mode, &animation_action))
					{
						if (animation_action != _animation_enter)
							state->entry_complete = true;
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

// @retail 0x1bfd00
short __stdcall actor_behavior_vehicle_board_evaluate(long actor_index, s_slot *slot, bool active)
{
	return (short)actor_behavior_vehicle_board_status(actor_index, slot, active);
}

long g_actor_behavior_vehicle_board_mask = k_vehicle_board_states;

s_slot_handler_2 g_actor_behavior_vehicle_board =
{
	{
		_behavior_take_vehicle, _slot_with_callbacks, 0, k_initial_decision_stamp, 0,
		actor_behavior_vehicle_board_priority, actor_behavior_vehicle_board_evaluate,
			actor_behavior_vehicle_board_start, actor_behavior_vehicle_board_stop, NONE, {0},
		0, actor_behavior_release_prop, actor_behavior_clear_matching_slot_index, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_vehicle_board_move, 0, actor_behavior_vehicle_board_control
};
static c_slot_mask_initializer actor_vehicle_board_initialize_mask(g_actor_behavior_vehicle_board.head.mask,
	g_actor_behavior_vehicle_board_mask);

// Choose a boarding seat that targets the rider's seat or has no designated target.
// @retail 0x1bfb10
bool __stdcall actor_behavior_vehicle_board_start(long actor_index, s_slot *slot)
{
	bool result = false;
	s_vehicle_board_slot_state *state = (s_vehicle_board_slot_state *)slot_state_get(slot);
	s_actor_view *actor = actor_get(actor_index);
	s_slot_object_view *unit = object_get(prop_node_get(actor->prop_ref_index)->object_index);
	long vehicle_index = unit->parent_index;
	if (object_header_get(vehicle_index)->type == _object_kind_vehicle)
	{
		s_character_movement_view *movement =
			(s_character_movement_view *)character_movement_settings_get(actor->character_index);
		s_character_boarding_settings *boarding =
			(s_character_boarding_settings *)character_vehicle_settings_get(actor->character_index);
		bool vertical = (boarding->flags & k_vertical_boarding_flag) &&
			(actor->is_flying || (movement && (movement->flags & k_movement_flight_flag)));
		short seat = vehicle_choose_boarding_seat(actor_index, vehicle_index, unit->seat_index, vertical);
		if (seat != NONE)
		{
			state->prop_ref_index = actor->prop_ref_index;
			state->vehicle_index = unit->parent_index;
			state->target_seat_index = unit->seat_index;
			state->boarding_seat_index = seat;
			state->entry_complete = false;
			state->requested_target_seat = false;
			state->has_aim_direction = false;
			state->can_approach_vertically = vertical;
			result = true;
		}
	}
	return result;
}

// actor_score_seat_approach writes the entry point, direction and approach tests.
struct s_seat_approach_result
{
	point3f point;
	vector3f direction;
	real score;
	bool close;
	bool facing;
	bool approaching;
};
CHECK_SIZE(s_seat_approach_result, 0x20);

// Approach and enter the boarding seat. Once idle, request the target seat once,
// then strike on subsequent returns to idle if the rider is still there.
// @retail 0x1bff80
bool __stdcall actor_behavior_vehicle_board_move(long actor_index, s_slot *slot)
{
	// The original compiler keeps the return value on the stack across the requests. Returning false rules out
	// boarding for the rest of this decision.
	volatile bool result = true;
	s_actor_view *actor = actor_get(actor_index);
	long own_unit_index = actor->unit_index;
	s_slot_object_view *unit = object_get(own_unit_index);
	s_boarding_state *state = (s_boarding_state *)slot->local_variables;
	s_slot_object_view *target = object_get(prop_node_get(actor->prop_ref_index)->object_index);

	// Even a rejected transfer counts as the one attempt. The next idle action can be a strike.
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
				if (!state->requested_target_seat)
				{
					unit_request_by_type(own_unit_index, _unit_request_vehicle_board);
					state->requested_target_seat = true;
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
			false, true, state->can_approach_vertically, &approach))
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
				if (actor->can_update_path)
				{
					bool is_detour;
					s_path_node_position destination;
					long sector_index;
					bool has_path = vehicle_find_approach_point(actor_index, state->vehicle_index, &approach.point,
						&destination, &sector_index, state->can_approach_vertically, &is_detour);
					if (has_path)
					{
						if (state->can_approach_vertically)
							has_path = actor_set_direct_point_goal(actor_index, &destination, is_detour ? NONE :
								state->vehicle_index, false);
						else
							has_path = actor_set_point_goal(actor_index, &destination, sector_index, is_detour ? NONE :
								state->vehicle_index, false);
					}
					if (!has_path && (actor->is_flying || actor->path_exclusion_mask >= k_path_exclusion_mask_maximum))
						result = false;
				}

				// Save the entry direction for the control callback once within horizontal aiming range.
				real x_offset = approach.point.x - actor->position.x;
				real y_offset = approach.point.y - actor->position.y;
				real distance_squared = x_offset * x_offset;
				distance_squared += y_offset * y_offset;
				if ((real)sqrt(distance_squared) < k_boarding_aim_distance)
				{
					state->has_aim_direction = true;
					state->aim_direction = *(point3f *)&approach.direction;
				}
				else
					state->has_aim_direction = false;
			}
		}
	}
	return result;
}
