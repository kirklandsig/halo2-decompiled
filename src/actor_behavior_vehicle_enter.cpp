// @flags /O2 /arch:SSE /Gr
// Actors choose a vehicle, reserve seats together and approach their entry points.
// The driver can bring the vehicle and its riders into the same squad.

#include "object_kinds.h"
#include "unit_request_dispatch.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "squads.h"
#include "actor_datum.h"
#include "actor_behavior.h"
#include "props.h"
#include "ai_team_sides.h"
#include "player_datum.h"
#include "unit_requests.h"
#include "unit_record.h"
#include "slot_handler.h"
#include "ai_joint_behaviors.h"
#include "vector_magnitudes.h"
#include "units.h"
#include "ai_clumps.h"
#include "actor_shared_records.h"
#include "actor_path_settings.h"
#include <string.h>
#include "object_surface_lighting.h"
#include <float.h>

#include "actor_behavior_vehicle_enter.h"
#include "x87_round.h"
#include "path.h"
#include "actor_behavior_patrol.h"
#include "character_tag_accessors.h"
#include "unit_object_type.h"
#include "actor_behavior_squad_area.h"
#include "simulation_entity_create.h"
#include "render_light_setup.h"
#include "vector_angle_and_perpendicular.h"
#include "vehicle_overturn_test.h"
#include "actor_props.h"
#include "actor_behavior_command_script.h"
#include "object_queries.h"
#include "ai_clump_iterators.h"
#include "ai_path_locations.h"
#include "ai.h"
#include "view_projection_and_weather.h"
#include "actor_threat_assessment.h"
#include "actor_unit_management.h"
#include "vehicles.h"
#include "actor_path_movement.h"
#include "squad_management.h"
#include "vehicle_approach.h"
#include "actor_path_planning.h"

enum
{
	_slot_trigger = 0,
	_slot_with_callbacks = 2,
	k_initial_decision_stamp = -2,
	// Handler masks use bits 0 to 9 for alertness, 10 for walking, 11 for driving and 12 for riding.
	k_any_alert_driver_mask = 0xbff,
	k_alert_driver_mask = 0xbfe,
	k_alert_on_foot_mask = 0x7fe,
	k_alert_on_foot_or_seated_mask = 0x1ffe,
	k_vehicle_seat_capacity = 0x40,
	k_seat_reservation_bits = 32,
	_vehicle_fixed_gun = 6,
	k_ignore_gun_yaw_flag = 1,
	k_actor_crouch_request_flag = 1,
	k_drive_alertness = 3,
	k_vehicle_discount_below_alertness = 6,
	k_vehicle_penalty_alertness = 8,
	k_vehicle_invitation_priority = 3,
	k_vehicle_invitation_threat_limit = 10,
	k_entry_path_failures = 5,
	k_forced_entry_path_failures = 50
};

enum
{
	_entry_near_seat_bit = 2,
	_entry_may_switch_bit = 3,
	_entry_scripted_bit = 6,
	k_entry_check_range_flag = 1,
	k_entry_hold_position_flag = 2,
	k_entry_near_seat_flag = 1 << _entry_near_seat_bit,
	k_entry_may_switch_flag = 1 << _entry_may_switch_bit,
	k_entry_has_vehicle_flag = 0x20,
	k_entry_scripted_flag = 1 << _entry_scripted_bit,
	k_flip_has_vehicle_flag = 1
};

enum
{
	_actor_aim_requested = 2,
	_actor_aim_while_moving = 3
};

enum
{
	_line_joint_member_seated = 0x39,
	_line_claim_driver_seat = 0x65,
	_line_entered_vehicle = 0x66,
	_line_claim_weapon_seat = 0x67,
	_line_claim_other_seat = 0x68
};

#define k_vehicle_entry_timeout_seconds 10.0f
#define k_vehicle_exit_delay_seconds 10.0f
#define k_vehicle_invitation_seconds 1.5f
#define k_seat_approach_seconds 1.0f

#define k_vehicle_minimum_body_vitality 0.1f
#define k_vehicle_join_speed_squared 0.25f
#define k_vehicle_minimum_up_z 0.5f
#define k_vehicle_search_score_limit 10.0f
#define k_own_squad_vehicle_weight 0.75f
#define k_other_squad_vehicle_weight 1.2f
#define k_fixed_gun_weight 1.5f
#define k_high_alert_vehicle_weight 1.5f
#define k_low_alert_vehicle_weight 0.75f
#define k_vehicle_attractor_radius 1.0f
#define k_vehicle_target_distance_fraction 0.5f
#define k_vehicle_search_path_limit 15.0f
#define k_vehicle_search_near_radius 13.0f
#define k_vehicle_search_far_radius 16.0f

#define k_player_vehicle_squad_range_scale 2.0f
#define k_player_vehicle_near_radius 10.0f
#define k_player_vehicle_far_radius 12.0f
#define k_vehicle_reentry_near_radius 20.0f
#define k_vehicle_reentry_far_radius 24.0f
#define k_invited_vehicle_near_radius 11.0f
#define k_invited_vehicle_far_radius 14.0f

#define k_steering_seat_bonus 50.0f
#define k_weapon_seat_bonus 200.0f
#define k_seat_distance_weight 10.0f
#define k_near_seat_path_length 1.0f
#define k_near_seat_distance_squared 1.0f

#define k_seat_close_distance 0.4f
#define k_seat_facing_cosine 0.6f
#define k_seat_approach_distance 1.1f

// The seat may belong to an attached unit. The far radius applies when joining,
// the near radius while walking to the seat.
struct s_seat_selection
{
	long object_index;
	short seat_index;
	byte flags;
	byte path_failure_count;
	short elapsed_ticks;
	byte unknown0a[2];
	real near_radius;
	real far_radius;
	short approach_ticks;
	byte unknown16[2];
	point3f entry_direction;
};
CHECK_OFFSET(s_seat_selection, approach_ticks, 0x14);
CHECK_OFFSET(s_seat_selection, entry_direction, 0x18);

struct s_vehicle_entry_slot
{
	s_joint_behavior_state joint;
	s_seat_selection selection;
};
CHECK_SIZE(s_vehicle_entry_slot, sizeof(s_slot));
CHECK_OFFSET(s_vehicle_entry_slot, selection, 0x1c);

// The flip behavior reads this part of its slot before choosing places around the vehicle.
struct s_vehicle_flip_request
{
	s_joint_behavior_state joint;
	word flags;
	byte unknown1e[2];
	long vehicle_index;
};
CHECK_OFFSET(s_vehicle_flip_request, flags, 0x1c);
CHECK_OFFSET(s_vehicle_flip_request, vehicle_index, 0x20);

/* Gives the behavior a vehicle, with no seat chosen yet. */
static inline void slot_vehicle_select(s_slot *slot, long vehicle_index, real near_radius, real far_radius)
{
	s_seat_selection *selection = &((s_vehicle_entry_slot *)slot)->selection;

	selection->near_radius = near_radius;
	selection->seat_index = NONE;
	selection->far_radius = far_radius;
	selection->object_index = vehicle_index;
	selection->flags |= k_entry_check_range_flag | k_entry_may_switch_flag | k_entry_has_vehicle_flag;
}

short __stdcall actor_behavior_vehicle_enter_evaluate(long actor_index, s_slot *slot, bool active);
long __stdcall actor_behavior_vehicle_enter_join(long actor_index, s_slot *slot);
void __stdcall actor_behavior_vehicle_enter_leave(long actor_index, s_slot *slot, s_slot_target_list *joint_data);
bool __stdcall actor_behavior_vehicle_enter_move(long actor_index, s_slot *slot, long joint_address);
short __stdcall actor_behavior_vehicle_enter_invite(long actor_index, long joint_index, long unused_behavior, long unused_request);

/* The flags of a vehicle's tag. */
struct s_vehicle_tag_flags
{
	dword unknown0 : 11;
	dword supports_ai_driving : 1;
	dword unknown12 : 6;
	dword is_excluded_from_search : 1;
	dword unknown19 : 13;
};

/* The part of a vehicle's tag used here. The movement class 6 is a fixed gun. */
struct s_vehicle_tag_view
{
	byte unknown000[0xbc];
	byte unit_flags;
	byte unknownbd[0x1c8 - 0xbd];
	long seat_count;
	s_unit_seat_definition *seats;
	byte unknown1d0[0x1ec - 0x1d0];
	s_vehicle_tag_flags flags;
	short movement_class;
};

