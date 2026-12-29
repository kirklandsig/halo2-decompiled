// @flags /O2 /arch:SSE /Gr
// Sends events between machines in a distributed game. Clients request actions from the host.
// The host sends events to all clients, to one player's machine or to all but the controlling player's machine.
// The host also marks game engine and breakable surface entities for updates.
// Each event sender fills a message and hands it to simulation_event_send_excluding_player or, for one player alone, to
// simulation_event_send_to_player. simulation_event_send_game_engine shows an event for all clients,
// simulation_event_request_vehicle_flip a request to the host, and simulation_event_send_weapon_reload an action
// that both sides report. The order in the file is roughly: the rules of the game, breakable surfaces, vehicles and devices,
// pickups, grenades and weapons, projectiles, and at the end damage.
// Weapon fire and projectile impacts are in simulation_event_shots.cpp.

#include "object_kinds.h"
#include "object_script_values.h"
#include "damage_event.h"
#include "simulation_unit_events.h"
#include "simulation_item_events.h"
#include "base_definitions.h"
#include "damage_report.h"
#include "object_tag_definitions.h"
#include "damage.h"
#include "unit_record.h"
#include "network_configuration_records.h"
#include "globals.h"
#include "game_engine_events.h"
#include "player_datum.h"
#include <string.h>

#include "simulation_event_senders.h"
#include "simulation_entity_create.h"
#include "breakable_surface_groups.h"
#include "simulation_objects.h"
#include "weapon_objective_type.h"
#include "object_attachment.h"
#include "object_queries.h"
#include "vector_magnitudes.h"
#include "unit_object_type.h"
#include "game_loop.h"
#include "value_limits.h"

enum
{
	k_event_object_pair_count = 2,
	k_single_event_object = 1,
	k_breakable_word_changed = 1  /* Bit 0 selects the group's only update field, the mask of broken surfaces. */
};

#define k_minimum_damage_impulse 0.0001f
#define k_minimum_damage_direction_length 0.0001f

// Returns false only for clients. Callers also check for distributed play to select the host.
PRIVATE inline bool event_mode_sends(long mode)
{
	switch (mode)
	{
	case _simulation_synchronous_client:
	case _simulation_distributed_client:
		return false;
	default:
		return true;
	}
}

// Sends an event of the game engine, the rules of a multiplayer game, from the host to the clients. Of each
// player index only the slot is sent, without the salt, the high half that tells successive players in one
// slot apart.
// @retail 0xa7c50
void simulation_event_send_game_engine(s_event *event)
{
	long mode = g_current_game->simulation_mode;

	if (mode >= _simulation_distributed_client && mode <= _simulation_distributed_authority && event_mode_sends(mode))
	{
		s_event copy = *event;

		// The recipient, cause and effect are sent as player slots.
		if (copy.recipient_player_index != NONE)
			copy.recipient_player_index &= k_player_slot_mask;
		if (copy.cause_player_index != NONE)
			copy.cause_player_index &= k_player_slot_mask;
		if (copy.effect_player_index != NONE)
			copy.effect_player_index &= k_player_slot_mask;
		simulation_event_send_excluding_player(NONE, _simulation_event_game_engine, 0, 0, sizeof(copy), &copy,
			g_network_configuration.simulation_event_settings[_simulation_event_game_engine].send_timeout);
	}
}

// Marks parts of the game engine globals as changed, so that the host sends them.
// @retail 0xa7810
void __stdcall game_engine_globals_mark_changed(dword mask)
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->globals_entity_index != NONE)
		simulation_entity_mark_changed(g_multiplayer_match_state->globals_entity_index, mask);
}

// Marks parts of the game engine state of a player as changed, so that the host sends them.
// @retail 0xa7840
void __stdcall game_engine_player_mark_changed(short player_slot, dword mask)
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->player_entity_indices[player_slot] != NONE)
		simulation_entity_mark_changed(g_multiplayer_match_state->player_entity_indices[player_slot], mask);
}

// Marks the breakable surface's group as changed so the host sends its updated state.
// An instance of NONE identifies a surface in the structure itself.
// @retail 0xa8ee0
void breakable_surface_mark_changed(long breakable_index, long instance_index)
{
	long mode = g_current_game->simulation_mode;
	if (mode >= _simulation_distributed_client && mode <= _simulation_distributed_authority &&
		mode != _simulation_distributed_client)
	{
		long identifier = breakable_surface_get_group_entity(breakable_index, instance_index);
		if (identifier != NONE)
			simulation_entity_mark_changed(identifier, k_breakable_word_changed);
	}
}

