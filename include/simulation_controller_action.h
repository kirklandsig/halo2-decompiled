/* Gets the action that the simulation applies for a player on a tick of a network game. */

#ifndef SIMULATION_CONTROLLER_ACTION_H
#define SIMULATION_CONTROLLER_ACTION_H

#include "simulation_view_records.h"

/* Where the actions of a player come from. simulation_world_add_player chooses the mode by the kind of game
   and by whether the player sits at this machine. */
enum
{
	_control_local = 0, /* this machine */
	_control_local_client = 1, /* this machine, which also sends them to the host of a distributed game */
	_control_send_only = 2, /* sent to the host but never applied here. No player gets this mode */
	_control_remote_synchronous = 3, /* the tick updates of a synchronous game */
	_control_remote_on_host = 4, /* control packets from the player's machine */
	_control_remote_on_client = 5 /* control packets from the host */
};

/* The controller's view of s_simulation_world_player. datum_index includes the player's salt, the high half
   of the index that tells successive players in one slot apart.
   The controller uses a world pointer and a typed action where the world stores an address and words.
   Both indices and control_mode are NONE in a vacant slot. */
struct s_simulation_controller
{
	long player_index; /* slot in the world and control channel */
	long datum_index;
	long control_mode; /* where to read this player's actions */
	t_player_key key;
	s_machine_address machine;
	byte pad_1e[2];
	c_simulation_world_state *world;
	bool is_invalidated; /* The host sets it when the player or their machine has gone. Such a slot cannot be confirmed. */
	bool is_confirmed;
	byte unknown26[2];
	long state_time; /* game tick of the cached action, NONE before the first */
	s_player_action action;
};
CHECK_SIZE(s_simulation_controller, 0x88);
CHECK_OFFSET(s_simulation_controller, action, 0x2c);

/* Tells whether this machine decides the game: true in every world role but the two of a client. */
static inline bool controller_world_is_authority(c_simulation_world_state *world)
{
	return world->state != _world_synchronous_client && world->state != _world_distributed_client;
}

/* Writes the action to apply for a player and returns true, or returns false and leaves output untouched.
   In a distributed game it first takes any new control packet of a remote player, on the host from the player's
   machine and on a client from the host. The cached action must be valid and younger than control_expiry_time
   seconds. Players in send-only mode never have one. */
bool __stdcall simulation_controller_get_action(s_simulation_controller *controller, s_player_action *output);

#endif