/* The joint state as this behavior uses it. object_index is the vehicle. With reserves_last_seat, the last
   eligible seat is left to a member able to fire a powerful weapon. */
struct s_vehicle_entry_joint
{
	short salt;
	short state;
	byte unknown04[0x7c - 4];
	short participant_count;
	byte unknown7e[2];
	long object_index;
	bool suppresses_entry_callout;
	byte reserves_last_seat;
	bool is_scripted;
};

CHECK_OFFSET(s_vehicle_entry_joint, state, 2);
CHECK_OFFSET(s_vehicle_entry_joint, participant_count, 0x7c);
CHECK_OFFSET(s_vehicle_entry_joint, object_index, 0x80);
CHECK_OFFSET(s_vehicle_tag_view, flags, 0x1ec);

/* Gives back a seat that an actor reserved. */
inline void object_seat_unreserve(s_slot_object_view *object, long seat_index)
{
	if (seat_index >= 0 && seat_index < k_seat_reservation_bits)
		object->reserved_seats &= ~(1 << seat_index);
}

/* The outermost vehicle that carries the vehicle, or the vehicle itself. NONE if the object is not a
   vehicle. */
// @retail 0x1b8c80
long vehicle_get_outermost(long object_index)
{
	long result = NONE;

	while (object_index != NONE)
	{
		s_slot_object_view *object = object_get(object_index);

		if (object->type != _object_kind_vehicle)
			break;
		result = object_index;
		object_index = object->parent_index;
	}
	return result;
}

// Finds the first seat that can steer, among the seats of the outermost vehicle and of the units attached to
// it. Returns the index in the combined list and gives the owning object. Both are NONE on failure.
// @retail 0x1b8cc0
short vehicle_find_driver_seat(long object_index, long *seat_object_index)
{
	s_object_seat seats[k_vehicle_seat_capacity];
	short result = NONE;
	long seat_object = NONE;
	short count = 0;

	unit_collect_seats(vehicle_get_outermost(object_index), seats, &count, k_vehicle_seat_capacity);
	for (short i = 0; i < count; i++)
	{
		if (TEST_FIELD_BIT(seats[i].definition->flags.can_steer))
		{
			result = i;
			seat_object = seats[i].object_index;
			break;
		}
	}
	if (seat_object_index)
		*seat_object_index = seat_object;
	return result;
}

// Returns the unit in the vehicle's driver seat, or NONE.
// @retail 0x1b8d40
long vehicle_get_steering_unit(long object_index)
{
	long result = NONE;
	long seat_object_index = NONE;
	long vehicle_index = vehicle_get_outermost(object_index);
	short seat_index = vehicle_find_driver_seat(vehicle_index, &seat_object_index);

	if (seat_object_index != NONE && seat_index != NONE)
		result = unit_seat_find_seated_child(seat_object_index, seat_index);
	return result;
}

// Checks blocked seats and the actor's own reentry delay. Only actors with a team that is not hostile to
// the player team honor a player's temporary reservation. ignore_reserved skips only the actor reservation mask.
// @retail 0x1b8d80
bool actor_vehicle_seat_is_reserved(long actor_index, long object_index, short seat_index, bool ignore_reserved)
{
	s_actor_view *actor = actor_get(actor_index);
	s_object_header_view *header = object_header_get(object_index);

	if (header->type == _object_kind_vehicle)
	{
		s_slot_object_view *object = (s_slot_object_view *)header->object;

		if (seat_index >= 0 && seat_index < k_seat_reservation_bits)
		{
			dword mask = 1 << seat_index;

			if (object->blocked_seats & mask)
				return true;
			if (!ignore_reserved && (object->reserved_seats & mask))
				return true;
		}
	}
	if (actor->team != NONE && !team_is_enemy(actor->team, k_ai_player_team))
	{
		for (short i = 0; i < MAXIMUM_AI_PLAYERS; i++)
		{
			s_ai_player *entry = &g_ai_player_records[i];

			if (entry->player_index != NONE && entry->unit_index == object_index && entry->reserved_seat_index == seat_index &&
				entry->seat_reservation_ticks > 0)
			{
				return true;
			}
		}
	}
	if (actor->seat_reentry_delay_ticks > 0 && actor->last_vehicle_index == object_index && actor->last_seat_index == seat_index)
		return true;
	return false;
}

// @retail 0x1b8eb0
bool actor_can_take_seat(long actor_index, long object_index, short seat_index, bool ignore_reserved)
{
	bool result = false;

	if (unit_seat_find_seated_child(object_index, seat_index) == NONE &&
		!actor_vehicle_seat_is_reserved(actor_index, object_index, seat_index, ignore_reserved))
	{
		s_actor_view *actor = actor_get(actor_index);

		if (actor->unit_index != NONE && unit_is_seat_compatible(actor->unit_index, object_index, seat_index))
			result = true;
	}
	return result;
}

/* Tells whether one of the vehicle's seats is free for the actor. Boarding seats do not count. False if an
   actor has reserved any seat, or if an enemy sits in one. */
// @retail 0x1b8f30
bool actor_vehicle_has_free_seat(long actor_index, long object_index)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;
	long last_object_index = NONE;
	s_object_seat seats[k_vehicle_seat_capacity];
	short count = unit_get_seat_list(object_index, seats, k_vehicle_seat_capacity);

	for (short i = 0; i < count; i++)
	{
		s_seat_definition_flags *definition = &seats[i].definition->flags;

		if (seats[i].object_index != last_object_index)
		{
			s_slot_object_view *object = object_get(seats[i].object_index);

			if (object->type == _object_kind_vehicle && object->reserved_seats)
			{
				result = false;
				break;
			}
			last_object_index = seats[i].object_index;
		}
		if (!TEST_FIELD_BIT(definition->is_boarding_seat))
		{
			long occupant = unit_seat_find_seated_child(seats[i].object_index, seats[i].seat_index);

			if (occupant != NONE)
			{
				s_slot_object_view *occupant_object = object_get(occupant);

				if (occupant_object->team != actor->team && game_is_team_hostile(occupant_object->team, actor->team))
				{
					result = false;
					break;
				}
			}
			else if (!actor_vehicle_seat_is_reserved(actor_index, seats[i].object_index, seats[i].seat_index, false) &&
				unit_is_seat_compatible(actor->unit_index, seats[i].object_index, seats[i].seat_index))
			{
				result = true;
			}
		}
	}
	return result;
}

/* False when an enemy of the actor sits in the vehicle. */
// @retail 0x1b90b0
bool vehicle_is_free_of_enemies(long actor_index, long object_index)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = true;

	for (long child_index = object_get(object_index)->first_child_index; child_index != NONE; )
	{
		s_slot_object_view *child = object_get(child_index);

		if (child->type == _object_kind_biped && child->seat_index != NONE)
		{
			short team = 0;

			if (child->actor_index != NONE)
				team = actor_get(child->actor_index)->team;
			else if (child->player_index != NONE)
				team = ((s_player_datum *)g_player_records->data)[child->player_index & 0xffff].team;
			result = !game_is_team_hostile(team, actor->team);
			if (!result)
				break;
		}
		child_index = child->next_object_index;
	}
	return result;
}

/* The player who rides in the vehicle, or NONE. rider_index receives that player's unit. */
// @retail 0x1b9190
long vehicle_find_player_rider(long object_index, long *rider_index)
{
	long result = NONE;
	s_slot_object_view *object = object_get(object_index);

	if (rider_index)
		*rider_index = NONE;
	for (long child_index = object->first_child_index; child_index != NONE; )
	{
		s_slot_object_view *child = object_get(child_index);

		if (child->type == _object_kind_biped && child->player_index != NONE)
		{
			result = child->player_index;
			if (rider_index)
				*rider_index = child_index;
			break;
		}
		child_index = child->next_object_index;
	}
	return result;
}

/* The object's forward vector in world space. */
PRIVATE __forceinline void object_get_world_forward(long object_index, vector3f *world_forward)
{
	s_slot_object_view *object = object_get(object_index);

	if (object->parent_index == NONE)
		*world_forward = object->forward;
	else
		matrix_transform_vector(object_node_matrix(object_get(object->parent_index), object->parent_node), &object->forward, world_forward);
}