// Asks the host to let a local player's unit turn a vehicle over.
// @retail 0xa90e0
void simulation_event_request_vehicle_flip(long unit_index, long vehicle_index)
{
	long objects[k_event_object_pair_count];
	if (simulation_unit_is_local_on_client(unit_index, _control_fallback_driver))
	{
		objects[0] = vehicle_index;
		objects[1] = unit_index;
		simulation_event_send_excluding_player(NONE, _simulation_event_vehicle_flip,
			(long)NUMBEROF(objects), (long)objects, 0, 0,
			g_network_configuration.simulation_event_settings[_simulation_event_vehicle_flip].send_timeout);
	}
}

// Asks the host to let a local player's unit use a device.
// @retail 0xa9180
void simulation_event_request_device_touch(long unit_index, long device_index)
{
	long objects[k_event_object_pair_count];
	if (simulation_unit_is_local_on_client(unit_index, _control_fallback_driver))
	{
		objects[0] = device_index;
		objects[1] = unit_index;
		simulation_event_send_excluding_player(NONE, _simulation_event_device_touch,
			(long)NUMBEROF(objects), (long)objects, 0, 0,
			g_network_configuration.simulation_event_settings[_simulation_event_device_touch].send_timeout);
	}
}

// The request to remove a betrayer, as its sender builds it. The constructor clears the second field alone.
// The sender fills in both.
struct s_player_boot_message : s_boot_request
{
	s_player_boot_message()
	{
		memset(&requesting_player, 0, sizeof(requesting_player));
	}
};

// A betrayed player asks the host to remove the betrayer.
// @retail 0xa9400
void simulation_event_request_player_boot(long betrayer_index, long victim_index)
{
	s_player_boot_message message;
	message.player_to_remove = betrayer_index & k_player_slot_mask;
	message.requesting_player = victim_index & k_player_slot_mask;
	simulation_event_send_excluding_player(NONE, _simulation_event_player_boot, 0, 0, sizeof(message), &message,
		g_network_configuration.simulation_event_settings[_simulation_event_player_boot].send_timeout);
}

// Asks the host to let a local player's unit enter the specified seat of a vehicle.
// @retail 0xa9340
void simulation_event_request_vehicle_entry(long unit_index, long vehicle_index, short seat_index)
{
	long objects[k_event_object_pair_count];
	if (simulation_unit_is_local_on_client(unit_index, _control_fallback_driver))
	{
		long seat_payload;
		objects[0] = unit_index;
		objects[1] = vehicle_index;
		seat_payload = seat_index;
		simulation_event_send_excluding_player(NONE, _simulation_event_vehicle_entry,
			(long)NUMBEROF(objects), (long)objects, sizeof(seat_payload), &seat_payload,
			g_network_configuration.simulation_event_settings[_simulation_event_vehicle_entry].send_timeout);
	}
}

// Reports a vehicle's trick from the controlling client to the host and from the host to the other clients.
// If the vehicle has no player of its own, the driver's player counts. Tricks 1 and 2 roll left and right,
// 3 loops and 0 is none.
// @retail 0xa9120
void __stdcall simulation_event_send_vehicle_trick(long vehicle_index, long trick)
{
	long player = NONE;
	bool send = true;
	if (g_current_game->simulation_mode != _simulation_distributed_client)
		simulation_unit_get_controlling_player(vehicle_index, _control_fallback_driver, &player);
	else
	{
		send = simulation_unit_is_local_on_client(vehicle_index, _control_fallback_driver);
		player = NONE;
	}
	if (send)
	{
		long trick_payload = trick;
		simulation_event_send_excluding_player(player, _simulation_event_vehicle_trick,
			k_single_event_object, (long)&vehicle_index, sizeof(trick_payload), &trick_payload,
			g_network_configuration.simulation_event_settings[_simulation_event_vehicle_trick].send_timeout);
	}
}

// Asks the host to let a local player's unit leave its current seat.
// @retail 0xa9390
void simulation_event_request_vehicle_exit(long unit_index)
{
	s_unit_record *object = UNIT_RECORD_AT(unit_index);
	long objects[k_event_object_pair_count];
	long seat;
	if (simulation_unit_is_local_on_client(unit_index, _control_fallback_driver))
	{
		long parent = object->parent_index;
		seat = object->parent_seat_index;
		objects[0] = unit_index;
		objects[1] = parent;
		simulation_event_send_excluding_player(NONE, _simulation_event_vehicle_exit,
			(long)NUMBEROF(objects), (long)objects, sizeof(seat), &seat,
			g_network_configuration.simulation_event_settings[_simulation_event_vehicle_exit].send_timeout);
	}
}

