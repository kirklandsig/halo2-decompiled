// @flags /O2 /arch:SSE /Gr
/* What the ai does when an actor or a player gets into or out of a vehicle and when a vehicle's driver
   changes. It asks for dialogue, keeps seats for players and sorts out the squads and teams of the actors. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "actor_datum.h"
#include "unit_record.h"
#include "globals.h"
#include "slot_handler.h"
#include "ai_dialogue_requests.h"
#include "object_surface_lighting.h"
#include "ai_vehicle_events.h"
#include "ai.h"
#include "x87_round.h"
#include "actor_unit_management.h"
#include "squad_management.h"
#include "dynamic_firing_points.h"
#include "vehicle_overturn_test.h"
#include "actor_state_and_controls.h"

/* a player (0x21c bytes, g_player_records) */
struct s_ai_event_player
{
	byte unknown000[0x2c];
	long unit_index;
	byte unknown030[0x21c - 0x30];
};

/* a seat of a unit definition (0xb0 bytes) */
struct s_ai_event_seat
{
	dword flag0 : 1;
	dword flag1 : 1;
	dword flag2 : 1;
	dword flag3 : 1;
	dword flag4 : 1;
	dword flag5 : 1;
	dword flag6 : 1;
	dword flag7 : 1;
	dword flag8 : 1;
	dword flag9 : 1;
	dword flag10 : 1;
	dword is_boarding_seat : 1;
	dword unknown : 20;
	byte unknown04[0xb0 - 0x4];
};

struct s_ai_event_unit_definition
{
	byte unknown000[0x1cc];
	s_ai_event_seat *seats;
};

// Requests a line when the actor begins to get out of its vehicle.
// @retail 0x1bba20
void ai_actor_vehicle_exit_started(long actor_index)
{
	if (g_ai_shared_state->active)
	{
		s_actor_view *actor = actor_get(actor_index);

		if (actor->unit_index != NONE)
			vocalization_request(0x69, actor->unit_index, actor_get(actor_index)->vehicle_index, NONE, NONE, NULL);
	}
}

/* Clears the player's reservation on entry. Only an occupied seat without the boarding flag
   prompts a request for dialogue (0x66). */
// @retail 0x1bbc00
void ai_player_vehicle_entered(long player_index, long vehicle_index)
{
	if (g_ai_shared_state->active)
	{
		s_ai_event_player *player = (s_ai_event_player *)(g_player_records->data + (player_index & 0xffff) * sizeof(s_ai_event_player));
		s_ai_player *ai_player = ai_player_get(player_index);
		long unit_index;
		short seat_index;

		if (ai_player)
		{
			ai_player->unit_index = NONE;
			ai_player->reserved_seat_index = NONE;
			ai_player->seat_reservation_ticks = 0;
		}
		unit_index = player->unit_index;
		s_slot_object_view *unit = object_get(unit_index);
		seat_index = *(volatile short *)&unit->seat_index;
		if (seat_index != NONE)
		{
			s_ai_event_unit_definition *definition = (s_ai_event_unit_definition *)g_tag_instances[object_get(vehicle_index)->tag_index & 0xffff].bytes;

			if (!TEST_FIELD_BIT(definition->seats[seat_index].is_boarding_seat))
				vocalization_request(0x66, unit_index, vehicle_index, NONE, NONE, NULL);
		}
	}
}

// Keeps the seat of a player who has got out for ten seconds, which run only while the player is away from
// the vehicle, and makes the actors still aboard pay attention to the player for two seconds.
// @retail 0x1bbcc0
void ai_player_vehicle_exited(long player_index, long vehicle_index, long seat_index)
{
	if (g_ai_shared_state->active)
	{
		s_ai_player *player = ai_player_get(player_index);
		long player_slot = NONE;

		for (long i = 0; i < MAXIMUM_AI_PLAYERS; i++)
		{
			if (g_ai_player_records[i].player_index == player_index)
			{
				player_slot = i;
				break;
			}
		}
		if (player)
		{
			real time;
			long ticks;
			s_object_child_iterator iterator;

			player->unit_index = vehicle_index;
			player->reserved_seat_index = (short)seat_index;
			time = (real)g_game_time_globals->ticks_per_second * 10.0f;
			ticks = real_to_long(time);
			player->seat_reservation_ticks = (short)ticks;

			unit_rider_iterator_begin(&iterator, vehicle_index);
			while (unit_rider_iterator_next(&iterator))
			{
				s_slot_object_view *child = object_get(iterator.child_index);

				if (child->actor_index != NONE)
				{
					s_actor_view *actor = actor_get(child->actor_index);

					actor->attention_player_index = (short)player_slot;
					time = (real)g_game_time_globals->ticks_per_second * 2.0f;
					ticks = real_to_long(time);
					actor->player_attention_ticks = (short)ticks;
					actor->player_attention_loss_ticks = 0;
				}
			}
		}
	}
}