// Only an unattached fixed gun can qualify. Bit 0 of unit_flags bypasses the yaw test. Otherwise the last
// weapon seat sets the limits (minimum excluded, maximum included). A missing seat or zero horizontal
// vector leaves the gun unrestricted.
// @retail 0x1b9200
bool vehicle_gun_can_face_prop(long object_index, long prop_ref_index)
{
	s_slot_object_view *object = object_get(object_index);
	s_vehicle_tag_view *tag = (s_vehicle_tag_view *)g_tag_instances[object->tag_index & 0xffff].bytes;
	bool result = false;

	if (prop_ref_index != NONE && tag->movement_class == _vehicle_fixed_gun && object->parent_index == NONE)
	{
		/* Both branches set the result to match the original's code. */
		if (tag->unit_flags & k_ignore_gun_yaw_flag)
		{
			result = true;
		}
		else
		{
			s_unit_seat_definition *seat = NULL;

			result = true;
			for (short i = 0; i < tag->seat_count; i++)
			{
				if (TEST_FIELD_BIT(tag->seats[i].flags.controls_weapon))
					seat = &tag->seats[i];
			}
			if (seat)
			{
				s_prop_state_view *state = prop_node_state(prop_node_get(prop_ref_index));
				point3f position;
				vector3f forward;

				object_get_world_position(object_index, &position);
				object_get_world_forward(object_index, &forward);
				forward.k = 0.0f;
				if (vector3f_normalize_get_length(&forward) > 0.0f)
				{
					vector3f direction;

					direction.i = state->position.x - position.x;
					direction.j = state->position.y - position.y;
					direction.k = 0.0f;
					if (vector3f_normalize_get_length(&direction) > g_math_real_zero)
					{
						real angle = vector2f_signed_angle_between((vector2f *)&forward, (vector2f *)&direction);

						if (angle <= seat->minimum_yaw || angle > seat->maximum_yaw)
							result = false;
					}
				}
			}
		}
	}
	return result;
}

// Tells whether an actor has a reason to drive: alert state 3 or more, or a player in its vehicle. The result
// is volatile to match the original's code.
// @retail 0x1b9420
bool actor_vehicle_should_drive(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	bool volatile result = false;

	if (actor->alert_state >= k_drive_alertness)
		return true;

	s_object_child_iterator iterator;

	unit_rider_iterator_begin(&iterator, actor->vehicle_index);
	if (unit_rider_iterator_next(&iterator))
	{
		do
		{
			if (object_get(iterator.child_index)->player_index != NONE)
				return true;
		} while (unit_rider_iterator_next(&iterator));
		return result;
	}
	return result;
}

// Starts to roam the squad's areas by vehicle if it has two or more and there is a reason to drive.
// @retail 0x1b94c0
short __stdcall actor_behavior_vehicle_patrol_trigger(long actor_index, s_slot *slot)
{
	short result = g_actor_behavior_result_none;

	if (actor_vehicle_should_drive(actor_index) && actor_behavior_patrol_priority(actor_index) > 0)
		result = _behavior_patrol_route;
	return result;
}

// Starts to drive to the squad's area if it has one and there is a reason to drive.
// @retail 0x1b9500
short __stdcall actor_behavior_vehicle_area_trigger(long actor_index, s_slot *slot)
{
	short result = g_actor_behavior_result_none;

	if (actor_vehicle_should_drive(actor_index) && actor_behavior_squad_area_priority(actor_index) > 0)
		result = _behavior_squad_area;
	return result;
}

/* Recent body damage above the character's threshold makes the driver crouch while it has a target.
   After the minimum time it can rise if the target is beyond the weapon's minimum range. It rises past
   the maximum time or on losing the target. Times are in seconds. This trigger starts no behavior. */
// @retail 0x1b9540
short __stdcall actor_behavior_vehicle_crouch_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_object_view *vehicle = object_get(actor->vehicle_index);
	s_tag_element *element = actor_get_character_vehicle_entry(actor_index, vehicle->tag_index);
	bool wanted = actor->is_crouching;

	if (element && actor->prop_ref_index != NONE)
	{
		if (wanted)
		{
			real elapsed = (real)(g_game_time_globals->game_time - actor->vehicle_crouch_start_time) * g_game_time_globals->seconds_per_tick;

			if (element->minimum_crouch_time > elapsed)
			{
				wanted = true;
			}
			else if (elapsed > element->maximum_crouch_time)
			{
				wanted = false;
			}
			else
			{
				s_character_weapon_settings *weapon = (s_character_weapon_settings *)actor_get_current_weapon_settings(actor_index);

				if (weapon && prop_node_get(actor->prop_ref_index)->distance > weapon->minimum_range)
					wanted = false;
			}
		}
		else if (vehicle->recent_body_damage > element->crouch_damage_threshold)
		{
			wanted = true;
			actor->vehicle_crouch_start_time = g_game_time_globals->game_time;
		}
	}
	else
	{
		wanted = false;
	}
	actor->should_crouch_while_moving = wanted;
	actor->should_crouch_at_rest = wanted;
	return g_actor_behavior_result_none;
}

// An unexpired, unscripted invitation gives priority three if the actor drives the invited vehicle or is
// on foot with threat level below 10. An actor with a command script gets no priority here.
// @retail 0x1b9fc0
short __stdcall actor_behavior_vehicle_enter_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = 0;

	if (actor->first_command_script_index == NONE)
	{
		s_slot_entry_iterator iterator;

		iterator.actor_index = actor_index;
		iterator.reference.block_or_type = _behavior_vehicle_enter;
		iterator.reference.entry_index = NONE;
		while (joint_next_unexpired_invitation(&iterator))
		{
			s_vehicle_entry_joint *element = (s_vehicle_entry_joint *)joint_state_get(actor->memory[iterator.reference.entry_index].joint_index);

			if (!element->is_scripted)
			{
				if (actor->vehicle_index != NONE)
				{
					if (actor->is_driver && actor->vehicle_index == element->object_index)
						result = k_vehicle_invitation_priority;
				}
				else if (actor->threat_level < k_vehicle_invitation_threat_limit)
				{
					result = k_vehicle_invitation_priority;
				}
			}
		}
	}
	return result;
}

// Gives back the seat the actor reserved. The last member to leave gives back every seat of the vehicle.
// @retail 0x1ba3f0
void __stdcall actor_behavior_vehicle_enter_leave(long actor_index, s_slot *slot, s_slot_target_list *joint_data)
{
	s_vehicle_entry_slot *state = (s_vehicle_entry_slot *)slot;

	if (state->selection.object_index != NONE && state->selection.seat_index != NONE)
		object_seat_unreserve(object_get(state->selection.object_index), state->selection.seat_index);

	s_vehicle_entry_joint *element = (s_vehicle_entry_joint *)joint_data;

	if (element->object_index != NONE && element->participant_count == 1)
	{
		short count = 0;
		s_object_seat seats[k_vehicle_seat_capacity];

		unit_collect_seats(element->object_index, seats, &count, k_vehicle_seat_capacity);
		if (count > 0)
		{
			s_object_seat *seat = seats;
			long remaining_seats = (word)count;
			do
			{
				s_object_header_view *header = object_header_get(seat->object_index);

				if (header->type == _object_kind_vehicle)
					object_seat_unreserve((s_slot_object_view *)header->object, seat->seat_index);
				seat++;
			}
			while (--remaining_seats);
		}
	}
}

// On foot the actor faces the entry direction near the seat. Farther away it requests fire at alert state
// 7 or higher, otherwise it aims along a valid path. The slot_state_get call and the order of the locals
// match the original's code.
// @retail 0x1ba8c0
void __stdcall actor_behavior_vehicle_enter_control(long actor_index, s_slot *slot, s_slot_target_list *joint_data)
{
	long absolute_index = actor_index & 0xffff;
	s_actor_view *actors = (s_actor_view *)g_actors->data;
	s_vehicle_entry_slot *state = (s_vehicle_entry_slot *)slot_state_get(slot);
	s_actor_view *actor = &actors[absolute_index];

	if (actor->vehicle_index == NONE)
	{
		if (state->selection.flags & k_entry_near_seat_flag)
		{
			actor->aiming_direction_type = _actor_direction_vector;
			actor->aiming_mode = _actor_aim_while_moving;
			actor->aiming_target.point = state->selection.entry_direction;
			actor->requests_precise_facing = true;
		}
		else if (actor->alert_state >= k_actor_combat_alertness)
		{
			actor->aiming_mode = _actor_aim_while_moving;
			actor->aiming_direction_type = _actor_direction_target;
			actor->wants_to_fire = true;
		}
		else if (actor->has_valid_path)
		{
			actor->aiming_mode = _actor_aim_requested;
			actor->aiming_direction_type = _actor_direction_path;
		}
	}
	actor->requested_animation_mode = _animation_mode_default;
}