// The pickup event, as the senders below fill it. The constructor clears only the payload following the pickup
// type, including its trailing padding.
struct s_pickup_message : s_unit_pickup_event_data
{
	s_pickup_message()
	{
		memset(&item_definition_index, 0,
			sizeof(s_unit_pickup_event_data) - offsetof(s_unit_pickup_event_data, item_definition_index));
	}
};
CHECK_SIZE(s_pickup_message, sizeof(s_unit_pickup_event_data));

// Tells the unit's controlling player that the teleporter is blocked.
// @retail 0xa8aa0
void simulation_event_send_teleporter_blocked(long unit_index)
{
	if (unit_index != NONE)
	{
		long player = UNIT_RECORD_AT(unit_index)->controlling_player;
		if (player != NONE)
		{
			long object = unit_index;
			s_pickup_message message;
			message.item_definition_index = NONE;
			message.type = _unit_meets_blocked_teleporter;
			simulation_event_send_to_player(player, _simulation_event_pickup,
				k_single_event_object, (long)&object, sizeof(message), &message,
				g_network_configuration.simulation_event_settings[_simulation_event_pickup].send_timeout);
		}
	}
}

// Tells the unit's controlling player which weapon the unit picked up.
// @retail 0xa8a30
void simulation_event_send_pickup_weapon(long unit_index, long definition_index)
{
	if (unit_index != NONE && definition_index != NONE)
	{
		long player = UNIT_RECORD_AT(unit_index)->controlling_player;
		if (player != NONE)
		{
			long object = unit_index;
			s_pickup_message message;
			message.type = _unit_takes_weapon;
			message.item_definition_index = definition_index;
			simulation_event_send_to_player(player, _simulation_event_pickup,
				k_single_event_object, (long)&object, sizeof(message), &message,
				g_network_configuration.simulation_event_settings[_simulation_event_pickup].send_timeout);
		}
	}
}

// Tells the unit's controlling player which grenade the unit picked up.
// @retail 0xa8950
void simulation_event_send_pickup_grenade(long unit_index, long definition_index)
{
	if (unit_index != NONE && definition_index != NONE)
	{
		long player = UNIT_RECORD_AT(unit_index)->controlling_player;
		if (player != NONE)
		{
			long object = unit_index;
			s_pickup_message message;
			message.type = _unit_takes_grenade;
			message.item_definition_index = definition_index;
			simulation_event_send_to_player(player, _simulation_event_pickup,
				k_single_event_object, (long)&object, sizeof(message), &message,
				g_network_configuration.simulation_event_settings[_simulation_event_pickup].send_timeout);
		}
	}
}

// Tells the unit's controlling player which powerup the unit picked up.
// @retail 0xa89c0
void simulation_event_send_pickup_powerup(long unit_index, long definition_index)
{
	if (unit_index != NONE && definition_index != NONE)
	{
		long player = UNIT_RECORD_AT(unit_index)->controlling_player;
		if (player != NONE)
		{
			long object = unit_index;
			s_pickup_message message;
			message.type = _unit_takes_powerup;
			message.item_definition_index = definition_index;
			simulation_event_send_to_player(player, _simulation_event_pickup,
				k_single_event_object, (long)&object, sizeof(message), &message,
				g_network_configuration.simulation_event_settings[_simulation_event_pickup].send_timeout);
		}
	}
}

// Asks the host to let a local player's unit pick up a weapon. pickup_mode is one of the four values
// _give_weapon_primary to _give_weapon_replace_offhand (unit_object_type.h), which take the weapon in the first or
// second hand or swap it into that hand. The host checks the weapon set revision and both inventory slots
// against the ones sent here.
// @retail 0xa8f10
void simulation_event_request_weapon_pickup(long unit_index, long weapon_index, short pickup_mode)
{
	struct s_weapon_pickup_message
	{
		s_weapon_pickup_payload pickup;
		long objects[k_event_object_pair_count];

		s_weapon_pickup_message(long unit_index, long weapon_index, short pickup_mode)
		{
			objects[1] = weapon_index;
			objects[0] = unit_index;
			pickup.weapon_set = UNIT_RECORD_AT(unit_index)->weapon_set;
			pickup.pickup_mode = pickup_mode;
		}
	};
	if (simulation_unit_is_local_on_client(unit_index, _control_fallback_gunner))
	{
		s_weapon_pickup_message message(unit_index, weapon_index, pickup_mode);
		simulation_event_send_excluding_player(NONE, _simulation_event_weapon_pickup,
			(long)NUMBEROF(message.objects), (long)message.objects, sizeof(message.pickup), &message.pickup,
			g_network_configuration.simulation_event_settings[_simulation_event_weapon_pickup].send_timeout);
	}
}

