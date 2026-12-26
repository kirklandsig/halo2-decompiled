/* Control packets carry movement, aim and weapon activity for players and actors. */

#ifndef SIMULATION_CONTROL_PACKETS_H
#define SIMULATION_CONTROL_PACKETS_H

#include "base_definitions.h"
#include "layout_checks.h"

enum { _control_projectile_local = 1 };

/* The barrel tag determines whether a fire request needs a separate shot event. */
struct s_control_barrel_definition
{
	union
	{
		dword flags;
		byte flags_low;
	};
	byte unknown04[0x34 - 4];
	short projectile_mode; /* _control_projectile_local lets the receiver fire from the controls */
	byte unknown36[0xec - 0x36];
};
CHECK_OFFSET(s_control_barrel_definition, projectile_mode, 0x34);
CHECK_SIZE(s_control_barrel_definition, 0xec);

struct s_player_object_motion;
struct s_object_relevance_source;
struct s_simulation_control_packet;
struct s_unit_control_input;

/* Writes motion for the player's unit or the vehicle it drives. Returns false and leaves result alone
   for other riders, a missing unit or an object without a received entity. */
bool __fastcall simulation_player_get_motion(long player_index, s_player_object_motion *result);

/* Clears trigger, dry fire and target data first, stopping there if object_index is NONE.
   Tries held weapons, vehicle weapons and mounted turrets in order, stopping at the first pair
   with either hand occupied. Reports charging or fire requests, consumes pending dry fires
   and takes the shared aim target from source for fire requests that need it. */
void __fastcall simulation_control_read_weapon_triggers(
	long object_index, s_object_relevance_source *source, s_simulation_control_packet *result);

/* Reads an s_player_action. Starts with the unit's weapon set and zoom, or NONE for both if
   object_index is NONE. Accepts requested slots only for a matching set identifier and a requested
   zoom only if it differs from NONE. If both hands select the same slot, the offhand goes empty. */
void __fastcall simulation_control_from_player_action(
	s_simulation_control_packet *output, const byte *input_data, long object_index);

/* The actor uses the same transmitted direction for facing, aiming and looking. The packet carries no
   vertical throttle, so the unit receives zero on that axis. The actor ignores dry fire and motion
   sensor flags. An aim target needs a positive strength and a local object for its entity. */
void __fastcall simulation_control_to_actor_state(
	const s_simulation_control_packet *input, s_unit_control_input *state);

/* The update applies to the player's living unit or the vehicle it drives. The object must have no parent.
   Ignores position errors greater than 2 world units for a biped or 5 for a vehicle. */
void __fastcall simulation_player_apply_motion(long player_index, s_player_object_motion *motion);

#endif
