/* The session manager keeps the party together while players join another game, look for a match
   and return to the lobby. It tracks the party, the session being joined and the match separately.
   Start with s_session_states for the manager's records and network_session_manager_update for each update.
   The matchmaking_progress_set functions record matchmaking progress. */

#ifndef PARTY_AND_MATCH_SESSIONS_H
#define PARTY_AND_MATCH_SESSIONS_H

#include "base_definitions.h"
#include <xtl.h>
#include "session_states.h"
#include "network_message_types.h"
#include "network_session_description.h"

/* The part of the manager that its states use: s_session_states from the state field on. Each state points there
   as its owner. session_owner_update passes the saved data to the requested state when it enters. */
struct s_session_owner_view
{
	long state;                     /* an e_session_manager_state */
	c_session_state *states[k_session_manager_state_count];
	void *session_list;             /* an s_network_session_list */
	c_network_game_session *party_session;
	c_network_game_session *joining_session;
	c_network_game_session *match_session;
	void *client;                   /* a c_session_client */
	long out_of_band_sender;        /* the address of an s_network_message_gateway: messages outside a connection */
	long observer;                  /* the address of an s_network_observer: a channel to each other machine */
	bool is_changing_state;
	bool is_updating_state;
	bool state_change_pending;
	byte padding_before_requested_state;
	long requested_state; /* e_session_manager_state when state_change_pending is set. */
	long data_size; /* Bytes to pass to enter. */
	byte transition_data[sizeof(long)]; /* s_session_owner clears the whole word before copying. */
};

/* Common prefix of the manager's ten c_session_state objects. */
struct s_session_state_view
{
	void *vtable;
	long index; /* e_session_manager_state, also the slot in the owner's table. */
	s_session_owner_view *owner;
	bool skip_cleanup; /* Keep the match session open on entry. */
	bool exits_on_party_loss;
	byte padding_after_exits_on_party_loss[2];
};

/* The joining state keeps the requested players and the target until the party transfers
   or the attempt ends. Times are network clock readings in milliseconds. */
struct s_session_state_joining_view
{
	void *vtable;
	long index; /* e_session_manager_state, also the slot in the owner's table. */
	s_session_owner_view *owner;
	bool skip_cleanup; /* Keep the match session open on entry. */
	bool exits_on_party_loss;
	byte padding_after_exits_on_party_loss[2];
	bool needs_target_lookup;
	bool can_join_private; /* Allow a private session with room for all local players. */
	byte target[sizeof(XONLINE_FRIEND)]; /* The lookup uses the friend's sessionID. */
	bool has_target_parameters;
	byte padding_before_destination[3];
	s_session_join_destination destination;
	long user_count;
	byte users[MAXIMUM_PLAYERS_PER_MACHINE * sizeof(XUID)]; /* Local players joining together. */
	long last_target_send_time;
	bool has_started_party_join;
	bool is_cancel_requested;
	byte padding_before_last_cancel_request_time[2];
	long last_cancel_request_time;
	long lookup_task_index; /* Online session lookup, or NONE. */
	long qos_lookup_index; /* Host probe, or NONE. */
	bool is_target_ready;
	bool has_started_connection;
	byte padding_before_party_transfer_start_time[2];
	long party_transfer_start_time;
	long party_ready_time;
	long join_result; /* e_joining_state_result, zero while pending. */
};

/* Another name for c_network_game_session, which s_session_states and network_session_manager_get_active use for the
   three sessions. It has no definition of its own, so their users cast the pointer to c_network_game_session.
   It has nothing to do with s_session_state_view above, which is a state of the manager. */
struct s_network_session_state_view;

/* The manager owns all ten states and the client that answers requests to join the match.
   s_session_owner_view starts at state and uses the game session pointers passed to the states. */
struct s_session_states
{
	byte initialized;
	byte padding_before_state[3];
	long state;                     /* an e_session_manager_state */
	c_session_state *states[k_session_manager_state_count];
	void *session_list;             /* an s_network_session_list */
	s_network_session_state_view *party_session;
	s_network_session_state_view *joining_session;
	s_network_session_state_view *match_session;
	void *client_pointer; /* Points to client below. */
	long out_of_band_sender;        /* the address of an s_network_message_gateway */
	long observer;                  /* the address of an s_network_observer */
	bool is_changing_state;
	bool is_updating_state;
	bool state_change_pending;
	byte padding_before_requested_state;
	long requested_state; /* e_session_manager_state when state_change_pending is set. */
	long data_size; /* Bytes to pass to enter. */
	byte transition_data[sizeof(long)];
	c_session_state_none state_none;
	c_session_state_pre_game state_pre_game;
	c_session_state_start_game state_start_game;
	c_session_state_in_game state_in_game;
	c_session_state_post_game state_post_game;
	c_session_state_joining state_joining;
	c_session_state_matchmaking state_matchmaking;
	c_session_state_start_match state_start_match;
	byte padding_before_state_in_match[4]; /* The padding puts the first of the two game ID words on an 8-byte boundary. */
	c_session_state_in_match state_in_match;
	c_session_state_post_match state_post_match;
	c_session_client client;

