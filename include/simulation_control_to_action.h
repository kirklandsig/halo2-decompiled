/* The simulation rebuilds one tick of a remote player's input from a control packet. */

#ifndef SIMULATION_CONTROL_TO_ACTION_H
#define SIMULATION_CONTROL_TO_ACTION_H

struct s_weapon_activity_result;
struct s_player_action;

/* The packet carries four button flags and two triggers per hand. The action keeps its default target
   unless at least one aim weight is positive and the entity maps to a local object. */
void __fastcall simulation_control_to_player_action(
	const s_weapon_activity_result *input, s_player_action *action);

#endif