// The event about a damaged region of an object, as its sender builds it. The constructor clears the fields
// after the damage region's index. The sender fills in all of them.
struct s_section_damage_message : s_damage_section_response_event_data
{
	s_section_damage_message()
	{
		memset(&stage_index, 0,
			sizeof(s_damage_section_response_event_data) - offsetof(s_damage_section_response_event_data, stage_index));
	}
};
CHECK_SIZE(s_section_damage_message, sizeof(s_damage_section_response_event_data));

// Reports from the host that a stage of an object's damage region is destroyed or that the stage's delay effect
// starts. A damage region is a part of the model that takes damage of its own. Its destruction goes
// in stages, and stage_index selects one.
// @retail 0xa8360
void simulation_event_send_section_damage(long object_index, long region_index, long stage_index, long delay_effect_only)
{
	long mode = g_current_game->simulation_mode;
	if (mode >= _simulation_distributed_client && mode <= _simulation_distributed_authority &&
		event_mode_sends(mode) && simulation_object_get_owned_entity(object_index) != NONE)
	{
		long object = object_index;
		s_section_damage_message message;
		message.region_index = region_index;
		message.stage_index = stage_index;
		message.kind = delay_effect_only;
		simulation_event_send_excluding_player(NONE, _simulation_event_section_damage,
			k_single_event_object, (long)&object, sizeof(message), &message,
			g_network_configuration.simulation_event_settings[_simulation_event_section_damage].send_timeout);
	}
}

// Tells the clients that a unit starts to leave its seat in a vehicle.
// @retail 0xa8b10
void simulation_event_send_vehicle_exit(long unit_index)
{
	long mode = g_current_game->simulation_mode;
	if (mode >= _simulation_distributed_client && mode <= _simulation_distributed_authority && event_mode_sends(mode))
	{
		s_unit_record *object = UNIT_RECORD_AT(unit_index);
		long parent = object->parent_index;
		if (parent != NONE && object->parent_seat_index != NONE)
		{
			long objects[k_event_object_pair_count];
			long seat;
			objects[0] = unit_index;
			objects[1] = parent;
			seat = object->parent_seat_index;
			simulation_event_send_excluding_player(NONE, _simulation_event_vehicle_exit,
				(long)NUMBEROF(objects), (long)objects, sizeof(seat), &seat,
				g_network_configuration.simulation_event_settings[_simulation_event_vehicle_exit].send_timeout);
		}
	}
}

// Tells the clients that a unit starts to board a vehicle. The boarding seat targets another seat.
// The unit can attack its rider, but the target seat can be empty.
// @retail 0xa8b90
void __stdcall simulation_event_send_vehicle_board(long unit_index)
{
	long mode = g_current_game->simulation_mode;
	if (mode >= _simulation_distributed_client && mode <= _simulation_distributed_authority && event_mode_sends(mode))
	{
		s_unit_record *object = UNIT_RECORD_AT(unit_index);
		long parent = object->parent_index;
		if (parent != NONE && object->parent_seat_index != NONE)
		{
			long objects[k_event_object_pair_count];
			long seat;
			objects[0] = unit_index;
			objects[1] = parent;
			seat = object->parent_seat_index;
			simulation_event_send_excluding_player(NONE, _simulation_event_vehicle_board,
				(long)NUMBEROF(objects), (long)objects, sizeof(seat), &seat,
				g_network_configuration.simulation_event_settings[_simulation_event_vehicle_board].send_timeout);
		}
	}
}

