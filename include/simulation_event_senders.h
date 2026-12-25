/* Sends what happens in a distributed network game to its other machines as events. */

#ifndef SIMULATION_EVENT_SENDERS_H
#define SIMULATION_EVENT_SENDERS_H

#include "base_definitions.h"

union point3f;
union vector3f;

/* Marks parts of the game engine globals as changed, so that the host sends them. */
void __stdcall game_engine_globals_mark_changed(dword mask);

/* Marks parts of the game engine state of a player as changed, so that the host sends them. */
void __stdcall game_engine_player_mark_changed(short index, dword mask);

/* Marks the group of a breakable surface as changed, so that the host sends which surfaces are left. a is
   the number of the surface, b its instance, or NONE for the structure itself. */
void __fastcall breakable_surface_mark_changed(long a, long b);

/* Asks the host to let the unit of a local player (first) turn a vehicle (second) over. */
void __fastcall simulation_event_request_vehicle_flip(long first, long second);

/* Asks the host to let the unit of a local player (first) use a device (second). */
void __fastcall simulation_event_request_device_touch(long first, long second);

/* Asks the host to remove a player (first) from the game because another player (second), whom the first
   has betrayed, wants it. */
void __fastcall simulation_event_request_player_boot(long first, long second);

/* Asks the host to let the unit of a local player (first) enter a seat of a vehicle (second). */
void __fastcall simulation_event_request_vehicle_entry(long first, long second, short seat);

/* Sends that a vehicle does a trick (1 a roll to the left, 2 a roll to the right, 3 a loop), from the host
   to all but the driver, or from the client of the driver. */
void __stdcall simulation_event_send_vehicle_trick(long index, long trick);

/* Asks the host to let the unit of a local player leave its seat. */
void __fastcall simulation_event_request_vehicle_exit(long index);

/* Tells the player of a unit that the exit of the teleporter is blocked. */
void __fastcall simulation_event_send_teleporter_blocked(long index);

/* Tells the player of a unit that the unit has picked up a weapon. */
void __fastcall simulation_event_send_pickup_weapon(long index, long definition);

/* Tells the player of a unit that the unit has picked up a grenade. */
void __fastcall simulation_event_send_pickup_grenade(long index, long definition);

/* Tells the player of a unit that the unit has picked up equipment that acts at once. */
void __fastcall simulation_event_send_pickup_powerup(long index, long definition);

/* Requests a weapon pickup using the modes of unit_pickup_request. */
void __fastcall simulation_event_request_weapon_pickup(long index, long target, short value);

/* Sends from the host that a unit leaves its seat in a vehicle. */
void __fastcall simulation_event_send_vehicle_exit(long index);

/* Sends from the host that a unit boards a vehicle. */
void __stdcall simulation_event_send_vehicle_board(long index);

/* Tells the host the type, origin and direction of the grenade a local player lets go of. */
void __fastcall simulation_event_request_grenade_release(
	long index, short value, point3f const *origin, vector3f const *direction);

/* Asks the host to let the unit of a local player put away the weapon in one hand. */
void __fastcall simulation_event_request_weapon_put_away(long index, short slot);

/* Asks the host to let the unit of a local player drop the weapon in one hand. */
void __fastcall simulation_event_request_weapon_drop(long index, short slot);

/* Sends the position of the Assault bomb effect from the host. A value of 0 means detonation and 1 means
   return. Only weapons of special kind 1 qualify. */
void __fastcall simulation_event_send_weapon_effect(long index, long value, point3f const *position);

/* Tells the player of a unit how many rounds the unit has picked up. The message names the item that the
   rounds came from (first_definition) if that is a weapon, else the weapon that they are for
   (second_definition). */
void __fastcall simulation_event_send_pickup_ammunition(
	long index, long first_definition, long second_definition, long count);

/* Sends that a unit reloads its weapon: from the host to the others, or from the client of its player. */
void __fastcall simulation_event_send_weapon_reload(long index);

/* Sends that a unit starts a melee attack on a target, from the host or from the client of its player.
   value is the kind of strike, 1 or 2. */
void __stdcall simulation_event_send_melee_start(long index, long target, long value);

/* Sends that a unit starts to throw a grenade of its current type, from the host or from the client of its
   player. */
void __stdcall simulation_event_send_grenade_start(long index);

/* The host sends the projectile's position and direction for detonation effects. */
void __stdcall simulation_event_send_projectile_effect(
	long index, short *material, vector3f const *vector, dword flags);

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
	long index, long parent, point3f const *point, short node, union s_world_location const *location);

/* The host sends the damage origin and effect from the s_damage_event at input for a broken surface. The
   direction is omitted only if its bytes match the zero vector or g_real_math_up3d. */
void __fastcall simulation_event_send_surface_damage(long first, long second, long third, byte const *input);

#endif
