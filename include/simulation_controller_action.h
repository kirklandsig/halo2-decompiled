/* Gets the action that the simulation applies for a player on a tick of a network game. */

#ifndef SIMULATION_CONTROLLER_ACTION_H
#define SIMULATION_CONTROLLER_ACTION_H

#include "simulation_view_records.h"

enum
{
	_world_synchronous_client = 3,
	_world_distributed_client = 5,
	_control_local_client = 1,
	_control_send_only = 2,
	_control_remote_on_host = 4,
	_control_remote_on_client = 5
};

/* This is the controller view of s_simulation_world_player. Local players use control_mode 0 except
   on distributed clients, where they use 1. Remote players use 3 in synchronous games, 4 on a
   distributed host and 5 on a distributed client. */
struct s_simulation_controller
{
	long player_index;
	long game_player_index;
	long control_mode;
	t_player_key key;
	s_machine_address machine;
	byte field_1e[2];
	c_simulation_world_state *world;
	bool has_left_game;
	bool is_confirmed;
	byte field_26[2];
	long state_time;
	s_player_action action;
};
CHECK_SIZE(s_simulation_controller, 0x88);
CHECK_OFFSET(s_simulation_controller, action, 0x2c);

static inline bool controller_world_is_authority(c_simulation_world_state *world)
{
	return world->state != _world_synchronous_client && world->state != _world_distributed_client;
}

/* In modes 4 and 5, refreshes the remote player's action from the player's view on the host or the
   authority's view on a client. */
bool __stdcall simulation_controller_get_action(s_simulation_controller *controller, s_player_action *output);

#endif