/* The part of a vehicle that actor_vehicle_is_in_reach reads. */
struct s_vehicle_reach_view
{
	byte unknown000[0x84];
	real up_z;
	vector3f velocity;
	byte unknown094[0xec - 0x94];
	real body_vitality;
	byte unknownf0[0x10a - 0xf0];
	word unknown10a_0 : 2;
	word is_body_depleted : 1;
	word unknown10a_3 : 13;
};

/* The squared distance between two points, summed in the order of the original's code. */
static inline real actor_vehicle_reach_distance_squared(point3f const *start, point3f const *end)
{
	vector3f v;
	v.i = end->x - start->x;
	v.j = end->y - start->y;
	v.k = end->z - start->z;
	real sum = v.k * v.k;
	sum += v.i * v.i;
	sum += v.j * v.j;
	return sum;
}

/* Tells whether the vehicle is fit to be entered and near enough. It must not be destroyed or tipped over
   (up_z below 0.5). Unless force is set, it must also have a vitality of 0.1 or more and be within the near
   or the far radius; with the far radius, its speed may be 0.5 at most. */
// @retail 0x1ba990
bool actor_vehicle_is_in_reach(long actor_index, long unit_index, bool force, real near_radius, real far_radius, bool use_near_radius)
{
	s_actor_view *actor = actor_get(actor_index);
	s_vehicle_reach_view *unit = (s_vehicle_reach_view *)object_get(unit_index);
	bool result = false;

	if (TEST_FIELD_BIT(unit->is_body_depleted))
	{
		result = false;
	}
	else if (force)
	{
		result = true;
	}
	else if (k_vehicle_minimum_body_vitality > unit->body_vitality)
	{
		result = false;
	}
	else
	{
		real radius = use_near_radius ? near_radius : far_radius;
		point3f position;

		object_get_world_position(unit_index, &position);
		if (actor_vehicle_reach_distance_squared(&actor->position, &position) < radius * radius)
		{
			result = true;
			if (!use_near_radius && length_sq3f(&unit->velocity) > k_vehicle_join_speed_squared)
				result = false;
		}
	}
	if (k_vehicle_minimum_up_z > unit->up_z)
		return false;
	return result;
}

// Picks the lowest weighted distance below 10 among perceived squad vehicles with a free seat. The path
// must be shorter than 15 units and stay more than half the actor's current distance from the target.
// An overturned vehicle triggers a flip attempt instead of entry.
// @retail 0x1b99d0
short __stdcall actor_behavior_vehicle_seek_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;
	if (!actor->avoids_vehicles && !actor->is_pursuing_aggressively && actor->can_update_path && actor->first_command_script_index == NONE &&
		actor_can_update_path_location(actor_index) && actor->prop_ref_index != NONE)
	{
		long selected = NONE;
		real best_score = k_vehicle_search_score_limit;
		s_prop_node_view *target = prop_node_get(actor->prop_ref_index);
		real near_radius;
		real far_radius;
		s_path_radius_block *properties = (s_path_radius_block *)character_movement_settings_get(actor->character_index);
		s_iterator iterator;
		actor_prop_iterator_begin(actor_index, &iterator);
		actor_update_path_location(actor_index);

		// Only score vehicles with a reachable starting sector.
		if (properties && actor->path_location.sector_index != NONE && actor->cached_location_flag)
		{
			byte *buffer = ai_scratch_buffer_get();
			bool prepared = false;
			s_prop_node_view *node = (s_prop_node_view *)actor_advance_contact_walk(&iterator);
			while (node)
			{
				if (node->type == _prop_vehicle_without_actor && node->state >= _prop_perceived && node->state <= _prop_just_lost)
				{
					s_slot_object_view *vehicle = object_get(node->object_index);
					s_vehicle_tag_view *tag = (s_vehicle_tag_view *)g_tag_instances[vehicle->tag_index & 0xffff].bytes;
					if (!TEST_FIELD_BIT(((s_vehicle_reach_view *)vehicle)->is_body_depleted) &&
						!TEST_FIELD_BIT(tag->flags.is_excluded_from_search) &&
						vehicle->squad_index != NONE && actor_vehicle_has_free_seat(actor_index, node->object_index))
					{
						if (tag->movement_class != _vehicle_fixed_gun || vehicle_gun_can_face_prop(node->object_index, actor->prop_ref_index))
						{
							// Favor the actor's squad and penalize fixed guns. Alertness scales every score.
							real ownership_weight = vehicle->squad_index == actor->squad_index ?
								k_own_squad_vehicle_weight : k_other_squad_vehicle_weight;
							real type_weight = tag->movement_class == _vehicle_fixed_gun ? k_fixed_gun_weight : 1.0f;
							real state_weight = 1.0f;
							if (actor->alert_state >= k_vehicle_penalty_alertness)
								state_weight = k_high_alert_vehicle_weight;
							else if (actor->alert_state < k_vehicle_discount_below_alertness)
								state_weight = k_low_alert_vehicle_weight;
							real score = node->distance * state_weight * type_weight * ownership_weight;
							if (score < best_score)
							{
								s_prop_state_view *state = prop_node_state(node);
								prop_update_path_location(iterator.index);
								if (((s_actor_object_observation *)state)->sector_index != NONE)
								{
									// Run one search from the actor and measure each route against the same target.
									if (!prepared)
									{
										s_path_source source;
										s_path_settings settings;
										memset(&source, 0, sizeof(source));
										source.radius = properties->radius;
										source.can_cross_broken_surfaces = 1;
										source.object_index = NONE;
										source.ignored_object_index = NONE;
										source.link_penalty = 0.0f;
										path_source_assign_origin(&source, &actor->path_location.point, actor->path_location.sector_index);
										source.distance_limit_valid = true;
										source.distance_limit = k_vehicle_search_path_limit;
										source.attractor_valid = true;
										s_prop_state_view *target_state = prop_node_state(target);
										source.attractor_point = target_state->position;
										source.attractor_radius = k_vehicle_attractor_radius;
										source.attractor_object_index = target->object_index;
										source.attractor_weight = 0.0f;
										source.avoids_attractor = false;
										actor_build_path_settings(actor_index, &settings);
										path_search_initialize((s_path_search_state *)buffer, NULL, &settings, &source, 0);
										path_search_run(buffer);
										prepared = true;
									}

									// Reject routes that take the actor too close to the target.
									real closest_distance;
									real path_distance;
									path_estimate_distance(buffer, ((s_actor_object_observation *)state)->sector_index, &state->location,
										&path_distance, (long)&closest_distance, 0);
									if (path_distance < k_vehicle_search_path_limit &&
										closest_distance > target->distance * k_vehicle_target_distance_fraction)
									{
										best_score = score;
										selected = node->object_index;
										near_radius = ownership_weight * k_vehicle_search_near_radius;
										far_radius = ownership_weight * k_vehicle_search_far_radius;
									}
								}
							}
						}
					}
				}
				node = (s_prop_node_view *)actor_advance_contact_walk(&iterator);
			}

			// An overturned vehicle needs a flip before anyone can enter.
			if (selected != NONE)
			{
				if (vehicle_is_overturned(selected))
				{
					s_vehicle_flip_request *output = (s_vehicle_flip_request *)slot;
					output->flags |= k_flip_has_vehicle_flag;
					output->vehicle_index = selected;
					result = _behavior_vehicle_flip;
				}
				else
				{
					slot_vehicle_select(slot, selected, near_radius, far_radius);
					result = _behavior_vehicle_enter;
				}
			}
			ai_scratch_buffer_release(buffer);
		}
	}
	return result;
}