// On exit, remember the seat and vehicle for 15 seconds. Unless the vehicle is an unattached
// fixed gun (movement class 6), return to the former squad (+0x28) if the character requests it
// for this vehicle or a squad area is less than 3 world units away.
// @retail 0x1bba70
void ai_actor_vehicle_exited(long actor_index, long vehicle_index, long seat_index)
{
    if (g_ai_shared_state->active)
    {
        s_actor_view *actor = actor_get(actor_index);
        s_vehicle_record *vehicle = (s_vehicle_record *)object_get(vehicle_index);
        long tag_index = vehicle->definition_index;
        byte *definition = (byte *)g_tag_instances[tag_index & 0xffff].bytes;
        if (*(short *)(definition + 0x1f0) != 6 || vehicle->parent_index != NONE)
        {
            s_tag_element *entry = actor_get_character_vehicle_entry(actor_index, tag_index);
            if (entry && (entry->flags_low & 1) && actor->reassignment_squad_index != NONE)
                actor_reassign_squad_membership(actor_index, (short)actor->reassignment_squad_index);
            else
            {
                real distance = 3.4028234663852886e+38f;
                if (actor->reassignment_squad_index != NONE)
                    distance = squad_get_nearest_area_distance(actor->reassignment_squad_index, actor_index, 0);
                if (actor->reassignment_squad_index != NONE && distance < 3.0f)
                    actor_reassign_squad_membership(actor_index, (short)actor->reassignment_squad_index);
                else
                {
                    // A nearby vehicle squad area keeps the current assignment. Otherwise set the
                    // search flag (+0x3c) so actor_update_squad_reassignment tries after 10 seconds (+0x2c).
                    long squad_index = vehicle->squad_index;
                    if (squad_index == NONE || !(3.0f > squad_get_nearest_area_distance(squad_index, actor_index, 0)))
                    {
                        *((byte *)actor + 0x3c) = true;
                        actor->reassignment_ticks = g_game_time_globals->ticks_per_second * 10;
                        dynamic_firing_points_set_owner(actor_index, vehicle_index);
                    }
                }
            }
        }
        if (!*((byte *)actor + 0x3c))
            actor->reassignment_squad_index = NONE;
        actor->last_seat_index = (short)seat_index;
        actor->last_vehicle_index = vehicle_index;
        actor->vehicle_memory_ticks = g_game_time_globals->ticks_per_second * 15;
        actor->was_vehicle_overturned = vehicle_is_overturned(vehicle_index);
        actor = actor_get(actor_index);
        *((byte *)actor + 0x5d4) = false;
        actor->unit_action_requests &= ~1;
    }
}

// Gives the units mounted on a vehicle, but not its riders, actors on the team of the new driver if their tag
// names a character (+0x138). Actors of another team are released first. Without a driver (+0x248) all are
// released.
// @retail 0x1bbdf0
void ai_vehicle_driver_changed(long object_index)
{
    if (g_ai_shared_state->active)
    {
        s_slot_object_view *parent = object_get(object_index);
        long child_index = ((s_object_common_datum *)parent)->first_child_index;
        while (child_index != NONE)
        {
            s_slot_object_view *child = object_get(child_index);
            if (((1 << *((char *)child + 0xaa)) & k_object_unit_mask) && child->seat_index == NONE)
            {
                byte *definition = g_tag_instances[child->tag_index & 0xffff].bytes;
                if (*(long *)(definition + 0x138) != NONE)
                {
                    long owner_index = ((s_unit_record *)parent)->driver_index;
                    if (owner_index != NONE)
                    {
                        s_slot_object_view *owner = object_get(owner_index);
                        long actor_index = child->actor_index;
                        if (actor_index != NONE && actor_get(actor_index)->team != *(short *)((byte *)owner + 0x138))
                            actor_release_and_unlink(actor_index, 0);
                        if (child->actor_index == NONE)
                        {
                            child_index = actor_initialize_unit_controller(*(long *)(definition + 0x138), NONE, child_index, false);
                            if (child_index != NONE)
                            {
                                actor_change_activation(child_index, true);
                                actor_assign_allegiance(child_index, *(short *)((byte *)owner + 0x138));
                            }
                        }
                    }
                    else if (child->actor_index != NONE)
                        actor_release_and_unlink(child->actor_index, 0);
                }
            }
            child_index = ((s_object_common_datum *)child)->next_sibling_index;
        }
    }
}
