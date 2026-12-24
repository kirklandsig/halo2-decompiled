// @flags /O2 /arch:SSE /Gr
/* Behaviors of actors in vehicles: getting out on their own (triggers 0x5b and 0x5c), halting for a friendly
   player (0x5a), fetching an ally on foot (0x59) and driving in combat (0x51). */

#include "base_definitions.h"
#include "slot_handler.h"
#include "firing_position_ownership.h"
#include "actor_movement_goals.h"
#include "units.h"
#include "data_array.h"
#include "object_surface_lighting.h"
#include "actor_firing_position_request.h"
#include "actor_shared_records.h"

bool actor_vehicle_seat_is_reserved(long actor_index, long object_index, short seat_index, bool ignore_reserved);

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);
bool unit_request_by_type(long unit_index, long type);
real point_to_segment_distance_squared(point3f const *b, point3f const *a, vector3f const *d);

/* what the halt keeps in its slot */
struct s_slot_5a
{
	s_slot_header header;
	long prop_index;
	byte unknown10[0x40 - 0x10];
};

void actor_reset_movement_goal(long index);

static __forceinline long real_to_long(real value);

short __stdcall actor_behavior_vehicle_exit_trigger(long actor_index, s_slot *slot);
short __stdcall actor_behavior_vehicle_escape_trigger(long actor_index, s_slot *slot);
short __stdcall actor_behavior_vehicle_collect_priority(long actor_index);
short __stdcall actor_behavior_vehicle_collect_evaluate(long actor_index, s_slot *slot, s_slot *next);
bool __stdcall actor_behavior_vehicle_collect_start(long actor_index, s_slot *slot);
void __stdcall actor_behavior_release_object(long actor_index, s_slot *slot, long index);
void __stdcall actor_behavior_release_prop(long actor_index, s_slot *slot, long index);
bool __stdcall actor_behavior_vehicle_collect_move(long actor_index, s_slot *slot);
bool __stdcall actor_behavior_vehicle_combat_move(long actor_index, s_slot *slot);
void __stdcall actor_behavior_vehicle_combat_tick(long actor_index, s_slot *slot);

// Skips scripted actors and boarding seats. In a vehicle with neither a driver nor an actor of its
// own, requests exit below 10% body vitality or in the path of a projectile (2) or exploding wreck (4).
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
		if (*(long *)((byte *)vehicle + 0x248) == NONE && vehicle->actor_index == NONE)
		{
			if ((actor->hazard_type == 2 || actor->hazard_type == 4) && prop_node_get(actor->hazard_prop_index)->state >= 1)
			{
				vector3f direction;
				point3f const *end = (point3f *)actor->predicted_hazard_position;
				point3f const *start = &actor->hazard_position;
				direction.i = end->x - start->x;
				direction.j = end->y - start->y;
				direction.k = end->z - start->z;
				real radius = actor->hazard_radius;
				if (point_to_segment_distance_squared(&actor->position, start, &direction) < radius * radius)
					goto trigger;
			}
			if (vehicle->body_vitality < 0.1f)
				goto trigger;
		}
		if (actor->hazard_type == 2)
		{
			s_slot_object_view *object = (s_slot_object_view *)object_try_get(actor->hazard_object_index, NONE);
			if (object && (object->parent_index == actor->unit_index || object->parent_index == vehicle_index))
				goto trigger;
		}
	}
	goto done;
trigger:
	unit_request_by_type(actor->unit_index, 0x1d);
done:
	return g_actor_behavior_result_none;
}

/* what fetching an ally keeps in its slot */
struct s_slot_59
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

inline real distance3d_fast(point3f const *a, point3f const *b)
{
	real i = a->x - b->x;
	real j = a->y - b->y;
	real k = a->z - b->z;

	return (real)sqrt(j * j + (i * i + k * k));
}

void actor_update_path_location(long actor_index);

