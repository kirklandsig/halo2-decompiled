// @flags /O2 /arch:SSE /Gr
/* Boarding the vehicle of a target to attack it (behavior 0x50): when to try it, the choice of a boarding
   seat, the way there, and what the actor does once aboard. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "real_math_types.h"
#include "units.h"
#include "ai_actor.h"
#include "actor_path_movement.h"
#include "unit_requests.h"

/* The slot records the target's seat (seat_index) and the attacker's boarding seat
   (vehicle_seat_index). The actor sets boarding after the entry animation and requested
   after asking to move into the target's seat, even if the request fails. */
struct s_slot_vehicle_board
{
	s_slot_header header;
	long prop_index;
	long vehicle_index;
	short seat_index;
	short vehicle_seat_index;
	bool boarding;
	bool requested;
	bool can_approach_vertically;
	bool has_look_point;
	point3f unknown1c;
	byte unknown28[0x40 - 0x28];
};

/* The same state without the slot header. look_point holds a direction. */
struct s_slot_50_data
{
	long prop_index;
	long vehicle_index;
	short seat_index;
	short vehicle_seat_index;
	bool boarding;
	bool requested;
	bool can_approach_vertically;
	bool has_look_point;
	point3f look_point;
	byte unknown1c[0x34 - 0x1c];
};

/* The character's settings for boarding, as character_vehicle_settings_get returns them. Bit 0 of flags
   allows a vertical approach. */
struct s_character_vehicle
{
	byte flags;
	byte unknown01[3];
	real boarding_start_distance;
	real boarding_abort_distance;
	real maximum_boarding_speed;
};

/* a unit's tag and its seats */
struct s_vehicle_board_unit_tag
{
	byte unknown000[0x1c8];
	long seat_count;
	s_unit_seat_definition *seats;
};

long character_vehicle_settings_get(long index);
bool unit_animation_get_current_names(long object_index, long *first, long *second);
bool vehicle_has_boarding_seat(long actor_index, short seat_index, long object_index);

short __stdcall actor_behavior_vehicle_board_priority(long actor_index);
short __stdcall actor_behavior_vehicle_board_evaluate(long actor_index, s_slot *slot, bool active);
bool __stdcall actor_behavior_vehicle_board_start(long actor_index, s_slot *slot);
void __stdcall actor_behavior_vehicle_board_stop(long actor_index, s_slot *slot);
void __stdcall actor_behavior_release_prop(long actor_index, s_slot *slot, long index);
void __stdcall actor_behavior_release_object(long actor_index, s_slot *slot, long index);
bool __stdcall actor_behavior_vehicle_board_move(long actor_index, s_slot *slot);
void __stdcall actor_behavior_50_update48(long actor_index, s_slot *slot);

inline s_vehicle_board_unit_tag *vehicle_board_unit_tag_get(s_slot_object_view *unit)
{
	return (s_vehicle_board_unit_tag *)g_tag_instances[unit->tag_index & 0xffff].bytes;
}

/* the view of a prop's tracking data, or NULL */
inline s_prop_view_fields *vehicle_board_prop_view_get(long tracking_index)
{
	s_prop_view_fields *view = NULL;

	if (tracking_index != NONE)
	{
		byte *tracking = g_prop_trackings->data + (tracking_index & 0xffff) * 0x124;

		if (tracking)
			view = (s_prop_view_fields *)(tracking + 0x70);
	}
	return view;
}

// Priority 3 when the target rides in a vehicle that is near and slow enough and has a boarding seat the
// actor can take. An actor that cannot fire does so from any distance.
// @retail 0x1bf990
short __stdcall actor_behavior_vehicle_board_priority(long actor_index)
{
	short result = 0;
	s_actor_view *actor = actor_get(actor_index);

	if (!actor->avoids_vehicles && actor->prop_index != NONE && actor->vehicle_index == NONE && actor->unit_index != NONE)
	{
		s_character_vehicle *character = (s_character_vehicle *)character_vehicle_settings_get(actor->character_index);

		if (character)
		{
			s_prop_node_view *node = prop_node_get(actor->prop_index);

			if (node->state >= 1 && node->state <= 2 &&
				(!actor_can_fire(actor_index) || character->boarding_start_distance > node->distance))
			{
				s_prop_state_view *state = prop_node_state(node);

				if (prop_view_get_from_node((s_prop_node *)node) && state->vehicle_index != NONE)
				{
					s_slot_object_view *object = object_get(state->vehicle_index);

					if (length_sq3f(&object->velocity) < character->maximum_boarding_speed * character->maximum_boarding_speed)
					{
						s_slot_object_view *unit = object_get(node->object_index);

						if (unit->parent_index != NONE && vehicle_has_boarding_seat(actor_index, unit->seat_index, unit->parent_index))
							result = 3;
					}
				}
			}
		}
	}
	return result;
}

