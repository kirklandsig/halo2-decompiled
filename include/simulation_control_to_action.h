/* The simulation rebuilds one tick of a remote player's input from a control packet. */

#ifndef SIMULATION_CONTROL_TO_ACTION_H
#define SIMULATION_CONTROL_TO_ACTION_H

struct s_simulation_control_packet;
struct s_player_action;

/* Starts with player_action_initialize defaults. Expands the trigger and dry fire flags into
   button presses. Actions absent from the packet keep their defaults. On the console, an aim
   target needs a positive strength and an entity that resolves to a local object. */
void __fastcall simulation_control_to_player_action(
	const s_simulation_control_packet *input, s_player_action *action);

#endif