	s_session_states();
};

CHECK_OFFSET(s_session_states, client_pointer, 0x40);
CHECK_OFFSET(s_session_states, out_of_band_sender, 0x44);
CHECK_OFFSET(s_session_states, transition_data, 0x58);

struct s_matchmaking_progress;

extern s_session_states g_session_lifecycle_state;

/* Register a state in its owner's table at the e_session_manager_state index. */
inline void session_state_initialize(s_session_state_view *state, s_session_owner_view *owner, long index,
	bool exits_on_party_loss, bool skip_cleanup)
{
	state->owner = owner;
	state->index = index;
	state->exits_on_party_loss = exits_on_party_loss;
	state->skip_cleanup = skip_cleanup;
	state->owner->states[index] = (c_session_state *)state;
}

/* Remove the state from its owner's table and clear the back pointer. */
inline void session_state_dispose(s_session_state_view *state)
{
	state->owner->states[state->index] = NULL;
	state->owner = NULL;
}

/* Register the joining state with no lookup or probe. Set its initial result to failed. */
void session_state_joining_initialize(c_session_state_joining *joining, s_session_owner *owner);

/* Gives the number of players in the match that matchmaking is filling and the playlist's limits on it.
   Returns true when matchmaking is running and the party can read these counts from a live match
   that it has not begun to leave. The party must be gathering players, preparing its match to start
   or waiting for the other host to start. Counts stop when the manager enters the start-match state.
   Opening a match also counts as the gathering step, but its player counts are not available yet.
   The match can already have the ID of its online round.
   Supply the addresses of three longs for the player count, maximum and minimum. Pass 0 for an unwanted count.
   If the playlist lookup fails, requesting the maximum writes the session capacity to both limits,
   so supply both addresses. In that case, requesting only the minimum leaves it unchanged even on success. */
bool __stdcall network_session_manager_player_counts(long players, long maximum, long minimum);

/* Return true if the manager has a party session. This and the other session lookups
   write through session only on success and accept NULL to test for existence. */
bool __fastcall network_session_manager_get_party(c_network_game_session **session);

/* Returns true if a match session is in use, even while matchmaking is still joining it. */
bool __fastcall network_session_manager_get_match(c_network_game_session **session);

/* Returns whether the manager is in its joining state. */
bool __fastcall network_session_manager_is_joining(void);

/* Asks the joining state to cancel a join under way, if this machine leads the party or has none. */
void __fastcall network_session_manager_request_join_cancellation(void);

/* Returns whether there is a party session that this machine has not begun to leave. */
bool __fastcall network_session_manager_has_active_party(void);

/* Requests an early end without statistics if this session owns the online round, the match
   this console registers with the online service. During a round the session must be in use and have a key. */
void __fastcall network_session_end_round_early(c_network_game_session *session);

/* Advances the state and updates the listings that advertise the party and match if the manager is initialized.
   If no open session with a key matches the round's saved session ID, the manager requests an early end
   and cancels any request to skip statistics. */
void __fastcall network_session_manager_update(void);

/* Leave the party session if it is still in use, even if departure has begun.
   Close it immediately when close is true. Otherwise request to leave it. */
void __fastcall network_session_manager_leave_party(bool close);

/* Leave the match session if it is still in use, even if departure has begun.
   Close it immediately when close is true. Otherwise request to leave it. */
void __fastcall network_session_manager_leave_match(bool close);

/* Close both sessions and enter the no-session state immediately. */
void __fastcall network_session_manager_reset(void);

/* Returns whether the party's session is live and offline. */
bool __fastcall network_session_manager_party_is_offline(void);

/* Returns the e_matchmaking_status of the search. Once the search has found a match that is starting, in play or over,
   it returns the status of the start-match state instead, even if the party goes straight to post-match. */
long __fastcall network_session_manager_get_matchmaking_status(void);

/* Returns the e_matchmaking_status that the party's host publishes to the members,
   or _matchmaking_status_inactive without a live party. */
