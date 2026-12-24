// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "slot_handler.h"
#include "real_math_types.h"
#include "units.h"
#include "ai_actor.h"
#include "actor_path_movement.h"
#include "unit_requests.h"

/* slot type 0x50: boarding a vehicle; handler g_actor_behavior_vehicle_board */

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

/* s_slot_vehicle_board without the slot header: the slot's data block (s_slot::unknownc),
   fields by block offset */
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

/* the block of the actor's character tag character_vehicle_settings_get returns */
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

// Returns the priority for boarding the target's vehicle when it is near and slow enough.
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

// Has the actor get off again if it still sits in a boarding seat.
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

PRIVATE __forceinline word actor_behavior_vehicle_board_status(long arg_0, s_slot *arg_1, bool arg_2)
{
	s_actor_view *actor = actor_get(arg_0);
	s_slot_vehicle_board *state = (s_slot_vehicle_board *)arg_1;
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

					if (character && (!actor_can_fire(arg_0) || !(node->distance > character->boarding_abort_distance)))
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
				actor_reset_movement_goal(arg_0);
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

// Returns whether the boarding goes on or is over.
// @retail 0x1bfd00
short __stdcall actor_behavior_vehicle_board_evaluate(long actor_index, s_slot *slot, bool active)
{
	return (short)actor_behavior_vehicle_board_status(actor_index, slot, active);
}

long g_actor_behavior_vehicle_board_mask = 0x1ff0;

// retail sets mask at start-up from the constant at g_actor_behavior_vehicle_board_mask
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

// Chooses the boarding seat beside the target and notes the target, its vehicle and its seat.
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
bool actor_score_seat_approach(long arg_0, long arg_1, short arg_2, bool arg_3,
    bool arg_4, bool arg_5, s_seat_approach_result *arg_6);
bool __stdcall vehicle_find_approach_point(long arg_0, long arg_1, point3f const *arg_2,
    s_path_node_position *arg_3, long *arg_4, bool arg_5, bool *arg_6);
bool actor_set_direct_point_goal(long arg_0, s_path_node_position const *arg_1, long arg_2, bool arg_3);

// Brings the actor to the boarding seat, and once aboard throws the rider out or strikes.
// @retail 0x1bff80
bool __stdcall actor_behavior_vehicle_board_move(long arg_0, s_slot *arg_1)
{
    volatile bool local_5 = true;
    s_actor_view *local_0 = actor_get(arg_0);
    long local_2 = local_0->unit_index;
    s_slot_object_view *local_3 = object_get(local_2);
    s_slot_50_data *local_1 = (s_slot_50_data *)arg_1->local_variables;
    s_slot_object_view *local_4 = object_get(prop_node_get(local_0->prop_index)->object_index);
    if (local_1->boarding)
    {
        if (local_3->parent_index == local_1->vehicle_index &&
            local_3->seat_index == local_1->vehicle_seat_index)
        {
            bool local_6 = local_4->parent_index == local_1->vehicle_index &&
                local_4->seat_index == local_1->seat_index;
            long local_7;
            long local_8;
            if (unit_animation_get_current_names(local_2, &local_7, &local_8))
            {
                if (local_8 != 0x400000c)
                    return local_5;
                if (!local_1->requested)
                {
                    unit_request_by_type(local_2, 0x1f);
                    local_1->requested = true;
                    return local_5;
                }
                if (!local_6)
                    return local_5;
                s_unit_request local_9;
                local_9.type = 0x1a;
                local_9.melee_animation.animation_variant = 0;
                local_9.melee_animation.has_melee_facing = false;
                if (unit_request_dispatch(local_2, &local_9))
                    return local_5;
            }
            local_5 = false;
        }
    }
    else if (local_0->vehicle_index == NONE)
    {
        s_boarding_approach local_10;
        if (actor_score_seat_approach(arg_0, local_1->vehicle_index, local_1->vehicle_seat_index,
            false, true, local_1->can_approach_vertically, (s_seat_approach_result *)&local_10))
        {
            if (local_10.is_close && local_10.is_facing_seat)
            {
                s_unit_request local_11;
                local_11.type = 0x1c;
                local_11.vehicle_entry.object_index = local_1->vehicle_index;
                local_11.vehicle_entry.seat_index = local_1->vehicle_seat_index;
                local_11.vehicle_entry.skips_entry_animation = false;
                local_11.vehicle_entry.forces_seat_entry = false;
                if (!unit_request_dispatch(local_0->unit_index, &local_11))
                    local_5 = false;
            }
            else
            {
                if (local_0->can_update_path)
                {
                    bool local_12;
                    s_path_node_position local_13;
                    long local_14;
                    bool local_15 = vehicle_find_approach_point(arg_0, local_1->vehicle_index, &local_10.point,
                        &local_13, &local_14, local_1->can_approach_vertically, &local_12);
                    if (local_15)
                    {
                        if (local_1->can_approach_vertically)
                            local_15 = actor_set_direct_point_goal(arg_0, &local_13, local_12 ? NONE : local_1->vehicle_index, false);
                        else
                            local_15 = actor_set_point_goal(arg_0, &local_13, local_14, local_12 ? NONE : local_1->vehicle_index, false);
                    }
                    if (!local_15 && (local_0->is_flying || *(short *)((byte *)local_0 + 0x5b4) >= 0x20))
                        local_5 = false;
                }
                real local_17 = local_10.point.x - local_0->position.x;
                real local_18 = local_10.point.y - local_0->position.y;
                real distance_squared = local_17 * local_17;
                distance_squared += local_18 * local_18;
                if ((real)sqrt(distance_squared) < 1.5f)
                {
                    local_1->has_look_point = true;
                    local_1->look_point = *(point3f *)&local_10.direction;
                }
                else
                    local_1->has_look_point = false;
            }
        }
    }
    return local_5;
}
