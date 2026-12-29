// @flags /O2 /arch:SSE /Gr
// Updates the AI when a rider enters or leaves a vehicle and when the driver changes.
// Nonhostile actors leave a player's reserved seat free for a while. An actor that gets out can change
// squads. Mounted turrets get or lose the actors that control them.

#include "object_kinds.h"
#include "base_definitions.h"
#include "actor_datum.h"
#include "unit_record.h"
#include "player_datum.h"
#include "vehicle_tag_definition.h"
#include "globals.h"
#include "slot_handler.h"
#include "ai_dialogue_requests.h"
#include "unit_accessors.h"
#include "ai_vehicle_events.h"
#include "ai.h"
#include "x87_round.h"
#include "actor_unit_management.h"
#include "squad_management.h"
#include "dynamic_firing_points.h"
#include "vehicle_overturn_test.h"
#include "actor_state_and_controls.h"

enum
{
	_dialogue_player_entered_vehicle = 0x66,
	_dialogue_actor_leaving_vehicle = 0x69,
	k_return_to_squad_on_exit_flag = 1,
	k_squad_reassignment_delay_seconds = 10,
	k_vehicle_memory_seconds = 15
};

#define k_player_seat_reservation_seconds 10.0f
#define k_exiting_player_attention_seconds 2.0f
#define k_no_squad_area_distance k_real_max
#define k_nearby_squad_area_distance 3.0f

CHECK_OFFSET(s_unit_definition, unit.spawned_turret_character.tag_index, 0x138);

// Requests a line when the actor begins to get out of its vehicle.
// @retail 0x1bba20
void ai_actor_vehicle_exit_started(long actor_index)
{
	if (g_ai_shared_state->active)
	{
		s_actor_view *actor = actor_get(actor_index);

		if (actor->unit_index != NONE)
			vocalization_request(_dialogue_actor_leaving_vehicle, actor->unit_index,
				actor_get(actor_index)->vehicle_index, NONE, NONE, NULL);
	}
}

// Clears the player's seat reservation on entering a vehicle.
// Requests an entry line only if the player occupies a seat without the boarding flag.
// @retail 0x1bbc00
void ai_player_vehicle_entered(long player_index, long vehicle_index)
{
	if (g_ai_shared_state->active)
	{
		s_player_datum *player = PLAYER_DATUM_AT(player_index);
		s_ai_player *ai_player = ai_player_get(player_index);
		long unit_index;
		short seat_index;

		if (ai_player)
		{
			ai_player->reserved_vehicle_index = NONE;
			ai_player->reserved_seat_index = NONE;
			ai_player->seat_reservation_ticks = 0;
		}
		unit_index = player->unit_index;
		s_slot_object_view *unit = object_get(unit_index);
		// Keep the original separate two-byte seat read.
		seat_index = *(volatile short *)&unit->seat_index;
		if (seat_index != NONE)
		{
			s_unit_definition *definition =
				(s_unit_definition *)g_tag_instances[object_get(vehicle_index)->tag_index & k_tag_index_mask].bytes;

			if (!TEST_FIELD_BIT(((s_unit_seat_definition *)definition->unit.seats.address)[seat_index].flags.is_boarding_seat))
				vocalization_request(_dialogue_player_entered_vehicle, unit_index, vehicle_index, NONE, NONE, NULL);
		}
	}
}

// Reserves the seat that the player left for ten seconds. Actors on a team that is not hostile to the player
// team do not take a reserved seat. The countdown pauses within three units of the vehicle's bounding sphere.
// Riders start with two seconds of attention to the player already accumulated. Once a driver on such a team
// has more than two seconds, halting for the player gets high priority.
// @retail 0x1bbcc0
void ai_player_vehicle_exited(long player_index, long vehicle_index, long seat_index)
{
	if (g_ai_shared_state->active)
	{
		s_ai_player *ai_player = ai_player_get(player_index);
		long player_slot = NONE;

		for (long slot = 0; slot < MAXIMUM_AI_PLAYERS; slot++)
		{
			if (g_ai_player_records[slot].player_index == player_index)
			{
				player_slot = slot;
				break;
			}
		}
		if (ai_player)
		{
			real duration_ticks;
			long ticks;
			s_object_child_iterator iterator;

			ai_player->reserved_vehicle_index = vehicle_index;
			ai_player->reserved_seat_index = (short)seat_index;
			duration_ticks = (real)g_game_time_globals->ticks_per_second * k_player_seat_reservation_seconds;
			ticks = real_to_long(duration_ticks);
			ai_player->seat_reservation_ticks = (short)ticks;

			unit_rider_iterator_begin(&iterator, vehicle_index);
			while (unit_rider_iterator_next(&iterator))
			{
				s_slot_object_view *rider = object_get(iterator.child_index);

				if (rider->actor_index != NONE)
				{
					s_actor_view *actor = actor_get(rider->actor_index);

					actor->attention_player_slot = (short)player_slot;
					duration_ticks = (real)g_game_time_globals->ticks_per_second * k_exiting_player_attention_seconds;
					ticks = real_to_long(duration_ticks);
					actor->player_attention_ticks = (short)ticks;
					actor->player_attention_loss_ticks = 0;
				}
			}
		}
	}
}