// Tells the host the type, origin and direction of a grenade released by a local player's unit.
// Checks the unit's current grenade selection but sends the type saved when the grenade was created in hand.
// @retail 0xa91c0
void simulation_event_request_grenade_release(long unit_index, short grenade_type, point3f const *origin, vector3f const *direction)
{
	s_unit_grenade_release_event_data message;
	long current_unit_index = unit_index;
	if (simulation_unit_is_local_on_client(current_unit_index, _control_fallback_gunner))
	{
		s_unit_record *object = UNIT_RECORD_AT(current_unit_index);
		if (object->current_grenade_index >= 0 && object->current_grenade_index < k_unit_grenade_type_count)
		{
			message.type = grenade_type;
			message.position = *origin;
			message.direction = *direction;
			simulation_event_send_excluding_player(NONE, _simulation_event_grenade_release,
				k_single_event_object, (long)&unit_index, sizeof(message), &message,
				g_network_configuration.simulation_event_settings[_simulation_event_grenade_release].send_timeout);
		}
	}
}

// Asks the host to let a local player's unit put away the weapon in the specified hand.
// @retail 0xa8f80
void simulation_event_request_weapon_put_away(long unit_index, short hand)
{
	s_weapon_drop_payload message;
	long current_unit_index = unit_index;
	if (simulation_unit_is_local_on_client(current_unit_index, _control_fallback_gunner))
	{
		s_unit_record *unit = UNIT_RECORD_AT(current_unit_index);
		short selected = UNIT_RECORD_AT(current_unit_index)->weapon_slots[hand];
		if (selected != NONE)
		{
			long item = unit->weapon_object_indices[selected];
			if (item != NONE)
			{
				message.inventory_slot_index = unit->weapon_slots[hand];
				message.definition_index = OBJECT_DATUM_AT(item)->definition_index;
				message.hand = hand;
				simulation_event_send_excluding_player(NONE, _simulation_event_weapon_put_away,
					k_single_event_object, (long)&unit_index, sizeof(message), &message,
					g_network_configuration.simulation_event_settings[_simulation_event_weapon_put_away].send_timeout);
			}
		}
	}
}

// Asks the host to let a local player's unit drop the weapon in the specified hand.
// @retail 0xa9030
void simulation_event_request_weapon_drop(long unit_index, short hand)
{
	s_weapon_drop_payload message;
	long current_unit_index = unit_index;
	if (simulation_unit_is_local_on_client(current_unit_index, _control_fallback_gunner))
	{
		s_unit_record *unit = UNIT_RECORD_AT(current_unit_index);
		short selected = UNIT_RECORD_AT(current_unit_index)->weapon_slots[hand];
		if (selected != NONE)
		{
			long item = unit->weapon_object_indices[selected];
			if (item != NONE)
			{
				message.inventory_slot_index = unit->weapon_slots[hand];
				message.definition_index = OBJECT_DATUM_AT(item)->definition_index;
				message.hand = hand;
				simulation_event_send_excluding_player(NONE, _simulation_event_weapon_drop,
					k_single_event_object, (long)&unit_index, sizeof(message), &message,
					g_network_configuration.simulation_event_settings[_simulation_event_weapon_drop].send_timeout);
			}
		}
	}
}

// Sends the position of the Assault bomb effect from the host. An effect_kind of 0 means detonation and
// 1 means return. The weapon must have an entity and be a flag or an Assault bomb.
// @retail 0xa8040
void simulation_event_send_weapon_effect(long weapon_index, long effect_kind, point3f const *position)
{
	long mode = g_current_game->simulation_mode;
	if (mode >= _simulation_distributed_client && mode <= _simulation_distributed_authority && event_mode_sends(mode) &&
		OBJECT_DATUM_AT(weapon_index)->replication_entity_index != NONE &&
		weapon_get_special_kind(weapon_index) == _weapon_objective_flag_or_bomb)
	{
		long object = weapon_index;
		s_bomb_effect_event message;
		message.position = *position;
		message.kind = effect_kind;
		simulation_event_send_excluding_player(NONE, _simulation_event_weapon_effect,
			k_single_event_object, (long)&object, sizeof(message), &message,
			g_network_configuration.simulation_event_settings[_simulation_event_weapon_effect].send_timeout);
	}
}

