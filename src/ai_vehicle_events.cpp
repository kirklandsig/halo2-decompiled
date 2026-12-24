// @flags /O2 /arch:SSE /Gr
/* What the ai does when an actor or a player gets into or out of a vehicle and when a vehicle's driver
   changes. It asks for dialogue, keeps seats for players and sorts out the squads and teams of the actors. */

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "ai_dialogue_requests.h"
#include "object_surface_lighting.h"

s_ai_player *ai_player_get(long player_index);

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

// Has the actor speak when it begins to get out of its vehicle.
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

/* Gives up the seat kept for a player who has got into a vehicle and asks for a line of dialogue (0x66),
   unless the player boarded it by force. */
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

static __forceinline long real_to_long(real value);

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
					*(short *)actor->player_attention_loss_ticks = 0;
				}
			}
		}
	}
}

void actor_reassign_squad_membership(long actor_index, short squad_index);
real squad_get_nearest_area_distance(long squad_index, long actor_index, short mode);
void dynamic_firing_points_set_owner(long actor_index, long owner_index);
__declspec(noinline) bool vehicle_is_overturned(long object_index);

// Finds a squad for an actor that has got out of a vehicle. It goes back to the squad it came from (+0x28) if
// its character says so for this vehicle or if that squad has an area within 3 world units. If not, it stays
// with the vehicle's squad when that has an area within 3, or else waits ten seconds (+0x2c) and then joins a
// squad nearby (+0x3c, actor_update_squad_reassignment). A fixed gun (movement class 6) that is attached to
// nothing changes no squads. The actor remembers the vehicle and the seat for 15 seconds.
// @retail 0x1bba70
void ai_actor_vehicle_exited(long actor_index, long vehicle_index, long seat_index)
{
    if (g_ai_shared_state->active)
    {
        s_actor_view *actor = actor_get(actor_index);
        byte *vehicle = (byte *)object_get(vehicle_index);
        long tag_index = *(long *)vehicle;
        byte *definition = (byte *)g_tag_instances[tag_index & 0xffff].bytes;
        if (*(short *)(definition + 0x1f0) != 6 || *(long *)(vehicle + 0x14) != NONE)
        {
            s_tag_element *entry = actor_get_character_vehicle_entry(actor_index, tag_index);
            if (entry && (*(byte *)((byte *)entry + 0x10) & 1) && *(long *)((byte *)actor + 0x28) != NONE)
                actor_reassign_squad_membership(actor_index, (short)*(long *)((byte *)actor + 0x28));
            else
            {
                real distance = 3.4028234663852886e+38f;
                if (*(long *)((byte *)actor + 0x28) != NONE)
                    distance = squad_get_nearest_area_distance(*(long *)((byte *)actor + 0x28), actor_index, 0);
                if (*(long *)((byte *)actor + 0x28) != NONE && distance < 3.0f)
                    actor_reassign_squad_membership(actor_index, (short)*(long *)((byte *)actor + 0x28));
                else
                {
                    long squad_index = *(long *)(vehicle + 0x3a0);
                    if (squad_index == NONE || !(3.0f > squad_get_nearest_area_distance(squad_index, actor_index, 0)))
                    {
                        *((byte *)actor + 0x3c) = true;
                        *(short *)((byte *)actor + 0x2c) = g_game_time_globals->ticks_per_second * 10;
                        dynamic_firing_points_set_owner(actor_index, vehicle_index);
                    }
                }
            }
        }
        if (!*((byte *)actor + 0x3c))
            *(long *)((byte *)actor + 0x28) = NONE;
        actor->last_seat_index = (short)seat_index;
        actor->last_vehicle_index = vehicle_index;
        *(short *)actor->vehicle_memory_ticks = g_game_time_globals->ticks_per_second * 15;
        actor->was_vehicle_overturned = vehicle_is_overturned(vehicle_index);
        actor = actor_get(actor_index);
        *((byte *)actor + 0x5d4) = false;
        *(dword *)((byte *)actor + 0x810) &= ~1;
    }
}

void __stdcall actor_release_and_unlink(long actor_index, bool value);
long __stdcall actor_initialize_unit_controller(long entry_index, long squad_index, long unit_index, bool flag);
bool actor_change_activation(long actor_index, bool active);
void actor_assign_allegiance(long actor_index, short team);

// Gives the units mounted on a vehicle, but not its riders, actors on the team of the new driver if their tag
// names a character (+0x138). Actors of another team are released first. Without a driver (+0x248) all are
// released.
// @retail 0x1bbdf0
void ai_vehicle_driver_changed(long object_index)
{
    if (g_ai_shared_state->active)
    {
        s_slot_object_view *parent = object_get(object_index);
        long child_index = *(long *)((byte *)parent + 0x10);
        while (child_index != NONE)
        {
            s_slot_object_view *child = object_get(child_index);
            if (((1 << *((char *)child + 0xaa)) & 3) && child->seat_index == NONE)
            {
                byte *definition = g_tag_instances[child->tag_index & 0xffff].bytes;
                if (*(long *)(definition + 0x138) != NONE)
                {
                    long owner_index = *(long *)((byte *)parent + 0x248);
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
            child_index = *(long *)((byte *)child + 0xc);
        }
    }
}
