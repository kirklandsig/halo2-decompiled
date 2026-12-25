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

/* Returns the stage that session_join_get_progress uses to choose a message. */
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

/* Reports pending machine changes or a new membership change count in a live session of type 4. A
   synchronous client (world state 3) always returns false. */
bool __fastcall simulation_watcher_changed(s_simulation_world_owner *watcher);

/* Records departures before applying configuration changes and adding players to the watcher. Skips a new
   player with no gamepad or whose controller or gamepad index is already in use on the same machine. */
void __stdcall simulation_watcher_collect_player_updates(
	s_simulation_world_owner *watcher, long *count, s_simulation_player_update *updates);

/* Matches the world role, machines and views to the live session. */
bool __fastcall simulation_watcher_update(s_simulation_world_owner *watcher);

#endif
