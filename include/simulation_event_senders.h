/* Sends what happens in a distributed network game to its other machines as events. */

#ifndef SIMULATION_EVENT_SENDERS_H
#define SIMULATION_EVENT_SENDERS_H

#include "base_definitions.h"

union point3f;
union vector3f;

/* Marks parts of the game engine globals as changed, so that the host sends them. */
void __stdcall game_engine_globals_mark_changed(dword mask);

/* Marks parts of the game engine state of a player as changed, so that the host sends them. */
void __stdcall game_engine_player_mark_changed(short player_slot, dword mask);

/* An instance of NONE identifies a surface in the structure itself. */
void __fastcall breakable_surface_mark_changed(long breakable_index, long instance_index);

/* Asks the host to let the unit of a local player turn a vehicle over. */
void __fastcall simulation_event_request_vehicle_flip(long unit_index, long vehicle_index);

/* Asks the host to let the unit of a local player use a device. */
void __fastcall simulation_event_request_device_touch(long unit_index, long device_index);

/* A betrayed player asks the host to remove the betrayer. */
void __fastcall simulation_event_request_player_boot(long betrayer_index, long victim_index);

/* Asks the host to let the unit of a local player enter a seat of a vehicle. */
void __fastcall simulation_event_request_vehicle_entry(long unit_index, long vehicle_index, short seat_index);

/* Sends that a vehicle does a trick (1 a roll to the left, 2 a roll to the right, 3 a loop), from the host
   to all but the driver, or from the client of the driver. */
void __stdcall simulation_event_send_vehicle_trick(long vehicle_index, long trick);

/* Asks the host to let the unit of a local player leave its seat. */
void __fastcall simulation_event_request_vehicle_exit(long unit_index);

/* Tells the player of a unit that the exit of the teleporter is blocked. */
void __fastcall simulation_event_send_teleporter_blocked(long unit_index);

/* Tells the player of a unit that the unit has picked up a weapon. */
void __fastcall simulation_event_send_pickup_weapon(long unit_index, long definition_index);

/* Tells the player of a unit that the unit has picked up a grenade. */
void __fastcall simulation_event_send_pickup_grenade(long unit_index, long definition_index);

/* Tells the player of a unit that the unit has picked up equipment that acts at once. */
void __fastcall simulation_event_send_pickup_powerup(long unit_index, long definition_index);

/* Requests a weapon pickup using the modes of unit_pickup_request. */
void __fastcall simulation_event_request_weapon_pickup(long unit_index, long weapon_index, short pickup_mode);

/* Sends from the host that a unit leaves its seat in a vehicle. */
void __fastcall simulation_event_send_vehicle_exit(long unit_index);

/* Sends from the host that a unit boards a vehicle. */
void __stdcall simulation_event_send_vehicle_board(long unit_index);

/* Tells the host the type, origin and direction of the grenade a local player lets go of. */
void __fastcall simulation_event_request_grenade_release(
	long unit_index, short grenade_type, point3f const *origin, vector3f const *direction);

/* Asks the host to let the unit of a local player put away the weapon in one hand. */
void __fastcall simulation_event_request_weapon_put_away(long unit_index, short hand);

/* Asks the host to let the unit of a local player drop the weapon in one hand. */
void __fastcall simulation_event_request_weapon_drop(long unit_index, short hand);

/* Sends the position of the Assault bomb effect from the host. A value of 0 means detonation and 1 means
   return. Only weapons of special kind 1 qualify. */
void __fastcall simulation_event_send_weapon_effect(long weapon_index, long effect_kind, point3f const *position);

/* Tells the player of a unit how many rounds the unit has picked up. The message names the item that the
   rounds came from (source_definition) if that is a weapon, else the weapon that they are for
   (weapon_definition). */
void __fastcall simulation_event_send_pickup_ammunition(
	long unit_index, long source_definition, long weapon_definition, long rounds);

/* Sends that a unit reloads its weapon: from the host to the others, or from the client of its player. */
void __fastcall simulation_event_send_weapon_reload(long unit_index);

/* Sends that a unit starts a melee attack on a target, from the host or from the client of its player.
   strike_type is the kind of strike, 1 or 2. */
void __stdcall simulation_event_send_melee_start(long unit_index, long target_index, long strike_type);

/* Sends that a unit starts to throw a grenade of its current type, from the host or from the client of its
   player. */
void __stdcall simulation_event_send_grenade_start(long unit_index);

/* The host sends the projectile's position and direction for detonation effects. */
void __stdcall simulation_event_send_projectile_effect(
	long projectile_index, short *material, vector3f const *surface_normal, dword flags);

/* A projectile attachment carries the eight bytes of the impact location. */
union s_world_location
{
	struct
	{
		long leaf_index;
		short cluster_index;
		short structure_index;
	};
	byte bytes[8];
};

/* Sends from the host that a projectile sticks to an object (parent) or, for NONE, to the world, and at
   which point. A missing location sends only the loaded structure. */
void __fastcall simulation_event_send_projectile_attached(
	long projectile_index, long parent_index, point3f const *point, short node, union s_world_location const *location);

/* The host sends the damage origin and effect from the original damage event for a broken surface. The
   direction is omitted only if its bytes match the zero vector or g_real_math_up3d. */
void __fastcall simulation_event_send_surface_damage(long instance_index, long intact_bit_index, long collision_surface_index, byte const *damage_event);

#endif