// Remembers the seat and vehicle when an actor gets out and checks whether to change squads.
// Skips the squad check for an unattached vehicle of the type without driver controls.
// Tries to return the actor to its former squad if the character requires it or the squad has
// a nearby area for troops on foot. The actor normally saves its squad in return_squad_index on entry.
// If it enters while awaiting reassignment, it keeps the earlier return squad.
// If neither reason to return applies, the actor stays in its current squad if the vehicle's squad
// has such an area nearby. Otherwise schedule a squad search.
// While the actor waits for the search, it can use firing points in rings around the vehicle.
// @retail 0x1bba70
void ai_actor_vehicle_exited(long actor_index, long vehicle_index, long seat_index)
{
	if (g_ai_shared_state->active)
	{
		s_actor_view *actor = actor_get(actor_index);
		s_vehicle_record *vehicle = (s_vehicle_record *)object_get(vehicle_index);
		long tag_index = vehicle->definition_index;
		s_vehicle_tag_definition *definition =
			(s_vehicle_tag_definition *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
		if (definition->type != _vehicle_no_drive || vehicle->parent_index != NONE)
		{
			s_character_vehicle_entry *entry = actor_get_character_vehicle_entry(actor_index, tag_index);
			if (entry && (entry->flags_low & k_return_to_squad_on_exit_flag) && actor->return_squad_index != NONE)
				actor_reassign_squad_membership(actor_index, (short)actor->return_squad_index);
			else
			{
				real former_squad_distance = k_no_squad_area_distance;
				if (actor->return_squad_index != NONE)
					former_squad_distance = squad_get_nearest_area_distance(
						actor->return_squad_index, actor_index, k_foot_areas);
				if (actor->return_squad_index != NONE && former_squad_distance < k_nearby_squad_area_distance)
					actor_reassign_squad_membership(actor_index, (short)actor->return_squad_index);
				else
				{
					long squad_index = vehicle->squad_index;
					if (squad_index == NONE ||
						!(k_nearby_squad_area_distance > squad_get_nearest_area_distance(squad_index, actor_index, k_foot_areas)))
					{
						actor->awaiting_squad_flag = true;
						actor->reassignment_ticks = g_game_time_globals->ticks_per_second * k_squad_reassignment_delay_seconds;
						dynamic_firing_points_set_owner(actor_index, vehicle_index);
					}
				}
			}
		}
		if (!actor->awaiting_squad_flag)
			actor->return_squad_index = NONE;
		actor->last_seat_index = (short)seat_index;
		actor->last_vehicle_index = vehicle_index;
		actor->vehicle_memory_ticks = g_game_time_globals->ticks_per_second * k_vehicle_memory_seconds;
		actor->was_vehicle_overturned = vehicle_is_overturned(vehicle_index);
		actor = actor_get(actor_index);
		actor->is_crouching = false;
		actor->unit_action_requests &= ~k_actor_crouch_request_flag;
	}
}

// Updates control of mounted turrets when the driver changes.
// A mounted unit with a turret character gets an actor on the driver's team.
// Release the actor if the driver leaves or the team changes.
// @retail 0x1bbdf0
void ai_vehicle_driver_changed(long object_index)
{
	if (g_ai_shared_state->active)
	{
		s_unit_record *parent = (s_unit_record *)object_get(object_index);
		long child_index = parent->first_child_index;
		while (child_index != NONE)
		{
			// Only read the common object fields until the type test identifies a unit.
			s_unit_record *child = (s_unit_record *)object_get(child_index);
			if (((1 << child->signed_object_type) & k_object_unit_mask) && child->parent_seat_index == NONE)
			{
				s_unit_definition *definition =
					(s_unit_definition *)g_tag_instances[child->definition_index & k_tag_index_mask].bytes;
				if (definition->unit.spawned_turret_character.tag_index != NONE)
				{
					long driver_index = parent->driver_index;
					if (driver_index != NONE)
					{
						s_unit_record *driver = (s_unit_record *)object_get(driver_index);
						long actor_index = child->actor_index;
						if (actor_index != NONE && actor_get(actor_index)->team != driver->team)
							actor_release_and_unlink(actor_index, false);
						if (child->actor_index == NONE)
						{
							// The same local holds the new actor index until the sibling step uses child.
							child_index = actor_initialize_unit_controller(
								definition->unit.spawned_turret_character.tag_index, NONE, child_index, false);
							if (child_index != NONE)
							{
								actor_change_activation(child_index, true);
								actor_assign_allegiance(child_index, driver->team);
							}
						}
					}
					else if (child->actor_index != NONE)
						actor_release_and_unlink(child->actor_index, false);
				}
			}
			child_index = child->next_sibling_index;
		}
	}
}
