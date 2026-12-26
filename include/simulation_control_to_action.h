/* The simulation rebuilds one tick of a remote player's input from a control packet. */

#ifndef SIMULATION_CONTROL_TO_ACTION_H
#define SIMULATION_CONTROL_TO_ACTION_H

struct s_simulation_control_packet;
struct s_player_action;

/* Rebuilds a player's action from a control packet. It starts with the defaults of player_action_initialize,
   which the actions absent from the packet keep. The trigger flags and the dry fire flags (a pull on an empty
   weapon) expand into button presses. An aim target is taken only if its entity resolves to a local object
   and, on the console, if it has a positive strength. */
void __fastcall simulation_control_to_player_action(
	const s_simulation_control_packet *input, s_player_action *action);

#endif
