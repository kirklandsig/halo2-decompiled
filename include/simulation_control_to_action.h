/* The simulation rebuilds one tick of a remote player's input from a control packet. */

#ifndef SIMULATION_CONTROL_TO_ACTION_H
#define SIMULATION_CONTROL_TO_ACTION_H

struct s_simulation_control_packet;
struct s_player_action;

/* Starts with player_action_initialize defaults. An unresolved target and actions absent from the
   packet keep those defaults. */
void __fastcall simulation_control_to_player_action(
	const s_simulation_control_packet *input, s_player_action *action);

#endif
