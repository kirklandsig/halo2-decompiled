/* The session manager (g_session_lifecycle_state). It keeps the party's session and the match session and is
   always in one of ten states, such as joining, matchmaking, playing a match or having no session. */

#ifndef PARTY_AND_MATCH_SESSIONS_H
#define PARTY_AND_MATCH_SESSIONS_H

#include "base_definitions.h"
#include <xtl.h>
#include "session_states.h"
#include "network_message_types.h"
#include "network_session_description.h"

/* Each state points to this part of the manager as its owner. */
struct s_session_owner_view
{
	long state;                     /* an e_session_manager_state */
	c_session_state *states[k_session_manager_state_count];
	void *session_list;
	c_network_game_session *party_session;
	c_network_game_session *joining_session;
	c_network_game_session *match_session;
	void *client;
	long out_of_band_sender;
	long channel_monitor;
	bool is_changing_state;
	bool is_updating_state;
	bool state_change_pending;
	byte unknown4b;
	long requested_state;
	long data_size;
	byte data[1];
};

/* the joining state's fields */
struct s_session_state_joining_view
{
	void *vtable;
	long index;
	s_session_owner_view *owner;
	bool skip_cleanup;
	bool exits_on_party_loss;
	byte unknown0e[2];
	bool needs_target_lookup;
	bool can_join_private;
	byte target[0x56];              /* what the lookup starts from, with the session ID at offset 0x28 */
	bool has_target_parameters;
	byte unknown69[3];
	s_session_join_destination destination;
	long user_count;
	byte users[4 * 12];             /* the local players' identities */
	long last_target_send_time;
	bool has_started_party_join;
	bool is_cancel_requested;
	byte unknownea[2];
	long last_cancel_request_time;
	long lookup_task_index;
	long qos_lookup_index;
	bool is_target_ready;
	bool has_started_connection;
	byte unknownfa[2];
	long party_transfer_start_time;
	long party_ready_time;
	long join_result;
};

/* Every state starts with these fields. */
struct s_session_state_view
{
	void *vtable;
	long index;
	s_session_owner_view *owner;
	bool skip_cleanup;
	bool exits_on_party_loss;
	byte unknown0e[2];
};

struct s_network_session_state_view;

/* The session manager with its states and its client. */
struct s_session_states
{
	byte initialized;
	byte unknown01[3];
	long state;                     /* an e_session_manager_state */
	c_session_state *states[k_session_manager_state_count];
	void *session_list;
	s_network_session_state_view *party_session;
	s_network_session_state_view *joining_session;
	s_network_session_state_view *match_session;
	void *unknown40;
	long unknown44;
	long channel_monitor;
	bool is_changing_state;
	bool is_updating_state;
	bool state_change_pending;
	byte unknown4f;
	long requested_state;
	long data_size;
	byte data58[4];
	c_session_state_none state_none;
	c_session_state_pre_game state_pre_game;
	c_session_state_start_game state_start_game;
	c_session_state_in_game state_in_game;
	c_session_state_post_game state_post_game;
	c_session_state_joining state_joining;
	c_session_state_matchmaking state_matchmaking;
	c_session_state_start_match state_start_match;
	byte unknownc84[4];
	c_session_state_in_match state_in_match;
	c_session_state_post_match state_post_match;
	c_session_client client;

	s_session_states();
};

extern s_session_states g_session_lifecycle_state;

/* sets up a state and enters it in its owner under the index */
inline void session_state_initialize(s_session_state_view *state, s_session_owner_view *owner, long index, bool exits_on_party_loss, bool skip_cleanup)
{
	state->owner = owner;
	state->index = index;
	state->exits_on_party_loss = exits_on_party_loss;
	state->skip_cleanup = skip_cleanup;
	state->owner->states[index] = (c_session_state *)state;
}

/* takes a state out of its owner */
inline void session_state_dispose(s_session_state_view *state)
{
	state->owner->states[state->index] = NULL;
	state->owner = NULL;
}

/* src/network_session_client.cpp */
void session_state_joining_initialize(c_session_state_joining *state_, s_session_owner *owner);

struct s_session_property_value;

/* Gets the number of players in the match session, its maximum and its minimum. The arguments are the
   addresses of three longs. */
bool __stdcall network_session_manager_player_counts(long players, long maximum, long minimum);

