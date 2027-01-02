/* These functions build and read the control packets of players and actors (characters run by the AI). A packet
   carries movement, aim and weapon activity. Two functions report and apply the motion of the player's unit
   or the vehicle it drives, which travels separately. */

#ifndef SIMULATION_CONTROL_PACKETS_H
#define SIMULATION_CONTROL_PACKETS_H

#include "base_definitions.h"

struct s_player_object_motion;
struct s_object_aim_target;
struct s_simulation_control_packet;
struct s_unit_control_input;

/* Returns true if it writes the motion and entity identifier of the player's unit or the vehicle it drives.
   The entity must be a received one, which means that another machine owns it. Returns false and leaves
   result alone for other riders, a missing unit or an object without a received entity. */
bool __fastcall simulation_player_get_motion(long player_index, s_player_object_motion *result);

/* Fills the packet's trigger, dry fire and aim target fields for both hands. A dry fire is a rejected
   shot attempt. Clears the fields first and stops there if object_index is NONE.
   Tries held weapons, then vehicle weapons if both hands are empty. If still empty, fills each hand
   from mounted turrets. Reports charging or fire requests, consumes pending dry fires
   and takes the shared aim target from source for fire requests that need it. */
void __fastcall simulation_control_read_weapon_triggers(
	long object_index, s_object_aim_target *source, s_simulation_control_packet *result);

/* Builds a control packet from a player's action and the weapon activity of the player's unit. input_data is
   an s_player_action. Starts with the unit's weapon set and zoom, or NONE for both if object_index is NONE.
   Accepts requested slots only for a matching set identifier and a requested zoom only if it differs
   from NONE. If both hands select the same slot, the offhand goes empty.
   Reading each trigger clears the pending dry fire flag of its first barrel, if valid. */
void __fastcall simulation_control_from_player_action(
	s_simulation_control_packet *output, const byte *input_data, long object_index);

/* Rebuilds an actor's unit controls from a control packet.
   The actor uses the same transmitted direction for facing, aiming and looking. The packet carries no
   vertical throttle, so the unit receives zero on that axis. The actor ignores dry fire and motion
   sensor flags. An aim target needs a positive strength and a local object for its entity. */
void __fastcall simulation_control_to_actor_state(
	const s_simulation_control_packet *input, s_unit_control_input *state);

/* Corrects the player's living unit or the vehicle it drives to the motion that the player's machine reported.
   The object must have no parent. Drops a report that is off by more than 2 world units for a biped or 5 for
   a vehicle. */
void __fastcall simulation_player_apply_motion(long player_index, s_player_object_motion *motion);

#endif
