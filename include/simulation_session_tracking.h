/* The simulation watcher (g_simulation_session_tracker) follows changes of host, machines and
   players in the network session and updates the simulation world.
   It also reports the connection stage that the joining screen uses to choose a message. */

#ifndef SIMULATION_SESSION_TRACKING_H
#define SIMULATION_SESSION_TRACKING_H

/* Shows how far this machine has come in joining the game. Without a simulation world the stage is
   _connection_stage_none. If the world gives no stage and the session manager is in a game or match,
   the watcher uses the network session's state. */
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
	_connection_stage_in_session,          /* the peer has an established session but no connection stage from the world */
	_connection_stage_joining_world,
	_connection_stage_joining_session,
	_connection_stage_leaving_join,
	_connection_stage_leaving
};

struct s_simulation_world_owner;
struct s_machine_address;
struct s_simulation_player_update;

/* Copies machine addresses and identifies the local machine from session membership. The watcher
   uses a session with a nonzero state and a roster and registers itself with the channel monitor.
   Without a session it uses the game options. */
void __fastcall simulation_watcher_initialize_machines(s_simulation_world_owner *watcher);

/* Returns an e_connection_stage, from which session_join_get_progress chooses a message. */
long __fastcall simulation_watcher_get_connection_stage(s_simulation_world_owner *watcher);

/* Returns the last occupied machine slot with this address, or NONE if there is no match. */
long __fastcall simulation_watcher_find_machine(
	const s_simulation_world_owner *watcher, const s_machine_address *address);

/* Marks players whose machines disappeared as having left. The host invalidates their world slots.
   Saves the checked machine list and forces a fresh check of the session's players. */
void __fastcall simulation_watcher_update_machines(s_simulation_world_owner *watcher);

/* Starts the watcher over, without machines and players. */
void __fastcall simulation_watcher_reset(s_simulation_world_owner *watcher);

/* Rebuilds the watcher's player list from the game and saves the game's machines as the list last
   checked for departures. The current machine list stays as it is. Requests a player acknowledgment and
   a fresh check of the session's players, and clears player confirmations on the authority. */
void __fastcall simulation_watcher_rebuild_players(s_simulation_world_owner *watcher);

/* Returns true if the watcher has pending machine changes or a live in-game session has a new
   membership change count. Pending machine changes count even without a session.
   Returns false without a world. A synchronous client always returns false because it receives
   changes in queued ticks. */
bool __fastcall simulation_watcher_changed(s_simulation_world_owner *watcher);

/* Appends player changes to updates and increments count for each.
   Runs only for a live in-game session whose membership change count differs from the watcher's
   last player check. Records departures before settings and additions.
   Skips a new player if the session has no controller index for that player yet.
   Also skips the player if another active player on the same machine already uses
   that user slot or controller index. */
void __stdcall simulation_watcher_collect_player_updates(
	s_simulation_world_owner *watcher, long *count, s_simulation_player_update *updates);

/* Follows host changes, updates membership and views and returns true if the simulation can continue.
   Each view tracks a connection to a remote machine. The host updates its views of clients only
   while hosting. A peer updates its view of the host while established or leaving.
   Other nonzero session states disconnect the world and return true.
   Local games succeed immediately. Returns false without a world or if a transition or update fails.
   A network game also requires a session in a nonzero state and a session manager in a game or match. */
bool __fastcall simulation_watcher_update(s_simulation_world_owner *watcher);

#endif