// Takes the last eligible nonhostile player's vehicle with a free seat unless already assigned to it.
// Matching squad indices double the initial search radius from 12 to 24 units. The entry behavior still
// gets the unscaled radii of 10 and 12 units.
// @retail 0x1b9640
short __stdcall actor_behavior_player_vehicle_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (!actor->avoids_vehicles && !actor->is_pursuing_aggressively && actor->first_command_script_index == NONE)
	{
		long vehicle_index = NONE;
		real near_radius = FLT_MAX;
		real far_radius = FLT_MAX;
		s_data_datum_iterator iterator;

		iterator.data = g_player_records;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while (data_datum_iterator_next(&iterator))
		{
			s_player_datum *player = (s_player_datum *)iterator.datum;

			if (player->unit_index != NONE)
			{
				s_slot_object_view *unit = object_get(player->unit_index);

				if (unit->seat_index != NONE && !game_is_team_hostile(unit->team, actor->team))
				{
					long outermost_index = vehicle_get_outermost(unit->parent_index);
					s_slot_object_view *vehicle = (s_slot_object_view *)object_try_get(outermost_index, k_object_vehicle_flag);

					if (vehicle && actor_vehicle_has_free_seat(actor_index, outermost_index))
					{
						real scale = vehicle->squad_index == actor->squad_index ? k_player_vehicle_squad_range_scale : 1.0f;
						real near_distance = k_player_vehicle_near_radius;
						real far_distance = k_player_vehicle_far_radius;

						if (actor_vehicle_is_in_reach(actor_index, outermost_index, false, scale * near_distance, scale * far_distance, false))
						{
							vehicle_index = outermost_index;
							near_radius = near_distance;
							far_radius = far_distance;
						}
					}
				}
			}
		}

		// Notice the vehicle even if an existing entry order already covers it.
		if (vehicle_index != NONE)
		{
			long prop_ref_index = actor_resolve_object_prop(vehicle_index, actor_index, true);
			short slot_index;

			if (prop_ref_index != NONE && prop_node_get(prop_ref_index)->state < _prop_perceived)
				actor_notice_prop(actor_index, prop_ref_index, k_prop_high_priority);
			slot_index = actor_behavior_find_level(actor_index, _behavior_vehicle_enter);
			bool already_assigned = slot_index != NONE && vehicle_get_outermost(((s_vehicle_entry_slot *)&actor->slots[slot_index])->selection.object_index) == vehicle_index;
			if (!already_assigned)
			{
				slot_vehicle_select(slot, vehicle_index, near_radius, far_radius);
				result = _behavior_vehicle_enter;
			}
		}
	}
	return result;
}

/* Sends the actor back to the vehicle it left when that was overturned, once the vehicle stands upright on
   the ground again and is within 24 units. */
// @retail 0x1b9890
short __stdcall actor_behavior_vehicle_reentry_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (!actor->avoids_vehicles && !actor->is_pursuing_aggressively && actor->first_command_script_index == NONE)
	{
		long vehicle_index = actor->last_vehicle_index;

		if (vehicle_index != NONE && actor->was_vehicle_overturned && !vehicle_is_overturned(vehicle_index) &&
			object_get(vehicle_index)->contact_ticks > 0 &&
			actor_vehicle_is_in_reach(actor_index, vehicle_index, false, k_vehicle_reentry_near_radius, k_vehicle_reentry_far_radius, false))
		{
			long prop_ref_index = actor_resolve_object_prop(actor->last_vehicle_index, actor_index, true);

			if (prop_ref_index != NONE && prop_node_get(prop_ref_index)->state < _prop_perceived)
				actor_notice_prop(actor_index, prop_ref_index, k_prop_high_priority);
			slot_vehicle_select(slot, actor->last_vehicle_index, k_vehicle_reentry_near_radius, k_vehicle_reentry_far_radius);
			result = _behavior_vehicle_enter;
		}
	}
	return result;
}

/* With at least two nonboarding seats, invites other clump members on foot and the vehicle's driver.
   Closer actors score higher. Returns the number added. */
// @retail 0x1bb3a0
short __stdcall actor_behavior_vehicle_enter_invite(long actor_index, long joint_index, long unused_behavior, long unused_request)
{
	long count = 0;
	short nonboarding_count = 0;
	s_actor_view *actor = actor_get(actor_index);
	s_vehicle_entry_joint *element = (s_vehicle_entry_joint *)joint_state_get(joint_index);
	point3f position;

	{
		short seat_count = 0;
		s_object_seat seats[k_vehicle_seat_capacity];

		unit_collect_seats(element->object_index, seats, &seat_count, k_vehicle_seat_capacity);
		for (short i = 0; i < seat_count; i++)
		{
			if (!TEST_FIELD_BIT(seats[i].definition->flags.is_boarding_seat))
				nonboarding_count++;
		}
	}
	object_get_world_position(element->object_index, &position);
	if (nonboarding_count > 1 && actor->clump_index != NONE)
	{
		s_clump_member_iterator iterator;
		s_actor_view *other;

		iterator.next_index = clump_get_by_index(actor->clump_index)->first_actor_index;
		iterator.index = NONE;
		while ((other = clump_next_member(&iterator)) != 0)
		{
			long other_index = iterator.index;

			if (actor != other &&
				(other->vehicle_index == NONE || other->vehicle_index == element->object_index && other->is_driver))
			{
				vector3f delta;

				vector3d_from_points3d(&position, &other->position, &delta);
				if (joint_add_candidate(joint_index, other_index, k_vehicle_invitation_priority, (real)(1.0 / (length_sq3f(&delta) + 0.1f))))
					count++;
			}
		}
	}
	return (short)count;
}

// Clears the vehicle from the state and the joint when the object in either of them is deleted.
// @retail 0x1bb530
void __stdcall actor_behavior_vehicle_enter_release(long actor_index, s_slot *slot, long deleted_object_index)
{
	s_vehicle_entry_slot *state = (s_vehicle_entry_slot *)slot;
	s_actor_joint_state *element = joint_state_get(state->joint.joint_index);

	if (state->selection.object_index == deleted_object_index || element->target.object_or_leader_index == deleted_object_index)
	{
		state->selection.object_index = NONE;
		element->target.object_or_leader_index = NONE;
	}
}

// Any alert state, driving.
s_slot_handler_0 g_actor_behavior_vehicle_patrol =
{
	_behavior_vehicle_patrol, _slot_trigger, k_any_alert_driver_mask, k_initial_decision_stamp, 0, actor_behavior_vehicle_patrol_trigger
};

// Any alert state, driving.
s_slot_handler_0 g_actor_behavior_vehicle_area =
{
	_behavior_vehicle_area, _slot_trigger, k_any_alert_driver_mask, k_initial_decision_stamp, 0, actor_behavior_vehicle_area_trigger
};

// Alert states 1 to 9, driving. The handler gets this mask at startup, as in the original.
long g_actor_behavior_vehicle_crouch_trigger_mask = k_alert_driver_mask;

s_slot_handler_0 g_actor_behavior_vehicle_crouch =
{
	_behavior_vehicle_crouch, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_vehicle_crouch_trigger
};
static c_slot_mask_initializer actor_vehicle_crouch_initialize_mask(g_actor_behavior_vehicle_crouch.mask, g_actor_behavior_vehicle_crouch_trigger_mask);

// Alert states 1 to 9, on foot. The next two handlers get this mask at startup, as in the original.
long g_actor_behavior_vehicle_entry_trigger_mask = k_alert_on_foot_mask;

s_slot_handler_0 g_actor_behavior_player_vehicle =
{
	_behavior_player_vehicle, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_player_vehicle_trigger
};
static c_slot_mask_initializer actor_player_vehicle_initialize_mask(g_actor_behavior_player_vehicle.mask, g_actor_behavior_vehicle_entry_trigger_mask);

s_slot_handler_0 g_actor_behavior_vehicle_reentry =
{
	_behavior_vehicle_reentry, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_vehicle_reentry_trigger
};
static c_slot_mask_initializer actor_vehicle_reentry_initialize_mask(g_actor_behavior_vehicle_reentry.mask, g_actor_behavior_vehicle_entry_trigger_mask);

// Alert states 1 to 9, on foot. The handler gets this mask at startup, as in the original.
long g_actor_behavior_vehicle_seek_trigger_mask = k_alert_on_foot_mask;