// Priority 3 if the actor is not hostile to team 1 and has paid attention to a player for
// more than two seconds.
// @retail 0x1bc420
short __stdcall actor_behavior_vehicle_halt_priority(long actor_index)
{
	short result = 0;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->team == 1 || !team_is_enemy(actor->team, 1))
	{
		if (actor->attention_player_index != NONE)
		{
			if (actor->player_attention_ticks > real_to_long(g_game_time_globals->ticks_per_second * 2.0f))
				result = 3;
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

	if (actor->team == 1 || !team_is_enemy(actor->team, 1))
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
	s_slot_5a *state = (s_slot_5a *)slot;
	short result = g_actor_behavior_result_continue;

	if (state->prop_index == NONE || actor_get(actor_index)->attention_player_index == NONE)
		result = g_actor_behavior_result_none;
	return result;
}

// Finds the nearest actor of the actor's group that is not in a vehicle, except ignore_index, or NONE.
// @retail 0x1bc5d0
long actor_find_nearest_ally_afoot(long actor_index, long ignore_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long result = NONE;

	if (actor->clump_object_index != NONE)
	{
		real best_distance = 3.4028235e38f;
		s_clump_member_iterator iterator;
		iterator.next_index = element_502420_get(actor->clump_object_index)->first_actor_index;
		s_actor_view *other;

		while ((other = element_502420_member_next(&iterator)) != NULL)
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

// Priority 3 when nobody sits in a weapon seat of the actor's vehicle and at least one of them is free and
// not reserved, so that a gunner is worth fetching. The local refused counts those free seats. An actor alone
// in its group fetches nobody.
// @retail 0x1bc6d0
short __stdcall actor_behavior_vehicle_collect_priority(long actor_index)
{
	short result = 0;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->clump_object_index == NONE)
		return 0;

	if (element_502420_get(actor->clump_object_index)->member_count > 1)
	{
		s_object_seat seats[0x40];
		short occupied = 0;
		short refused = 0;
		short seat_count;
		{
			short seats_listed = 0;

			unit_collect_seats(actor->vehicle_index, seats, &seats_listed, 0x40);
			seat_count = seats_listed;
		}
		for (short i = 0; i < seat_count; i++)
		{
			s_unit_seat_definition *definition = seats[i].definition;

			if (!TEST_FIELD_BIT(definition->flags.is_boarding_seat))
			{
				bool wanted = TEST_FIELD_BIT(definition->flags.controls_weapon);

				if (unit_seat_find_seated_child(seats[i].object_index, seats[i].seat_index) != NONE)
				{
					if (wanted)
						occupied++;
				}
				else if (!actor_vehicle_seat_is_reserved(actor_index, seats[i].object_index, seats[i].seat_index, false) && wanted)
				{
					refused++;
				}
			}
		}
		if (occupied == 0 && refused > 0)
			result = 3;
	}
	return result;
}

// Chooses the nearest ally on foot to drive to. Fails when there is none.
// @retail 0x1bc810
bool __stdcall actor_behavior_vehicle_collect_start(long actor_index, s_slot *slot)
{
	s_slot_59 *state = (s_slot_59 *)slot;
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
	s_slot_59 *state = (s_slot_59 *)slot;
	bool result = true;

	if (state->ally_index == NONE)
		return false;
	if (actor_get(actor_index)->can_update_path)
	{
		s_actor_view *other = actor_get(state->ally_index);

		state->has_started_approach = true;
		actor_update_path_location(state->ally_index);
		if (other->location.sector_index != NONE)
		{
			result = actor_set_point_goal(actor_index, &other->location.point, other->location.sector_index, NONE, false);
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
		actor->aiming_mode = 2;
		actor->aiming_direction_type = 0;
	}
}

// Priority 3 when the target has a perception priority of 2 or more.
// @retail 0x1bca60
short __stdcall actor_behavior_vehicle_combat_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = 0;

	if (actor->prop_index != NONE && prop_node_get(actor->prop_index)->perception_priority >= 2)
		result = 3;
	return result;
}

// On arrival, adds the actor's position to its recent ones. The local moving is true once the actor has
// arrived.
// @retail 0x1bcc10
void __stdcall actor_behavior_vehicle_combat_tick(long actor_index, s_slot *slot)
{
	bool moving = actor_get(actor_index)->route_status == 2;
	s_actor_view *actor = actor_get(actor_index);

	if (moving)
		actor_remember_firing_position(actor_index, actor->claimed_firing_position, false);
}

bool actor_is_following_path(long actor_index);
real actor_get_remaining_path_length(long actor_index);
real actor_get_arrival_radius(long actor_index);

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
		request.type = 0;
		if (actor->steering_mode == 4 || actor->steering_mode == 5)
			request.prefers_forward_positions = true;
		if (!REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none) &&
			(!actor_is_following_path(actor_index) || actor_get_remaining_path_length(actor_index) < actor_get_arrival_radius(actor_index) * 2.0f))
		{
			actor_remember_firing_position(actor_index, actor->claimed_firing_position, false);
		}
		else
		{
			*((bool *)&request + 0x692) = true;
			*(s_reference *)((byte *)&request + 0x694) = actor->claimed_firing_position;
		}
		byte *scratch = ai_scratch_buffer_get();
		long other_index;
		bool unknown;
		s_reference reference = firing_position_search_with_fallback((s_prop_search *)&request, actor_index, NULL, &other_index, scratch, &unknown);
		if (REFERENCE_EQUAL(reference, g_firing_position_none))
		{
			result = false;
		}
		else
		{
			s_reference found = reference;
			reference = actor_adopt_firing_position(actor_index, found, other_index, scratch, unknown, true);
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

	actor->aiming_mode = 3;
	actor->aiming_direction_type = 2;
	actor->can_pass_through = true;
	actor->wants_to_fire = true;
}

// Alert states 1 to 9, riding along. The handler gets this mask at startup, as in the original.
long g_actor_behavior_vehicle_exit_trigger_mask = 0x13fe;

s_slot_handler_0 g_actor_behavior_vehicle_exit =
{
	0x5b, 0, 0, -2, 0, actor_behavior_vehicle_exit_trigger
};
static c_slot_mask_initializer actor_vehicle_exit_initialize_mask(g_actor_behavior_vehicle_exit.mask, g_actor_behavior_vehicle_exit_trigger_mask);

// Alert states 1 to 9, driving or riding along. The handler gets this mask at startup, as in the original.
long g_actor_behavior_vehicle_escape_trigger_mask = 0x1bfe;

s_slot_handler_0 g_actor_behavior_vehicle_escape =
{
	0x5c, 0, 0, -2, 0, actor_behavior_vehicle_escape_trigger
};
static c_slot_mask_initializer actor_vehicle_escape_initialize_mask(g_actor_behavior_vehicle_escape.mask, g_actor_behavior_vehicle_escape_trigger_mask);

s_slot_handler_2 g_actor_behavior_vehicle_halt =
{
	{
		0x5a, 2, 0xbff, -2, 0,
		actor_behavior_vehicle_halt_priority, actor_behavior_vehicle_halt_evaluate, actor_behavior_vehicle_halt_start, slot_proc_nothing, NONE, {0},
		0, actor_behavior_release_prop, 0, 0, 0, 0, 0
	},
	(t_slot_proc)slot_start_true, 0, slot_proc_nothing
};

s_slot_handler_2 g_actor_behavior_vehicle_collect =
{
	{
		0x59, 2, 0xbff, -2, 0,
		actor_behavior_vehicle_collect_priority, (t_slot_evaluate)actor_behavior_vehicle_collect_evaluate, actor_behavior_vehicle_collect_start, 0, NONE, {0},
		actor_behavior_release_object, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_vehicle_collect_move, 0, actor_behavior_vehicle_collect_control
};

// Alert states 7 to 9, driving. The handler gets this mask at startup, as in the original.
long g_actor_behavior_vehicle_combat_mask = 0xb80;

s_slot_handler_2 g_actor_behavior_vehicle_combat =
{
	{
		0x51, 2, 0, -2, 0,
		actor_behavior_vehicle_combat_priority, actor_behavior_evaluate_continue, 0, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_vehicle_combat_move, actor_behavior_vehicle_combat_tick, actor_behavior_vehicle_combat_control
};
static c_slot_mask_initializer actor_vehicle_combat_initialize_mask(g_actor_behavior_vehicle_combat.head.mask, g_actor_behavior_vehicle_combat_mask);

s_ai_player *ai_player_get(long player_index);
short ai_player_index_get(long player_index);
long vehicle_get_steering_unit(long object_index);
short vehicle_find_driver_seat(long object_index, long *seat_object_index);
bool vehicle_gun_can_face_prop(long object_index, long prop_index);
point3f *object_get_world_position(long object_index, point3f *result);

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
        byte *tag = g_tag_instances[object_get(actor->vehicle_index)->tag_index & 0xffff].bytes;
        /* Movement class 6 identifies a fixed gun. */
        bool special;
        if (*(short *)(tag + 0x1f0) == 6 && actor->is_gunner)
            special = true;
        else
        {
            special = false;
            if (vehicle_get_steering_unit(actor->vehicle_index) != NONE)
                goto done;
            long seat_object = NONE;
            short seat = vehicle_find_driver_seat(actor->vehicle_index, &seat_object);
            allow_exit = true;
            if (!team_is_enemy(actor->team, 1))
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
                        if (player->unit_index == seat_object && *(short *)((byte *)player + 8) == seat &&
                            *(short *)((byte *)player + 0xa) > 0)
                            goto done;
                        if (actor->attention_player_index == player_index)
                            goto done;
                    }
                    long unit_index = *(long *)((byte *)iterator.datum + 0x2c);
                    if (unit_index != NONE)
                    {
                        point3f vehicle_point;
                        point3f unit_point;
                        object_get_world_position(actor->vehicle_index, &vehicle_point);
                        object_get_world_position(unit_index, &unit_point);
                        real x = unit_point.x - vehicle_point.x;
                        real y = unit_point.y - vehicle_point.y;
                        real z = unit_point.z - vehicle_point.z;
                        if (x * x + y * y + z * z < 6.25f)
                        {
                            short minimum = (short)real_to_long((real)g_game_time_globals->ticks_per_second * 3.0f);
                            if (*(short *)actor->vehicle_exit_delay_ticks < minimum)
                                *(short *)actor->vehicle_exit_delay_ticks = minimum;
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
            if (actor->alert_state >= 3)
            {
                short minimum = (short)real_to_long((real)g_game_time_globals->ticks_per_second * 10.0f);
                if (*(short *)actor->vehicle_exit_delay_ticks < minimum)
                    *(short *)actor->vehicle_exit_delay_ticks = minimum;
                allow_exit = false;
            }
            else
                allow_exit = true;
        }
        // A fixed gunner leaves immediately if the gun cannot face a target in state 1 or 2.
        if (special && actor->prop_index != NONE)
        {
            s_prop_node_view *prop = prop_node_get(actor->prop_index);
            if (prop->state >= 1 && prop->state <= 2 && !vehicle_gun_can_face_prop(actor->vehicle_index, actor->prop_index))
            {
                *(short *)actor->vehicle_exit_delay_ticks = 0;
                allow_exit = true;
            }
        }
        if (allow_exit && *(short *)actor->vehicle_exit_delay_ticks <= 0)
            unit_request_by_type(actor->unit_index, 0x1d);
    }
done:
    return g_actor_behavior_result_none;
}
