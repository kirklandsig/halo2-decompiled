/* The simulation rebuilds one tick of a remote player's input from a control packet. */

#ifndef SIMULATION_CONTROL_TO_ACTION_H
#define SIMULATION_CONTROL_TO_ACTION_H

struct s_simulation_control_packet;
struct s_player_action;

// Unpack the four buttons and both hands' triggers. An unresolved entity leaves the default target in place.
void __fastcall simulation_control_to_player_action(
	const s_simulation_control_packet *input, s_player_action *action);

#endif