s_slot_handler_0 g_actor_behavior_vehicle_seek =
{
	_behavior_vehicle_seek, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_vehicle_seek_trigger
};
static c_slot_mask_initializer actor_vehicle_seek_initialize_mask(g_actor_behavior_vehicle_seek.mask, g_actor_behavior_vehicle_seek_trigger_mask);

// Alert states 1 to 9, on foot or in any seat. The handler gets this mask at startup, as in the original.
long g_actor_behavior_vehicle_enter_mask = k_alert_on_foot_or_seated_mask;

// One to ten actors take part. An invitation stays open for 1.5 seconds.
s_slot_handler_2x_6c g_actor_behavior_vehicle_enter =
{
	{
		{
			_behavior_vehicle_enter, _slot_with_callbacks, 0, k_initial_decision_stamp, 0,
			actor_behavior_vehicle_enter_priority, actor_behavior_vehicle_enter_evaluate, joint_initiate, joint_leave, _behavior_top, {0},
			0, 0, actor_behavior_vehicle_enter_release, 0, 0, 0, 1
		},
		(t_slot_proc)joint_update, joint_activate, joint_deactivate
	},
	(t_slot_proc)actor_behavior_vehicle_enter_join, (t_slot_release)actor_behavior_vehicle_enter_leave, (t_slot_release)actor_behavior_vehicle_enter_move, slot_release_nothing, actor_behavior_vehicle_enter_control, (t_slot_proc4)actor_behavior_vehicle_enter_invite,
	1, k_maximum_joint_participants, k_vehicle_invitation_seconds
};
static c_slot_mask_initializer actor_vehicle_enter_initialize_mask(g_actor_behavior_vehicle_enter.base.head.mask, g_actor_behavior_vehicle_enter_mask);

/* Ends the behavior when the vehicle is gone, after ten seconds, or once the actor sits in a vehicle. A
   driver whose joint has other members goes on, so that they can get in. A seated member of such a joint asks
   to speak, unless the joint suppresses that. */
// @retail 0x1ba4e0
short __stdcall actor_behavior_vehicle_enter_evaluate(long actor_index, s_slot *slot, bool active)
{
	short result = g_actor_behavior_result_continue;
	s_actor_view *actor = actor_get(actor_index);
	s_vehicle_entry_slot *state = (s_vehicle_entry_slot *)slot;
	s_vehicle_entry_joint *element = (s_vehicle_entry_joint *)joint_state_get(state->joint.joint_index);

	state->selection.elapsed_ticks++;
	if (element->object_index == NONE || state->selection.object_index == NONE ||
		state->selection.elapsed_ticks > real_to_long(g_game_time_globals->ticks_per_second * k_vehicle_entry_timeout_seconds))
	{
		result = g_actor_behavior_result_none;
	}
	else if (actor->vehicle_index != NONE)
	{
		result = g_actor_behavior_result_none;
		if (element->participant_count > 1)
		{
			if (actor->is_driver)
				result = g_actor_behavior_result_continue;
			if (!element->suppresses_entry_callout)
				ai_dialogue_request_actor_line(_line_joint_member_seated, actor_index, NULL, NONE, NONE);
		}
	}
	return result;
}

/* The distance between two points on the ground plane. */
static inline real distance2d(point2f const *start, point2f const *end)
{
	point2f offset;

	vector2d_from_points2d(end, start, &offset);
	return magnitude2d((vector2f const *)&offset);
}

/* The horizontal dot product compares the actor's forward vector with the entry direction. It must
   exceed 0.6 for facing. approaching requires a positive dot product and a distance under 1.1 units.
   close requires only a distance under 0.4 units. */
struct s_seat_approach_result
{
	point3f point;
	vector3f direction;
	real score;
	bool close;
	bool facing;
	bool approaching;
};

/* Scores a usable seat with an entry animation at 10 / (distance + 1). A weapon always adds 200.
   Unless disabled, steering an AI-drivable vehicle adds 50. Distance is horizontal to the nearer of the
   seat marker and entry point, or the full distance to the entry point when vertical is set. */
// @retail 0x1baae0
bool actor_score_seat_approach(long actor_index, long object_index, short seat_index, bool ignore_steering_bonus,
	bool ignore_reserved, bool vertical, s_seat_approach_result *out)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;
	if (actor_can_take_seat(actor_index, object_index, seat_index, ignore_reserved))
	{
		point3f marker;
		point3f position;
		if (unit_choose_seat_entry_animation(actor->unit_index, seat_index, object_index, (long)&marker, (long)&position) != NONE)
		{
			real bonus = 0.0f;
			vector3f direction;
			direction.i = marker.x - position.x;
			direction.j = marker.y - position.y;
			direction.k = 0.0f;
			if (normalize2d((point2f *)&direction) == 0.0f)
				direction = actor->forward;
			real distance;
			if (vertical)
			{
				vector3f offset;
				vector3d_from_points3d(&actor->position, &position, &offset);
				distance = sqrtf(length_sq3f(&offset));
			}
			else
			{
				distance = distance2d((point2f const *)&position, (point2f const *)&actor->position) >
					distance2d((point2f const *)&marker, (point2f const *)&actor->position) ?
					distance2d((point2f const *)&marker, (point2f const *)&actor->position) :
					distance2d((point2f const *)&position, (point2f const *)&actor->position);
			}
			s_slot_object_view *object = object_get(object_index);
			if (object->type == _object_kind_vehicle && !ignore_steering_bonus && unit_seat_steers(object_index, seat_index) &&
					TEST_FIELD_BIT(((s_vehicle_tag_view *)g_tag_instances[object->tag_index & 0xffff].bytes)->flags.supports_ai_driving))
				bonus = k_steering_seat_bonus;
			real dot = actor->forward.i * direction.i + actor->forward.j * direction.j;
			bool close = distance < k_seat_close_distance;
			bool facing = dot > k_seat_facing_cosine;
			bool approaching = distance < k_seat_approach_distance && dot > 0.0f;
			real score = k_seat_distance_weight / (distance + 1.0f) + bonus;
			if (unit_seat_controls_weapon(object_index, seat_index))
				score += k_weapon_seat_bonus;
			if (out)
			{
				out->point = position;
				out->direction = direction;
				out->score = score;
				out->close = close;
				out->facing = facing;
				out->approaching = approaching;
			}
			result = true;
		}
	}
	return result;
}

// Returns the seat with the best score among those the actor can take, or the one it already sits in.
// Boarding seats do not count. With reject_single the result is NONE if only one seat is left.
// @retail 0x1bb1d0
short actor_choose_vehicle_seat(long actor_index, long object_index, s_object_seat const *seats,
	short count, bool reject_single, long *chosen_object, s_seat_approach_result *out)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = NONE;
	if (actor->vehicle_index != NONE)
	{
		if (actor->vehicle_index == object_index && actor->unit_index != NONE)
		{
			s_slot_object_view *unit = object_get(actor->unit_index);
			if (chosen_object)
                *chosen_object = unit->parent_index;
			result = unit->seat_index;
			if (out)
			{
				out->facing = true;
				out->approaching = true;
				out->direction = actor->forward;
				out->point = actor->position;
				out->score = 1.0f;
				out->close = true;
			}
		}
	}
	else
	{
		long best_object = NONE;
		real best_score = 0.0f;
		short eligible = 0;
		s_seat_approach_result best;
		for (short i = 0; i < count; i++)
		{
			s_object_seat const *seat = &seats[i];
			if (!TEST_FIELD_BIT(seat->definition->flags.is_boarding_seat))
			{
				s_seat_approach_result approach;
				short seat_index = seat->seat_index;
				if (actor_score_seat_approach(actor_index, seat->object_index, seat_index, false, false, false, &approach))
				{
					eligible++;
					if (approach.score > best_score)
					{
						best_object = seat->object_index;
						result = (short)seat_index;
						best = approach;
						best_score = approach.score;
					}
				}
			}
		}
		if (reject_single && eligible == 1)
			result = NONE;
		else if (result != NONE)
		{
			if (chosen_object)
                *chosen_object = best_object;
			if (out)
                *out = best;
		}
	}
	return result;
}

