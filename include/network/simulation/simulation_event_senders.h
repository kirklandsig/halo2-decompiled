/* These functions tell the other machines of a distributed game what happens on this one. The host marks changes to
   the game engine's globals, player game state and breakable surfaces. The game engine holds the rules of a
   multiplayer game. The host also reports pickups, broken surfaces and projectile effects. Clients request actions
   for their own units. Both sides report weapon and vehicle actions. */

#ifndef SIMULATION_EVENT_SENDERS_H
#define SIMULATION_EVENT_SENDERS_H

#include "base_definitions.h"
#include "object_queries.h"

union point3f;
union vector3f;
struct s_damage_event;

/* A place in the level, given by its leaf, cluster and structure. s_location in object_queries.h has the same
   layout and explains these parts. A projectile attachment carries the eight bytes of the impact location. */
union s_world_location
{
	struct
	{
		long leaf_index; /* NONE if the caller supplied no location */
		short cluster_index; /* NONE with no location */
		short structure_index;
	};
	byte bytes[sizeof(s_location)];
};

/* Marks parts of the game engine globals as changed, so that the host sends them. mask takes the
   k_match_update_... bits of game_engine_globals_update.h and those of the current type of game. For flags and bombs these
   are k_ctf_update_..._mask in ctf_assault_engine.h. */
void __stdcall game_engine_globals_mark_changed(dword mask);

/* Marks parts of the game engine state of a player as changed, so that the host sends them. mask takes the
   k_player_update_..._flag bits of player_update_fields.h. */
void __stdcall game_engine_player_mark_changed(short player_slot, dword mask);

/* Marks a breakable surface as changed, so that the host sends the state of its group. An instance of NONE means
   the structure itself. */
void __fastcall breakable_surface_mark_changed(long breakable_index, long instance_index);

/* Asks the host to let the unit of a local player turn a vehicle over. */
void __fastcall simulation_event_request_vehicle_flip(long unit_index, long vehicle_index);

/* Asks the host to let the unit of a local player use a device. */
void __fastcall simulation_event_request_device_touch(long unit_index, long device_index);

/* Sends the player slots of the betrayer and victim to request removal of the betrayer. */
void __fastcall simulation_event_request_player_boot(long betrayer_index, long victim_index);

/* Asks the host to let the unit of a local player enter a seat of a vehicle. */
void __fastcall simulation_event_request_vehicle_entry(long unit_index, long vehicle_index, short seat_index);

/* Reports a vehicle's trick from the controlling client to the host and from the host to the other clients.
   trick is none (0), a left roll (1), a right roll (2) or a loop (3).
   A vehicle without a controlling player of its own uses the driver's player. */
void __stdcall simulation_event_send_vehicle_trick(long vehicle_index, long trick);

/* Asks the host to let the unit of a local player leave its seat. */
void __fastcall simulation_event_request_vehicle_exit(long unit_index);

/* Tells the unit's controlling player that a teleporter is blocked. This message and the pickups below go from the
   host to that player's machine alone. A missing unit or player suppresses them, and so does a pickup without
   an item definition. */
void __fastcall simulation_event_send_teleporter_blocked(long unit_index);

/* Reports a weapon pickup to the controlling player. */
void __fastcall simulation_event_send_pickup_weapon(long unit_index, long definition_index);

/* Reports a grenade pickup to the controlling player. */
void __fastcall simulation_event_send_pickup_grenade(long unit_index, long definition_index);

/* Reports a powerup pickup to the controlling player. */
void __fastcall simulation_event_send_pickup_powerup(long unit_index, long definition_index);

/* Asks the host to let the unit of a local player pick up a weapon. pickup_mode is _give_weapon_primary (3) or
   _give_weapon_offhand (5) for a free hand. _give_weapon_replace_primary (4) and _give_weapon_replace_offhand (6)
   replace the weapon in the corresponding hand. */
void __fastcall simulation_event_request_weapon_pickup(long unit_index, long weapon_index, short pickup_mode);

/* The host reports the seat the unit is leaving. Both the vehicle and seat must still be set. */
void __fastcall simulation_event_send_vehicle_exit(long unit_index);

/* The host reports that a unit starts to board a vehicle. The boarding seat targets another seat, which can
   be empty. The host reports boarding only while the unit has a vehicle and a seat. */
void __stdcall simulation_event_send_vehicle_board(long unit_index);

/* Tells the host the type, origin and direction of a grenade that a local player's unit released. Sends nothing if
   the unit has no valid grenade selected. */
void __fastcall simulation_event_request_grenade_release(
	long unit_index, short grenade_type, point3f const *origin, vector3f const *direction);

/* Requests that the local unit put away the weapon in hand 0 (the main hand) or 1 (the offhand). An empty hand
   sends nothing. */
void __fastcall simulation_event_request_weapon_put_away(long unit_index, short hand);

/* Requests that the local unit drop the weapon in hand 0 (the main hand) or 1 (the offhand). An empty hand
   sends nothing. */
void __fastcall simulation_event_request_weapon_drop(long unit_index, short hand);

/* The host sends the Assault bomb effect at position, 0 for detonation and 1 for return. Requires
   a replicated weapon of the flag or bomb kind. */
void __fastcall simulation_event_send_weapon_effect(long weapon_index, long effect_kind, point3f const *position);

/* Reports the number of rounds picked up to the controlling player. Both definitions must be present.
   Names the source item if it is a weapon, otherwise the weapon that takes the ammunition. */
void __fastcall simulation_event_send_pickup_ammunition(
	long unit_index, long source_definition, long receiving_weapon_tag, long rounds);

/* Reports a reload from the local client or from the host excluding the controlling player's machine. */
void __fastcall simulation_event_send_weapon_reload(long unit_index);

/* The host or the controlling client reports the start of a melee attack, a normal strike (1) or a lunge (2).
   target_index can be NONE. Damage travels in a separate event. */
void __stdcall simulation_event_send_melee_start(long unit_index, long target_index, long strike_type);

/* The host or the controlling client reports the start of a throw with the selected grenade type. */
void __stdcall simulation_event_send_grenade_start(long unit_index);

/* Sends the detonation effects of a projectile from the host, with its position and direction in the world. The
   projectile needs an entity. flags are e_projectile_effect_flags: a single detonation, a combined one, material
   effects and the detonation sound.
   Only k_material_effect_flag requires and sends both material and surface_normal. */
void __stdcall simulation_event_send_projectile_effect(
	long projectile_index, short *material, vector3f const *surface_normal, dword flags);

/* The host reports where a projectile stuck to an object or, for a parent of NONE, to the world.
   Without a location, only the current structure index is known. */
void __fastcall simulation_event_send_projectile_attached(
	long projectile_index, long parent_index, point3f const *point, short node,
	union s_world_location const *location);

/* Reports from the host that a surface broke, with the damage effect and origin of the damage event. The
   direction is omitted only if its bytes match the zero vector or g_real_math_up3d. */
void __fastcall simulation_event_send_surface_damage(
	long instance_index, long breakable_index, long collision_surface_index, s_damage_event const *damage_event);

#endif