// Tells the player of a unit how many rounds the unit has picked up. The message names the item that the
// rounds came from (source_definition) if that is a weapon, else the weapon that they are for
// (receiving_weapon_tag).
// @retail 0xa88a0
void simulation_event_send_pickup_ammunition(long unit_index, long source_definition, long receiving_weapon_tag, long rounds)
{
	if (unit_index != NONE && source_definition != NONE && receiving_weapon_tag != NONE)
	{
		long player = UNIT_RECORD_AT(unit_index)->controlling_player;
		if (player != NONE)
		{
			long object = unit_index;
			s_pickup_message message;
			long type_mask = 1 << ((s_object_definition *)g_tag_instances[source_definition & k_tag_index_mask].bytes)->object_type_low;
			message.item_definition_index = (type_mask & k_object_weapon_flag) ? source_definition : receiving_weapon_tag;
			message.rounds = rounds;
			message.type = _unit_takes_ammunition;
			simulation_event_send_to_player(player, _simulation_event_pickup,
				k_single_event_object, (long)&object, sizeof(message), &message,
				g_network_configuration.simulation_event_settings[_simulation_event_pickup].send_timeout);
		}
	}
}

/* Returns the player whose machine the host tries to leave out when it sends the event.
   Uses the unit's controlling player or, if it has none, the player of its gunner.
   Returns NONE outside a distributed game or if neither player is available.
   The sender leaves out a machine only if it can find it for that player. */
PRIVATE __forceinline long event_player(long unit_index)
{
	long player = NONE;
	long mode = g_current_game->simulation_mode;
	if (mode >= _simulation_distributed_client && mode <= _simulation_distributed_authority)
	{
		s_unit_record *object = UNIT_RECORD_AT(unit_index);
		if ((1 << object->object_type) & k_object_unit_mask)
		{
			player = object->controlling_player;
			if (player == NONE && object->gunner_index != NONE)
				player = UNIT_RECORD_AT(object->gunner_index)->controlling_player;
		}
	}
	return player;
}

// Tells the other machines to request a reload for both hands of a unit. The host or the controlling client
// sends it.
// The receiver requests each reload separately, even if the first request fails.
// @retail 0xa8dd0
void simulation_event_send_weapon_reload(long unit_index)
{
	long mode = g_current_game->simulation_mode;
	if (mode >= _simulation_distributed_client && mode <= _simulation_distributed_authority)
	{
		long player;
		bool send = true;
		if (mode != _simulation_distributed_client)
			player = event_player(unit_index);
		else
		{
			send = simulation_unit_is_local_on_client(unit_index, _control_fallback_gunner);
			player = NONE;
		}
		if (send)
		{
			simulation_event_send_excluding_player(player, _simulation_event_weapon_reload,
				k_single_event_object, (long)&unit_index, 0, 0,
				g_network_configuration.simulation_event_settings[_simulation_event_weapon_reload].send_timeout);
		}
	}
}

// Reports the start of a unit's melee attack from the host or the controlling client.
// The attack can be a normal strike or a lunge, and the target can be NONE.
// The receiving machine suppresses hit damage because a separate event carries it.
// @retail 0xa8cf0
void __stdcall simulation_event_send_melee_start(long unit_index, long target_index, long strike_type)
{
	long mode = g_current_game->simulation_mode;
	if (mode >= _simulation_distributed_client && mode <= _simulation_distributed_authority)
	{
		long player;
		bool send = true;
		if (mode != _simulation_distributed_client)
			player = event_player(unit_index);
		else
		{
			send = simulation_unit_is_local_on_client(unit_index, _control_fallback_gunner);
			player = NONE;
		}
		if (send)
		{
			long objects[k_event_object_pair_count];
			s_unit_action_event_data message;
			objects[1] = target_index;
			message.type = (short)strike_type;
			objects[0] = unit_index;
			simulation_event_send_excluding_player(player, _simulation_event_melee_start,
				(long)NUMBEROF(objects), (long)objects, sizeof(message), &message,
				g_network_configuration.simulation_event_settings[_simulation_event_melee_start].send_timeout);
		}
	}
}

// Reports that a unit starts to throw a grenade of its current type, from the host or from the client of
// its player.
// @retail 0xa8c10
void __stdcall simulation_event_send_grenade_start(long unit_index)
{
	long mode = g_current_game->simulation_mode;
	if (mode >= _simulation_distributed_client && mode <= _simulation_distributed_authority)
	{
		s_unit_record *object = UNIT_RECORD_AT(unit_index);
		signed char selected = object->current_grenade_index;
		if (selected >= 0 && selected < k_unit_grenade_type_count)
		{
			long player;
			bool send = true;
			if (mode != _simulation_distributed_client)
				player = event_player(unit_index);
			else
			{
				send = simulation_unit_is_local_on_client(unit_index, _control_fallback_gunner);
				player = NONE;
			}
			if (send)
			{
				s_unit_action_event_data message;
				message.type = object->current_grenade_index;
				simulation_event_send_excluding_player(player, _simulation_event_grenade_start,
					k_single_event_object, (long)&unit_index, sizeof(message), &message,
					g_network_configuration.simulation_event_settings[_simulation_event_grenade_start].send_timeout);
			}
		}
	}
}