// Checks that the chosen seat can still be taken. If not, gives it back and chooses another, if switching is allowed.
// While approaching, ignore the reservation the actor made when joining.
// @retail 0x1b9e70
bool actor_update_seat_selection(long actor_index, s_seat_selection *selection, bool check_reservations,
	s_vehicle_entry_joint const *element, s_seat_approach_result *out)
{
	bool result = false;
	bool search = false;
	if (selection->seat_index != NONE)
	{
		if (actor_score_seat_approach(actor_index, selection->object_index, selection->seat_index, false, !check_reservations, false, out))
			result = true;
		else
		{
			long seat_index = selection->seat_index;
			object_seat_unreserve(object_get(selection->object_index), seat_index);
			search = ((selection->flags >> _entry_may_switch_bit) & 1) != 0;
			selection->seat_index = NONE;
			selection->object_index = NONE;
		}
	}
	else
		search = true;
	if (selection->seat_index == NONE && search)
	{
		s_object_seat seats[k_vehicle_seat_capacity];
		short count = unit_get_seat_list(element->object_index, seats, k_vehicle_seat_capacity);
		long object_index;
		bool reject_single = element->reserves_last_seat && (!actor_has_powerful_weapon(actor_index) || !actor_can_fire(actor_index));
		selection->seat_index = actor_choose_vehicle_seat(actor_index, element->object_index, seats, count,
			reject_single, &object_index, out);
		if (selection->seat_index != NONE && object_index != NONE)
		{
			selection->object_index = object_index;
			return true;
		}
	}
	return result;
}

// An unattached unit can join an invited group or start one. Scripted invitations require a matching
// vehicle and a scripted selection. A member able to fire a powerful weapon defers its choice and keeps the last
// eligible seat available. Returns the joint index or NONE if entry cannot start.
// @retail 0x1ba090
long __stdcall actor_behavior_vehicle_enter_join(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_object_view *unit = object_get(actor->unit_index);
	s_vehicle_entry_slot *state = (s_vehicle_entry_slot *)slot;
	s_seat_selection *selection = &state->selection;
	long result = NONE;
	if (unit->parent_index == NONE)
	{
		long joint_index = NONE;
		s_slot_entry_iterator iterator;
		iterator.actor_index = actor_index;
		iterator.reference.block_or_type = _behavior_vehicle_enter;
		iterator.reference.entry_index = NONE;
		s_slot_memory_entry *entry;

		// Join a compatible group before trying to lead a new one.
		while ((entry = joint_next_unexpired_invitation(&iterator)) != NULL)
		{
			s_vehicle_entry_joint *element = (s_vehicle_entry_joint *)joint_state_get(entry->joint_index);
			bool accept = (selection->flags & k_entry_has_vehicle_flag) && object_get_controlling_parent(element->object_index) == object_get_controlling_parent(selection->object_index);
			if (element->is_scripted)
			{
				if (!(selection->flags & k_entry_scripted_flag))
					accept = false;
			}
			else if (!(selection->flags & k_entry_has_vehicle_flag))
				accept = true;
			if (accept)
			{
				if (joint_accept_invitation(actor_index, iterator.reference.entry_index, (s_joint_behavior_state *)slot))
				{
					joint_index = entry->joint_index;
					break;
				}
			}
			else
				joint_decline(actor_index, iterator.reference.entry_index);
		}

		// Start a group if no invitation worked.
		if (joint_index == NONE)
		{
			long created_joint_index = joint_create(actor_index);
			if (created_joint_index != NONE)
			{
				state->joint.is_initiator = true;
				state->joint.joint_index = created_joint_index;
			}
			joint_index = created_joint_index;
		}

		// Leaders supply the vehicle. Other members can inherit it.
		if (joint_index != NONE)
		{
			s_vehicle_entry_joint *element = (s_vehicle_entry_joint *)joint_state_get(joint_index);
			if (state->joint.is_initiator)
			{
				if (selection->flags & k_entry_has_vehicle_flag)
				{
					element->object_index = vehicle_get_outermost(selection->object_index);
					element->is_scripted = ((selection->flags >> _entry_scripted_bit) & 1) != 0;
					if (actor->vehicle_index == selection->object_index)
						selection->seat_index = object_get(actor->unit_index)->seat_index;
				}
			}
			else if (!(selection->flags & k_entry_has_vehicle_flag))
				slot_vehicle_select(slot, element->object_index, k_invited_vehicle_near_radius, k_invited_vehicle_far_radius);
			if (!(selection->flags & k_entry_has_vehicle_flag) || selection->object_index == NONE || element->object_index == NONE ||
				!actor_vehicle_is_in_reach(actor_index, selection->object_index, ((selection->flags >> _entry_scripted_bit) & 1) != 0, selection->near_radius, selection->far_radius, false))
				goto failed;

			// Leave the last seat open for a member who can fire a powerful weapon.
			if (actor_has_powerful_weapon(actor_index) && actor_can_fire(actor_index))
			{
				selection->seat_index = NONE;
				element->reserves_last_seat = true;
			}
			else
			{
				if (!actor_update_seat_selection(actor_index, selection, true, element, 0) || selection->object_index == NONE || selection->seat_index == NONE)
					goto failed;
				s_vehicle_tag_view *definition = (s_vehicle_tag_view *)g_tag_instances[object_get(selection->object_index)->tag_index & 0xffff].bytes;
				s_unit_seat_definition *seat = &definition->seats[selection->seat_index];
				if (actor->vehicle_index == NONE)
				{
					if (TEST_FIELD_BIT(seat->flags.can_steer))
						ai_dialogue_request_actor_line(_line_claim_driver_seat, actor_index, 0, selection->object_index, NONE);
					else if (TEST_FIELD_BIT(seat->flags.controls_weapon))
						ai_dialogue_request_actor_line(_line_claim_weapon_seat, actor_index, 0, selection->object_index, NONE);
					else
						ai_dialogue_request_actor_line(_line_claim_other_seat, actor_index, 0, selection->object_index, NONE);
					vehicle_set_seat_reservation(selection->object_index, selection->seat_index, true);
				}
			}
			actor_reset_movement_goal(actor_index);
			state->selection.elapsed_ticks = 0;
		}
		result = joint_index;
		goto done;

// Withdraw if the vehicle or the chosen seat is unavailable.
failed:
		result = joint_index;
		if (joint_index != NONE)
		{
			joint_remove_participant((s_joint_behavior_state *)slot);
			result = NONE;
		}
	}
done:
	return result;
}

/* Walks the units attached to an object. */
struct s_unit_child_iterator
{
	long object_index;
	long unit_index;
	short seat_index;
	long next_index;
};

