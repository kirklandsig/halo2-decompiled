/* The simulation watcher (g_simulation_session_tracker), which follows the machines and players of the
   network session for the simulation world. */

#ifndef SIMULATION_SESSION_TRACKING_H
#define SIMULATION_SESSION_TRACKING_H

struct s_simulation_world_owner;
struct s_machine_address;
struct s_simulation_player_update;

/* Sets up the machines of the watcher and the local one from the session, or else from the game options.
   The address of a machine is the six bytes at offset 10 of its session member. */
void __fastcall simulation_watcher_initialize_machines(s_simulation_world_owner *watcher);

/* How far this machine is with getting into the running game. Without an answer from the simulation world, the
   state of the network session tells it. */
enum e_connection_stage
{
	_connection_stage_none,
	_connection_stage_local_game,
	_connection_stage_waiting_for_map,
	_connection_stage_running,
	_connection_stage_hosting,             /* the host waits for the machines of its game */
	_connection_stage_host_handoff,
	_connection_stage_disbanding,
	_connection_stage_host_transition,
	_connection_stage_election,
	_connection_stage_in_session,          /* a peer of the host, whose world has not begun to join */
	_connection_stage_joining_world,
	_connection_stage_joining_session,
	_connection_stage_leaving_join,
	_connection_stage_leaving
};

/* Returns an e_connection_stage, from which session_join_get_progress chooses a message. */
long __fastcall simulation_watcher_get_connection_stage(s_simulation_world_owner *watcher);

/* Finds the machine with an address among those of the watcher, or NONE. */
long __fastcall simulation_watcher_find_machine(
	const s_simulation_world_owner *watcher, const s_machine_address *address);

/* Makes the players leave whose machines have gone, and marks them as changed in the world of a host. Then
   remembers the machines as those the players were checked against (checked_machine_mask and
   checked_machine_addresses). */
void __fastcall simulation_watcher_update_machines(s_simulation_world_owner *watcher);

/* Starts the watcher over, without machines and players. */
void __fastcall simulation_watcher_reset(s_simulation_world_owner *watcher);

void __fastcall simulation_watcher_rebuild_players(s_simulation_world_owner *watcher);

/* Reports pending machine changes or a new membership change count in a live session that plays a game. A
   synchronous client always returns false, since its changes come in queued ticks. */
bool __fastcall simulation_watcher_changed(s_simulation_world_owner *watcher);

/* Records departures before applying configuration changes and adding players to the watcher. Skips a new
   player with no gamepad or whose controller or gamepad index is already in use on the same machine. */
void __stdcall simulation_watcher_collect_player_updates(
	s_simulation_world_owner *watcher, long *count, s_simulation_player_update *updates);

/* Matches the world role, machines and views to the live session. */
bool __fastcall simulation_watcher_update(s_simulation_world_owner *watcher);

#endif