long __fastcall network_session_manager_get_lobby_status_code(void);

/* Clears the lobby status if this machine leads and hosts a live party.
   A leader on another machine tries to send the request if it has a channel to the host. */
void __fastcall network_session_manager_clear_lobby_status_code(long unused_value);

/* Returns the seconds left in a live match's start-match countdown, or NONE otherwise. */
long __fastcall network_session_manager_get_countdown_seconds(void);

/* Ask the party to stop the search. The manager first requests an early end to any online round
   without statistics. Both actions apply only during matchmaking. */
void __fastcall network_session_manager_request_matchmaking_stop(void);

/* Asks the party to go back to lobby mode if this machine leads it.
   Returns true for anyone in pre-game and false in the no-session state, both without a request.
   In other states only the leader of a live party makes the request and gets true.
   A peer can get true before the host acts or even without a channel to the host. */
bool __fastcall network_session_manager_return_to_lobby(void);

/* Returns true if the session the game currently uses exists.
   The game uses the party's session through joining and the match session from start-match through post-match.
   During matchmaking it uses the party's session unless a match exists and the live party's
   hopper (playlist settings) has an unrestricted party size. */
bool __fastcall network_session_manager_get_session(c_network_game_session **session);

/* Returns true if either session is in use. Selects the match session if available, otherwise the party's. */
bool __fastcall network_session_manager_get_any_session(c_network_game_session **session);

/* Returns true if this machine hosts the party's session over System Link. */
bool __fastcall network_session_manager_get_hosted_session(c_network_game_session **session);

/* Record that matchmaking is gathering players or waiting to start.
   Each update stores 0 to 1023 seconds and clears the other counts and timers. */
void __fastcall matchmaking_progress_set_gathering(s_matchmaking_progress *value, long remaining_gather_time);
void __fastcall matchmaking_progress_set_waiting_to_start(s_matchmaking_progress *value, long remaining_start_time);

/* Records a search for games. Clamps both search steps to 0 through 15,
   results to 0 through 63 and players to 0 through 1023. */
void __fastcall matchmaking_progress_set_searching(
	s_matchmaking_progress *value, long search_step, long maximum_search_step, long valid_result_count,
	long public_player_count);

/* Records a wait for members to be ready and clears all counts and timers. */
void __fastcall matchmaking_progress_set_waiting_for_members(s_matchmaking_progress *value);

/* Initializes the session manager and always returns true.
   Attaches the client to the match, registers the ten states and initializes the listings.
   out_of_band_sender is the address of the s_network_message_gateway, which exchanges messages with machines
   outside a connection. observer is the address of the s_network_observer, which keeps a channel to each other
   machine. session_list is the s_network_session_list. */
bool __fastcall network_session_manager_initialize(
	long out_of_band_sender, long observer, void *session_list, c_network_game_session *party_session,
	c_network_game_session *joining_session, c_network_game_session *match_session);

/* Shuts down the manager and refuses pending joins. The owner keeps its session pointers.
   Pending listing deletions stay open. */
void __fastcall network_session_manager_dispose(void);

/* Requests a join using the friend's session ID in target, an XONLINE_FRIEND.
   can_join_private allows a private session with enough private slots for all local players.
   For both joins, users points to the account IDs (XUIDs) of user_count local players, up to four.
   Both request an early end without statistics for any online round, even on rejection. */
void __fastcall network_session_manager_join(
	const void *target, long user_count, const void *users, bool can_join_private);

/* Requests a join using a search result's description, skipping the friend lookup. */
void __fastcall network_session_manager_join_description(
	const s_session_description *description, long user_count, const void *users);

/* Returns true if this machine successfully hosts a new party session of the given e_network_session_type.
   Returns false if a party already exists or hosting fails. Networked sessions reuse the supplied ID and key
   when both are present and create new ones otherwise. The offline shortcut needs neither.
   The System Link shortcut requests a new ID and key. */
bool __stdcall network_session_manager_host_session(long network_type, const XNKID *session_id, const XNKEY *key);

/* Returns true if this console successfully hosts a new party session for itself alone. */
bool __fastcall network_session_manager_host_offline(void);

/* Returns true if this console successfully hosts a new party session over System Link, the local network. */
bool __fastcall network_session_manager_host_system_link(void);

/* Returns true if the session selected by the manager's state is in use.
   The party's session applies through matchmaking and the match session from start-match through post-match.
   On success, writes the session to out unless out is null. */
bool __fastcall network_session_manager_get_active(s_network_session_state_view **out);

#endif