// A passenger with no driver skips squad changes. Other actors join a friendly vehicle squad. A driver
// can claim an unassigned or hostile vehicle. It asks hostile AI riders to leave and brings the other AI
// riders into its squad.
// @retail 0x1bb570
void __stdcall ai_actor_vehicle_entered(long vehicle_index, long actor_index)
{
	if (g_ai_shared_state->active)
	{
		s_actor_view *actor = actor_get(actor_index);
		bool driver = ((s_unit_record *)object_get(vehicle_index))->driver_index == actor->unit_index;
		// Keep the return squad set before the actor started waiting for reassignment.
		if (actor->is_awaiting_squad)
			actor->is_awaiting_squad = false;
		else if (actor->squad_index != NONE)
			actor->reassignment_squad_index = actor->squad_index;

		// Use the controlling vehicle to decide which squad the riders join.
		long root_vehicle = vehicle_index;
		long root_index = object_get_controlling_parent(root_vehicle);
		if (object_header_get(root_index)->type == _object_kind_vehicle)
			root_vehicle = root_index;
		s_vehicle_record *vehicle = (s_vehicle_record *)object_get(root_vehicle);
		if (actor->squad_index != vehicle->squad_index)
		{
			if (!driver && vehicle->driver_index == NONE)
				goto event;
			s_squad_datum *squad = NULL;
			if (vehicle->squad_index != NONE)
				// Keep the signed byte stride here to preserve the squad lookup.
				squad = (s_squad_datum *)(g_squads->data + (vehicle->squad_index & 0xffff) * (long)sizeof(s_squad_datum));
			if (squad && !game_is_team_hostile(squad->team, actor->team))
				actor_reassign_squad_membership(actor_index, vehicle->squad_index_low);
			else if (driver)
			{
				if (actor->squad_index == NONE && actor->reassignment_squad_index != NONE)
					actor_reassign_squad_membership(actor_index, actor->reassignment_squad_index_low);
				if (actor->squad_index != NONE)
					squad_assign_vehicle(actor->squad_index, root_vehicle);
			}
			else
			{
				// A passenger friendly to the player team can stay with a player driver. Otherwise it leaves
				// its squad for an unassigned vehicle or requests exit from a hostile squad's
				// vehicle unless it occupies a boarding seat.
				s_unit_record *vehicle_operator = (s_unit_record *)object_get(vehicle->driver_index);
				if (vehicle_operator->controlling_player != NONE && !team_is_enemy(actor->team, k_ai_player_team))
					goto event;
				if (!squad)
					actor_reassign_squad_membership(actor_index, NONE);
				else
				{
					s_slot_object_view *unit = object_get(actor->unit_index);
					s_vehicle_tag_view *definition = (s_vehicle_tag_view *)g_tag_instances[object_get(unit->parent_index)->tag_index & 0xffff].bytes;
					if (!TEST_FIELD_BIT(definition->seats[unit->seat_index].flags.is_boarding_seat))
					{
						unit_request_by_type(actor->unit_index, _unit_request_vehicle_exit);
						goto done;
					}
				}
				goto event;
			}
		}

		// Visit each seat owner once to bring friendly riders into the driver's squad.
		if (driver)
		{
			s_object_seat seats[k_vehicle_seat_capacity];
			long previous = NONE;
			short seat_count = unit_get_seat_list(root_vehicle, seats, k_vehicle_seat_capacity);
			for (short i = 0; i < seat_count; ++i)
			{
				if (seats[i].object_index != previous)
				{
					previous = seats[i].object_index;
					s_unit_child_iterator iterator;
					iterator.object_index = previous;
					iterator.unit_index = NONE;
					iterator.seat_index = NONE;
					iterator.next_index = object_get(previous)->first_child_index;
					s_unit_record *unit;
					while ((unit = (s_unit_record *)attached_unit_iterator_next(&iterator)) != NULL)
					{
						if (unit->actor_index != NONE && unit->actor_index != actor_index && unit->parent_seat_index != NONE)
						{
							s_actor_view *other = actor_get(unit->actor_index);
							if (game_is_team_hostile(other->team, actor->team))
								unit_request_by_type(iterator.unit_index, _unit_request_vehicle_exit);
							else if (other->squad_index != actor->squad_index)
								actor_reassign_squad_membership(unit->actor_index, (word)actor->squad_index);
						}
					}
				}
			}
		}

// Only ordinary seats get the entry callout.
event:
		{
			s_slot_object_view *unit = object_get(actor->unit_index);
			if (unit->seat_index != NONE)
			{
				/* This is the tag of the whole vehicle, even if the seat is on an attached unit. */
				s_vehicle_tag_view *definition = (s_vehicle_tag_view *)g_tag_instances[vehicle->definition_index & 0xffff].bytes;
				if (!TEST_FIELD_BIT(definition->seats[unit->seat_index].flags.is_boarding_seat))
					ai_dialogue_request_actor_line(_line_entered_vehicle, actor_index, 0, root_vehicle, NONE);
			}
		}
done:
		// Forget the previous seat and clear the crouch request.
		actor->last_vehicle_index = NONE;
		actor->last_seat_index = NONE;
		actor->vehicle_memory_ticks = NONE;
		actor->was_vehicle_overturned = false;
		actor->vehicle_exit_delay_ticks = (short)real_to_long((real)g_game_time_globals->ticks_per_second * k_vehicle_exit_delay_seconds);
		actor = actor_get(actor_index);
		actor->is_crouching = false;
		actor->unit_action_requests &= ~k_actor_crouch_request_flag;
	}
}

// Waits for outstanding invitations before walking to the seat. Requests entry when close and
// facing the right way or after a second of continuous approach. Being stuck, an enemy rider, a failed
// reach check or no usable seat stops the attempt.
// @retail 0x1ba5c0
bool __stdcall actor_behavior_vehicle_enter_move(long actor_index, s_slot *slot, long joint_address)
{
	s_actor_view *actor = actor_get(actor_index);
	s_seat_selection *selection = &((s_vehicle_entry_slot *)slot)->selection;
	s_vehicle_entry_joint *element = (s_vehicle_entry_joint *)joint_address;
	// The volatile result matches the original's code.
	volatile bool result = true;
	if (selection->object_index == NONE || element->object_index == NONE)
	{
		result = false;
		return result;
	}
	if (actor->vehicle_index != NONE || (selection->flags & k_entry_hold_position_flag))
		return result;

	// Wait for the rest of the group to answer.
	if (element->state <= 0 &&
		(short)joint_count_invited_participants((joint_state *)element) != 0)
		return result;
	if (actor->stuck_flag || !vehicle_is_free_of_enemies(actor_index, element->object_index) ||
		!actor_vehicle_is_in_reach(actor_index, element->object_index, !(selection->flags & k_entry_check_range_flag),
			selection->near_radius, selection->far_radius, true))
	{
		result = false;
		return result;
	}

	// Recheck the seat before reserving it and turning toward the marker.
	s_seat_approach_result approach;
	if (!actor_update_seat_selection(actor_index, selection, false, element, &approach))
	{
		result = false;
		return result;
	}
	vehicle_set_seat_reservation(selection->object_index, selection->seat_index, true);
	selection->entry_direction = *(point3f *)&approach.direction;

	// A sustained approach can trigger entry even before the actor faces the marker.
	if (approach.approaching)
	{
		// Keep the increment on a short pointer so the load stays 16 bits.
		++*(short *)((byte *)selection + (long)offsetof(s_seat_selection, approach_ticks));
		if ((real)selection->approach_ticks * g_game_time_globals->seconds_per_tick >= k_seat_approach_seconds)
			goto submit_request;
	}
	else
		selection->approach_ticks = 0;
	if (approach.close && approach.facing)
	{
submit_request:
		s_unit_request request;
		request.type = _unit_request_vehicle_entry;
		request.vehicle_entry.object_index = selection->object_index;
		request.vehicle_entry.seat_index = selection->seat_index;
		request.vehicle_entry.skips_entry_animation = false;
		request.vehicle_entry.forces_seat_entry = false;
		result = unit_request_dispatch(actor->unit_index, &request);
	}
	else if (approach.close)
		actor_reset_movement_goal(actor_index);
	else if (actor->can_update_path)
	{
		// Aim for a detour or the seat itself and count failed goal assignments.
		s_path_node_position approach_point;
		long approach_sector_index;
		bool is_detour;
		bool has_goal;
		if (!vehicle_find_approach_point(actor_index, selection->object_index, &approach.point,
			&approach_point, &approach_sector_index, false, &is_detour))
			goto reset_attempts;
		has_goal = actor_set_point_goal(actor_index, &approach_point, approach_sector_index,
			is_detour ? NONE : selection->object_index, false);
		result = has_goal;
		if (has_goal)
		{
reset_attempts:
			selection->path_failure_count = 0;
		}
		else
		{
			++selection->path_failure_count;
			// Forced entry allows more retries.
			short maximum_failures = (selection->flags & k_entry_check_range_flag) ? k_entry_path_failures : k_forced_entry_path_failures;
			if ((short)selection->path_failure_count > maximum_failures)
			{
				result = false;
				actor_get(actor_index)->can_update_path = false;
			}
			else
				result = true;
		}
	}

	// Use the remaining path length when available, otherwise use straight-line distance.
	bool is_near_seat;
	if (actor_is_following_path(actor_index))
	{
		is_near_seat = k_near_seat_path_length > actor_get_remaining_path_length(actor_index);
		if (is_near_seat)
			selection->flags |= k_entry_near_seat_flag;
		else
			selection->flags &= ~k_entry_near_seat_flag;
		return result;
	}
	else
	{
		vector3f offset;
		vector3d_from_points3d(&actor->position, &approach.point, &offset);
		real square = offset.k * offset.k;
		square += offset.i * offset.i;
		square += offset.j * offset.j;
		is_near_seat = k_near_seat_distance_squared > square;
	}
	if (is_near_seat)
		selection->flags |= k_entry_near_seat_flag;
	else
		selection->flags &= ~k_entry_near_seat_flag;
	return result;
}