/* Gets the party's session, if there is one. */
bool __fastcall network_session_manager_get_party(c_network_game_session **session);

/* Gets the match session that matchmaking joined or hosts, if there is one. */
bool __fastcall network_session_manager_get_match(c_network_game_session **session);

bool __fastcall network_session_manager_is_joining(void);

/* Asks the joining state to cancel a join under way, if this machine leads the party or has none. */
void __fastcall network_session_manager_check_joining_leader(void);

/* Returns whether there is a party session that this machine has not begun to leave. */
bool __fastcall network_session_manager_has_active_party(void);

/* Makes the online round end early if it belongs to this session, which is about to be left. */
void __fastcall network_session_check_tracking(c_network_game_session *session);

void __fastcall network_session_manager_update(void);

/* Leaves the party's session. With close it ends at once, without it the session is left in the regular
   way. */
void __fastcall network_session_manager_leave_party(bool close);

/* Leaves the match session. With close it ends at once, without it the session is left in the regular way. */
void __fastcall network_session_manager_leave_match(bool close);

/* Closes both sessions and goes to the state without a session at once, not with the next update. */
void __fastcall network_session_manager_reset(void);

/* Returns whether the party's session is live and offline. */
bool __fastcall network_session_manager_party_is_offline(void);

/* The e_matchmaking_status of the search or, once the match has begun, of its start. */
long __fastcall network_session_manager_get_matchmaking_status(void);

/* Returns the e_matchmaking_status that the party's session reports to the lobby. */
long __fastcall network_session_manager_get_lobby_status_code(void);

/* Clears the status that the party's session reports, if this machine leads the party. */
void __fastcall network_session_manager_clear_lobby_status_code(long unused_value);

/* Returns the seconds left before the match starts, or NONE when no countdown runs. */
long __fastcall network_session_manager_get_countdown_seconds(void);

/* Asks the party's session to stop matchmaking, which also ends the online round early. */
void __fastcall network_session_manager_request_matchmaking_stop(void);

/* Returns true for anyone already in the pre-game lobby. Otherwise only the leader of a live party can
   ask for the lobby mode, and the request can succeed before the host applies it. */
bool __fastcall network_session_manager_return_to_lobby(void);

/* Uses the party through joining and the match from start-match through post-match. During matchmaking the
   match takes precedence only if it exists and the selected hopper is valid and does not limit the
   party. */
bool __fastcall network_session_manager_get_session(c_network_game_session **session);

/* Gets the match session or, if there is none, the party's. */
bool __fastcall network_session_manager_get_any_session(c_network_game_session **session);

/* Gets the party's session if this machine hosts it over System Link. */
bool __fastcall network_session_manager_get_hosted_session(c_network_game_session **session);

/* Each sets the kind of progress with its own values, held to their range, and clears the rest. */
void __fastcall session_property_value_set_gathering(s_session_property_value *value, long remaining_gather_time);
void __fastcall session_property_value_set_waiting_to_start(s_session_property_value *value, long remaining_start_time);
void __fastcall session_property_value_set_searching(
	s_session_property_value *value, long search_step, long maximum_search_step, long valid_result_count,
	long public_player_count);
void __fastcall session_property_value_set_waiting_for_members(s_session_property_value *value);

/* Sets up the client, the owner, the ten states and the searches. */
bool __fastcall network_session_manager_initialize(
	long out_of_band_sender, long channel_monitor, void *session_list, c_network_game_session *party_session,
	c_network_game_session *joining_session, c_network_game_session *match_session);

/* Takes down all that network_session_manager_initialize set up and answers the join requests that still
   wait. */
void __fastcall network_session_manager_dispose(void);

/* Starts to join a session by its target, with the given users. An online round ends early. */
void __fastcall network_session_manager_join(
	const void *target, long user_count, const void *users, bool can_join_private);

/* Starts to join a session that a search found, with the given users. An online round ends early. */
void __fastcall network_session_manager_join_description(
	const s_session_description *description, long user_count, const void *users);

/* Hosts a new party session of the given e_network_session_type if there is none. Networked sessions
   reuse the supplied ID and key when both are present and create new ones otherwise. */
bool __stdcall network_session_manager_host_session(long network_type, const XNKID *kid, const XNKEY *key);

bool __fastcall network_session_manager_host_offline(void);

bool __fastcall network_session_manager_host_system_link(void);

#endif