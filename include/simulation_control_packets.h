/* Control packets carry movement, aim and weapon activity for players and actors. */

#ifndef SIMULATION_CONTROL_PACKETS_H
#define SIMULATION_CONTROL_PACKETS_H

#include "base_definitions.h"
#include "layout_checks.h"

enum { _control_projectile_local = 1 };

// The barrel tag determines whether a fire request needs a separate shot event.
struct s_control_barrel_definition
{
	union { dword flags; byte flags_low; };
	byte unknown04[0x34 - 4];
	short projectile_mode;
	byte unknown36[0xec - 0x36];
};
CHECK_OFFSET(s_control_barrel_definition, projectile_mode, 0x34);
CHECK_SIZE(s_control_barrel_definition, 0xec);

struct s_player_object_motion;
struct s_object_relevance_source;
struct s_simulation_control_packet;
struct s_unit_control_input;

/* A driver sends the vehicle's motion. */
bool __fastcall simulation_player_get_motion(long player_index, s_player_object_motion *result);

/* Each hand has two trigger flags for held or charging weapons. The packet reports a dry fire once per
   hand, even if both triggers share a barrel. */
void __fastcall simulation_control_read_weapon_triggers(
	long object_index, s_object_relevance_source *source, s_simulation_control_packet *result);

/* The unit supplies the current weapon slots and zoom unless the player requests a change. A weapon choice
   must match the unit's weapon set, and the two hands cannot use the same slot. */
void __fastcall simulation_control_from_player_action(
	s_simulation_control_packet *output, const byte *input, long object_index);

/* The actor uses the same transmitted direction for facing, aiming and looking. The packet carries no
   vertical throttle, so the unit receives zero on that axis. */
void __fastcall simulation_control_to_actor_state(
	const s_simulation_control_packet *input, s_unit_control_input *state);

/* The update applies to the player's living unit or the vehicle it drives. The object must have no parent.
   Mode 2 identifies motion from the player's machine and rejects large position errors. */
void __fastcall simulation_player_apply_motion(long player_index, s_player_object_motion *motion);

#endif
