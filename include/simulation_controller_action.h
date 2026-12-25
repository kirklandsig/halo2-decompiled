/* Gets the action that the simulation applies for a player on a tick of a network game. */

#ifndef SIMULATION_CONTROLLER_ACTION_H
#define SIMULATION_CONTROLLER_ACTION_H

struct s_simulation_controller;
struct s_player_action;

/* In modes 4 and 5, refreshes the remote player's action from the player's view on the host or the
   authority's view on a client. */
bool __stdcall simulation_controller_get_action(s_simulation_controller *controller, s_player_action *output);

#endif