// The effects of a projectile that goes off. The encoder reads this as s_projectile_effect_payload, with
// the signed material as a word.
struct s_projectile_effect_message
{
	long definition_index;
	point3f position;
	vector3f direction;
	dword flags;
	vector3f surface_normal;
	short material_index;
	short unknown2e;
};

// Sends a projectile's position and direction from the host for its detonation effects. flags are
// e_projectile_effect_flags: an ordinary detonation, a combined one, the effect of the surface's material
// and the detonation sound. Only the material effect sends the material and the surface normal.
// @retail 0xa84e0
void __stdcall simulation_event_send_projectile_effect(long projectile_index, short *material, vector3f const *surface_normal, dword flags)
{
	long mode = g_current_game->simulation_mode;
	if (mode >= _simulation_distributed_client && mode <= _simulation_distributed_authority && event_mode_sends(mode))
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(projectile_index);
		if (object->replication_entity_index != NONE)
		{
			s_projectile_effect_message message;
			memset(&message, 0, sizeof(message));
			message.definition_index = object->definition_index;
			object_get_world_position(projectile_index, &message.position);
			vector3f up;
			object_get_facing_in_world(projectile_index, &message.direction, &up);
			message.flags = flags;
			if (flags & k_material_effect_flag)
			{
				message.material_index = *material;
				message.surface_normal = *surface_normal;
			}
			simulation_event_send_excluding_player(NONE, _simulation_event_projectile_effect, 0, 0, sizeof(message), &message,
				g_network_configuration.simulation_event_settings[_simulation_event_projectile_effect].send_timeout);
		}
	}
}

// Where a projectile stuck. The encoder reads this as s_projectile_attached_payload, with the point by component
// and the flag also as a byte.
struct s_projectile_attachment_message
{
	bool has_target_node;
	byte unknown01;
	short node_index;
	point3f position;
	s_world_location location;
	s_projectile_attachment_message()
	{
		memset(&node_index, 0, sizeof(s_projectile_attachment_message) - offsetof(s_projectile_attachment_message, node_index));
	}
};

// Reports from the host where a projectile sticks to a node of its parent or, for parent_index of NONE, to the world.
// The full location always travels. With no location, the sender sets leaf and cluster to NONE
// and the receiver treats the location as absent.
// @retail 0xa83e0
void simulation_event_send_projectile_attached(long projectile_index, long parent_index, point3f const *point, short node, s_world_location const *location)
{
	long mode = g_current_game->simulation_mode;
	if (mode >= _simulation_distributed_client && mode <= _simulation_distributed_authority && event_mode_sends(mode))
	{
		if (OBJECT_DATUM_AT(projectile_index)->replication_entity_index != NONE)
		{
			long objects[k_event_object_pair_count];
			s_projectile_attachment_message message;
			objects[0] = projectile_index;
			objects[1] = parent_index;
			message.node_index = (short)node;
			message.position = *point;
			message.has_target_node = parent_index != NONE;
			if (location)
				memcpy(&message.location, location, sizeof(message.location));
			else
			{
				message.location.leaf_index = NONE;
				message.location.cluster_index = NONE;
				message.location.structure_index = g_scenario_loaded_structure;
			}
			simulation_event_send_excluding_player(NONE, _simulation_event_projectile_attached,
				(long)NUMBEROF(objects), (long)objects, sizeof(message), &message,
				g_network_configuration.simulation_event_settings[_simulation_event_projectile_attached].send_timeout);
		}
	}
}

