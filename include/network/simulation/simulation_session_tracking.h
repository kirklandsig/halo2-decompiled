/* The simulation watcher (s_simulation_world_owner, kept in g_simulation_session_tracker) follows changes of host,
   machines and players in the network session and updates the simulation world. It also reports the connection stage
   that the joining screen uses to choose a message. */

#ifndef SIMULATION_SESSION_TRACKING_H
#define SIMULATION_SESSION_TRACKING_H

/* Shows how far this machine has come in joining the game. Without a world the stage is
   _connection_stage_none. Local games and pending map copies take precedence over connection
   states. In a game or match the watcher tries the world's state first, then the session's. */
enum e_connection_stage
{
	_connection_stage_none,
	_connection_stage_local_game,
	_connection_stage_waiting_for_map,
	_connection_stage_running,
	_connection_stage_hosting,             /* the host world is joining, or the session reports hosting */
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

/* Fills the watcher's machine list from the network session and finds the local machine in it. A session counts only
   with a nonzero state and a list of members. The watcher then registers with the network observer as an owner of its
   channels and takes the session's local member index. Without a session it searches the game options and leaves the
   index at NONE if no address matches. */
void __fastcall simulation_watcher_initialize_machines(s_simulation_world_owner *watcher);

/* Returns an e_connection_stage, from which session_join_get_progress chooses a message. */
long __fastcall simulation_watcher_get_connection_stage(s_simulation_world_owner *watcher);

/* Returns the last occupied machine slot with this address, or NONE if there is no match. */
long __fastcall simulation_watcher_find_machine(
	const s_simulation_world_owner *watcher, const s_machine_address *address);

/* Marks active players whose machines disappeared as having left. On the authority (the host, or this machine in a
   local game) they also lose their confirmation, which says that all clients taking part know the player. Their
   occupied world slots become invalid and cannot be confirmed again until their controllers are set up again.
   The same players can rejoin those slots. Saves the checked machine list and requests a fresh check of the
   session's players. */
void __fastcall simulation_watcher_update_machines(s_simulation_world_owner *watcher);

/* Starts the watcher over, without machines and players. */
void __fastcall simulation_watcher_reset(s_simulation_world_owner *watcher);

/* Rebuilds the watcher's player list from the game and saves the game's machines as the list last
   checked for departures. The current machine list stays as it is. Requests a player acknowledgment and
   a fresh check of the session's players, and clears player confirmations on the authority. */
void __fastcall simulation_watcher_rebuild_players(s_simulation_world_owner *watcher);

/* Returns true for pending machine changes or a live in-game session whose membership change
   count differs from player_update_number. Set that number to NONE to request another check.
   Returns false without a world or on a synchronous client, which gets changes in queued ticks. */
bool __fastcall simulation_watcher_changed(s_simulation_world_owner *watcher);

/* Applies changes to the watcher and appends each to updates, incrementing count. Allow up to three updates per
   addition. Checks a live in-game session when its membership change count advances or the watcher requests another
   check.
   Departures come first. Skips new players without a controller or with a user slot or controller already in use on
   their machine. Only appended changes need acknowledgment. */
void __stdcall simulation_watcher_collect_player_updates(
	s_simulation_world_owner *watcher, long *count, s_simulation_player_update *updates);

/* Follows host changes, updates membership and connections to remote machines (views) and returns true if play can
   continue. Local games need only a world. Network games also need a nonzero session state and an initialized session
   manager in a game or match. The host updates views while hosting and peers while established or leaving. Other
   nonzero states disconnect the world and return true. A failed role change, membership update or view update
   returns false. */
bool __fastcall simulation_watcher_update(s_simulation_world_owner *watcher);

#endif
