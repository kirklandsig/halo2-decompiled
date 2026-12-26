/* Gets the action that the simulation applies for a player on a tick of a network game. */

#ifndef SIMULATION_CONTROLLER_ACTION_H
#define SIMULATION_CONTROLLER_ACTION_H

#include "simulation_view_records.h"

enum
{
	_control_local = 0,
	_control_local_client = 1,
	_control_send_only = 2,
	_control_remote_synchronous = 3,
	_control_remote_on_host = 4,
	_control_remote_on_client = 5
};

/* The controller's view of s_simulation_world_player. datum_index includes the player salt.
   The controller uses a world pointer and a typed action where the world stores an address and words.
   Both indices and control_mode are NONE in a vacant slot. */
struct s_simulation_controller
{
	long player_index; /* slot in the world and control channel */
	long datum_index;
	long control_mode; /* where to read this player's actions */
	t_player_key key;
	s_machine_address machine;
	byte field_1e[2];
	c_simulation_world_state *world;
	bool is_invalidated; /* The watcher invalidated this slot, preventing confirmation. */
	bool is_confirmed;
	byte unknown26[2];
	long state_time; /* game tick of the cached action, NONE before the first */
	s_player_action action;
};
CHECK_SIZE(s_simulation_controller, 0x88);
CHECK_OFFSET(s_simulation_controller, action, 0x2c);

static inline bool controller_world_is_authority(c_simulation_world_state *world)
{
	return world->state != _world_synchronous_client && world->state != _world_distributed_client;
}

/* Refreshes distributed remote input from the player's view on the host or the authority's view on a client.
   Copies the cached action only if valid and younger than control_expiry_time seconds. Returns false for
   send-only players or missing, invalid or expired actions and leaves output untouched. */
bool __stdcall simulation_controller_get_action(s_simulation_controller *controller, s_player_action *output);

#endif