// Reports from the host that a surface broke, with the damage effect and its origin. The origin may differ from the
// impact point.
// The direction is omitted only if its bytes match the zero vector or g_real_math_up3d.
// @retail 0xa87a0
void simulation_event_send_surface_damage(long instance_index, long breakable_index, long collision_surface_index, s_damage_event const *damage_event)
{
	long mode = g_current_game->simulation_mode;
	if (mode >= _simulation_distributed_client && mode <= _simulation_distributed_authority && event_mode_sends(mode))
	{
		s_surface_damage_event_data message;
		memset(&message.breakable_index, 0, sizeof(message) - offsetof(s_surface_damage_event_data, breakable_index));
		vector3f zero;
		memset(&zero, 0, sizeof(zero));
		message.instance_index = instance_index;
		message.breakable_index = breakable_index;
		message.collision_surface_index = collision_surface_index;
		message.damage_definition_index = damage_event->definition_index;
		vector3f const *direction = &damage_event->direction;
		if (memcmp(direction, g_real_math_up3d, sizeof(*direction)) && memcmp(direction, &zero, sizeof(*direction)))
			message.direction = *direction;
		else
			message.no_direction = true;
		message.origin.xyz = damage_event->origin;
		memcpy(message.location_bytes, &damage_event->location, sizeof(message.location_bytes));
		simulation_event_send_excluding_player(NONE, _simulation_event_surface_damage, 0, 0, sizeof(message), &message,
			g_network_configuration.simulation_event_settings[_simulation_event_surface_damage].send_timeout);
	}
}

// Reports a hit on a unit or crate from the host, so that the others can show its aftermath: the push, the reaction
// and the damage. The object needs an entity that the host owns. A push stronger than 0.0001 qualifies the hit.
// On a unit, so does positive body or shield damage while the body is not depleted, or an attacker and
// a controller who are distinct players. Damage amounts and scales are clamped.
// @retail 0xa80f0
void simulation_event_send_damage_aftermath(long object_index, s_damage_report const *report)
{
	long mode = g_current_game->simulation_mode;
	if (mode >= _simulation_distributed_client && mode <= _simulation_distributed_authority && event_mode_sends(mode))
	{
		s_object_header_datum *header = &((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask];
		s_unit_record *object = (s_unit_record *)header->object;
		long definition_index = report->definition_index;
		s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
		s_damage_definition *damage_effect_tag = (s_damage_definition *)g_tag_instances[definition_index & k_tag_index_mask].bytes;
		long type = header->type;
		long mask = 1 << type;
		long player = NONE;
		if (mask & k_object_unit_mask)
			player = object->controlling_player;
		if ((mask & k_object_unit_mask) || ((1u << type) & k_object_crate_flag))
		{
			// A hit between players can qualify even without damage or push.
			real strength = damage_effect_tag->impulse * definition->acceleration_scale;
			bool send = strength > k_minimum_damage_impulse;
			if (!send && (mask & k_object_unit_mask) && !TEST_FIELD_BIT(object->body_depleted))
				send = report->body_damage > 0.0f || report->shield_damage > 0.0f;
			if (!send)
				send = player != NONE && report->owner.player_index != NONE && report->owner.player_index != player;
			if (send && simulation_object_get_owned_entity(object_index) != NONE)
			{
				// The message can identify the player even after their object disappears.
				long objects[k_event_object_pair_count];
				objects[0] = object_index;
				long attacker_object_index = report->owner.object_index;
				objects[1] = attacker_object_index != NONE && object_try_get(attacker_object_index, k_object_all_bits_mask) ?
					attacker_object_index : NONE;
				s_damage_aftermath_event_data message;
				memset(&message, 0, sizeof(message));
				message.damage_definition_index = definition_index;
				message.attacker_slot_index = report->owner.player_index_low;
				// Tiny direction vectors drop out of the message.
				message.direction = report->direction;
				if (vector3f_normalize_get_length(&message.direction) > k_minimum_damage_direction_length)
					message.has_direction = true;
				message.damage_scale = PIN(report->scale, 0.0f, k_damage_scale_limit);
				message.player_effect_scale = PIN(report->feedback_scale, 0.0f, k_damage_scale_limit);
				message.flags = report->flags;
				message.reaction_type = report->reaction_type;
				message.body_damage = PIN(report->body_damage, 0.0f, k_body_damage_limit);
				message.shield_damage = PIN(report->shield_damage, 0.0f, k_shield_damage_limit);
				message.reaction_animation_index = report->reaction_animation_index_low;
				message.hit_node_index = report->hit_node_index;
				message.damage_kind_and_modifier = report->damage_kind;
				simulation_event_send_excluding_player(NONE, _simulation_event_damage_aftermath,
					(long)NUMBEROF(objects), (long)objects, sizeof(message), &message,
					g_network_configuration.simulation_event_settings[_simulation_event_damage_aftermath].send_timeout);
			}
		}
	}
}