// Has the actor get off if it still sits in a boarding seat, at once when the normal way out is refused, but
// not while it changes to the target's seat.
// @retail 0x1bfc30
void __stdcall actor_behavior_vehicle_board_stop(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_object_view *unit = object_get(actor->unit_index);

	if (unit->parent_index != NONE && unit->seat_index != NONE)
	{
		s_vehicle_board_unit_tag *tag = vehicle_board_unit_tag_get(object_get(unit->parent_index));

		if (TEST_FIELD_BIT(tag->seats[unit->seat_index].flags.is_boarding_seat))
		{
			long first;
			long second = NONE;

			unit_animation_get_current_names(actor->unit_index, &first, &second);
			if (second != 0x50000c3 && !unit_request_by_type(actor->unit_index, 0x1d))
				unit_request_by_type(actor->unit_index, 0x1e);
		}
	}
}

// Requires the same target in state 1 or 2 or with threat level at least 5. On approach the target
// must stay seated and the vehicle may reach 1.2 times the boarding speed limit. Only actors able
// to fire check the abort distance. After the request, boarding ends if the target leaves its seat.
PRIVATE __forceinline word actor_behavior_vehicle_board_status(long actor_index, s_slot *slot, bool active)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_vehicle_board *state = (s_slot_vehicle_board *)slot;
	short result = g_actor_behavior_result_none;

	if (actor->prop_index == state->prop_index && state->vehicle_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_index);
		s_prop_view_fields *view = vehicle_board_prop_view_get(node->view_index);

		if (node->state >= 1 && node->state <= 2 || view && view->threat_level >= 5)
		{
			s_slot_object_view *unit;
			s_slot_object_view *target;
			bool seated;

			result = g_actor_behavior_result_continue;
			unit = object_get(actor->unit_index);
			target = object_get(node->object_index);
			seated = target->parent_index == state->vehicle_index && target->seat_index == state->seat_index;
			if (actor->vehicle_index == NONE)
			{
				state->boarding = false;
				if (seated)
				{
					s_character_vehicle *character = (s_character_vehicle *)character_vehicle_settings_get(actor->character_index);

					if (character && (!actor_can_fire(actor_index) || !(node->distance > character->boarding_abort_distance)))
					{
						s_prop_state_view *s_actor_object_observation = prop_node_state(node);

						if (prop_view_get_from_node((s_prop_node *)node) && s_actor_object_observation->vehicle_index != NONE)
						{
							s_slot_object_view *object = object_get(s_actor_object_observation->vehicle_index);
							real speed = character->maximum_boarding_speed * 1.2f;

							if (!(length_sq3f(&object->velocity) > speed * speed))
								return result;
						}
					}
				}
				actor_reset_movement_goal(actor_index);
				result = g_actor_behavior_result_none;
			}
			else if (unit->parent_index == state->vehicle_index && unit->seat_index == state->vehicle_seat_index)
			{
				if (state->boarding)
				{
					if (!seated && state->requested)
						result = g_actor_behavior_result_none;
				}
				else
				{
					long first;
					long second;

					if (unit_animation_get_current_names(actor->unit_index, &first, &second))
					{
						if (second != 0x5000049)
							state->boarding = true;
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

// Alert states 4 to 9, on foot or in a vehicle. The handler gets this mask at startup, as in the original.
long g_actor_behavior_vehicle_board_mask = 0x1ff0;

s_slot_handler_2 g_actor_behavior_vehicle_board =
{
	{
		0x50, 2, 0, -2, 0,
		actor_behavior_vehicle_board_priority, actor_behavior_vehicle_board_evaluate, actor_behavior_vehicle_board_start, actor_behavior_vehicle_board_stop, NONE, {0},
		0, actor_behavior_release_prop, actor_behavior_release_object, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_vehicle_board_move, 0, actor_behavior_50_update48
};
static c_slot_mask_initializer actor_vehicle_board_initialize_mask(g_actor_behavior_vehicle_board.head.mask, g_actor_behavior_vehicle_board_mask);

long character_movement_settings_get(long index);
short vehicle_choose_boarding_seat(long actor_index, long object_index, short seat_index, bool vertical);

// Chooses the boarding seat for the target's seat and fails without one. The approach is vertical if the
// character allows it and the actor flies or has bit 0x20 of its movement settings.
// @retail 0x1bfb10
bool __stdcall actor_behavior_vehicle_board_start(long actor_index, s_slot *slot)
{
    bool result = false;
    s_slot_vehicle_board *state = (s_slot_vehicle_board *)slot_state_get(slot);
    s_actor_view *actor = actor_get(actor_index);
    s_slot_object_view *unit = object_get(prop_node_get(actor->prop_index)->object_index);
    long vehicle_index = unit->parent_index;
    if (object_header_get(vehicle_index)->type == 1)
    {
        byte *movement = (byte *)character_movement_settings_get(actor->character_index);
        byte *boarding = (byte *)character_vehicle_settings_get(actor->character_index);
        bool vertical = (boarding[0] & 1) && (actor->is_flying || (movement && (movement[0] & 0x20)));
        short seat = vehicle_choose_boarding_seat(actor_index, vehicle_index, unit->seat_index, vertical);
        if (seat != NONE)
        {
            state->prop_index = actor->prop_index;
            state->vehicle_index = unit->parent_index;
            state->seat_index = unit->seat_index;
            state->vehicle_seat_index = seat;
            state->boarding = false;
            state->requested = false;
            state->has_look_point = false;
            state->can_approach_vertically = vertical;
            result = true;
        }
    }
    return result;
}

/* what actor_score_seat_approach reports about the way to a seat */
struct s_boarding_approach
{
    point3f point;
    vector3f direction;
    real field_18;
    bool is_close;
    bool is_facing_seat;
    bool field_1e;
};

struct s_seat_approach_result;
bool actor_score_seat_approach(long actor_index, long object_index, short seat_index, bool ignore_bonus,
    bool ignore_reserved, bool vertical, s_seat_approach_result *out);
bool __stdcall vehicle_find_approach_point(long actor_index, long object_index, point3f const *point,
    s_path_node_position *out_point, long *out_sector, bool vertical, bool *is_detour);
bool actor_set_direct_point_goal(long actor_index, s_path_node_position const *point, long target_index, bool can_pass_through);

// Requests entry when the actor is close and facing the boarding seat. Once aboard, the actor
// waits for the rest animation to request the target's seat (0x1f). On later returns to rest
// it requests a melee strike if the target is still seated.
// @retail 0x1bff80
bool __stdcall actor_behavior_vehicle_board_move(long actor_index, s_slot *slot)
{
    volatile bool result = true;
    s_actor_view *actor = actor_get(actor_index);
    long actor_unit_index = actor->unit_index;
    s_slot_object_view *unit = object_get(actor_unit_index);
    s_slot_50_data *state = (s_slot_50_data *)slot->local_variables;
    s_slot_object_view *target = object_get(prop_node_get(actor->prop_index)->object_index);
    if (state->boarding)
    {
        if (unit->parent_index == state->vehicle_index &&
            unit->seat_index == state->vehicle_seat_index)
        {
            bool is_target_seated = target->parent_index == state->vehicle_index &&
                target->seat_index == state->seat_index;
            long animation_mode;
            long animation_action;
            if (unit_animation_get_current_names(actor_unit_index, &animation_mode, &animation_action))
            {
                if (animation_action != 0x400000c)
                    return result;
                if (!state->requested)
                {
                    unit_request_by_type(actor_unit_index, 0x1f);
                    state->requested = true;
                    return result;
                }
                if (!is_target_seated)
                    return result;
                s_unit_request strike_request;
                strike_request.type = 0x1a;
                strike_request.melee_animation.animation_variant = 0;
                strike_request.melee_animation.has_melee_facing = false;
                if (unit_request_dispatch(actor_unit_index, &strike_request))
                    return result;
            }
            result = false;
        }
    }
    else if (actor->vehicle_index == NONE)
    {
        s_boarding_approach approach;
        if (actor_score_seat_approach(actor_index, state->vehicle_index, state->vehicle_seat_index,
            false, true, state->can_approach_vertically, (s_seat_approach_result *)&approach))
        {
            if (approach.is_close && approach.is_facing_seat)
            {
                s_unit_request entry_request;
                entry_request.type = 0x1c;
                entry_request.vehicle_entry.object_index = state->vehicle_index;
                entry_request.vehicle_entry.seat_index = state->vehicle_seat_index;
                entry_request.vehicle_entry.skips_entry_animation = false;
                entry_request.vehicle_entry.forces_seat_entry = false;
                if (!unit_request_dispatch(actor->unit_index, &entry_request))
                    result = false;
            }
            else
            {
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
                            has_path = actor_set_direct_point_goal(actor_index, &destination, is_detour ? NONE : state->vehicle_index, false);
                        else
                            has_path = actor_set_point_goal(actor_index, &destination, sector_index, is_detour ? NONE : state->vehicle_index, false);
                    }
                    if (!has_path && (actor->is_flying || *(short *)((byte *)actor + 0x5b4) >= 0x20))
                        result = false;
                }
                real x_offset = approach.point.x - actor->position.x;
                real y_offset = approach.point.y - actor->position.y;
                real distance_squared = x_offset * x_offset;
                distance_squared += y_offset * y_offset;
                if ((real)sqrt(distance_squared) < 1.5f)
                {
                    state->has_look_point = true;
                    state->look_point = *(point3f *)&approach.direction;
                }
                else
                    state->has_look_point = false;
            }
        }
    }
    return result;
}
