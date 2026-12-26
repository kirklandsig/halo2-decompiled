/* The session manager (g_session_lifecycle_state). It keeps the party's session and the match session and is
   always in one of ten states, such as joining, matchmaking, playing a match or having no session. */

#ifndef PARTY_AND_MATCH_SESSIONS_H
#define PARTY_AND_MATCH_SESSIONS_H

#include "base_definitions.h"
#include <xtl.h>
#include "session_states.h"
#include "network_message_types.h"
#include "network_session_description.h"

/* Each state points to this part of the manager as its owner. mode selects manager state 0 through 9.
   The sessions are the party (session_a), the match (session_b) and the one being joined (session_c).
   Each session's state tracks the link (3 peer, 5 host) and session_mode tracks play (1 lobby, 4 game,
   6 to 13 matchmaking, 15 to 18 joining). */
struct s_session_owner_view
{
	long mode;
	c_session_state *states[10];
	void *session_list;
	c_network_game_session *session_a;
	c_network_game_session *session_c;
	c_network_game_session *session_b;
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
	byte target[0x56];
	bool has_target_parameters;
	byte unknown69[3];
	s_session_join_destination part;
	long entry_count;
	byte entries[0x30];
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

/* Every state shares the fields through exits_on_party_loss. Only the pre-game state uses the next
   pointer here to start matchmaking. */
struct s_session_state_view
{
	void *vtable;
	long index;
	s_session_owner_view *owner;
	bool skip_cleanup;
	bool exits_on_party_loss;
	byte unknown0e[2];
	void *match_search_controller;
	long unknown14;
};

/* the matchmaking state's fields */
struct s_session_state_matchmaking_view
{
	void *vtable;
	long index;
	s_session_owner_view *owner;
	bool skip_cleanup;
	bool unknown0d;
	byte unknown0e[2];
	byte unknown10[0x96c - 0x10];
	long extra_search_time;
	long unknown970;
	long extra_gather_time;
	long mode;
	bool is_search_active;
	byte unknown97d[0x9ec - 0x97d];
	long online_query_index;
	long quality_probe_index;
	long initial_probe_index;
	byte unknown9f8[0xa08 - 0x9f8];
	long search_results;
	long previous_results;
	byte unknowna10[0xa1c - 0xa10];
	long seen_session_ids;
	byte unknowna20[0xa64 - 0xa20];
	bool is_timing_hosting;
	byte unknowna65[0xa78 - 0xa65];
	bool is_timing_search;
	byte unknowna79[0xa80 - 0xa79];
	long hosting_attempt_count;
	long hosting_success_count;
	long successful_hosting_time;
	long search_attempt_count;
	long search_success_count;
	long successful_search_time;
};

struct s_network_session_state_view;

/* The state that the session manager is in (s_session_states::state), an index into states */
enum e_session_manager_state
{
	_session_manager_state_none = 0,
	_session_manager_state_pre_game = 1,
	_session_manager_state_start_game = 2,
	_session_manager_state_in_game = 3,
	_session_manager_state_post_game = 4,
	_session_manager_state_joining = 5,
	_session_manager_state_matchmaking = 6,
	_session_manager_state_start_match = 7,
	_session_manager_state_in_match = 8,
	_session_manager_state_post_match = 9
};

/* The session manager with its states and its client */
struct s_session_states
{
	byte initialized;
	byte unknown01[3];
	long state;
	c_session_state *states[10];
	void *session_list;
	s_network_session_state_view *session_a;
	s_network_session_state_view *session_c;
	s_network_session_state_view *session_b;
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
	byte unknownc50[0xc68 - 0xc50];
	c_session_state_start_match state_start_match;
	byte unknownc84[4];
	c_session_state_in_match state_in_match;
	c_session_state_post_match state_post_match;
	c_session_client client;

	s_session_states();
};

extern s_session_states g_session_lifecycle_state;

/* sets up a state and enters it in its owner under the index; unknown0d becomes exits_on_party_loss */
inline void session_state_initialize(s_session_state_view *state, s_session_owner_view *owner, long index, bool unknown0d, bool skip_cleanup)
{
	state->owner = owner;
	state->index = index;
	state->exits_on_party_loss = unknown0d;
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

/* Gets the number of players in the match session, its maximum and its minimum, in that order, through a,
   b and c, which hold pointers. */
bool __stdcall network_session_manager_player_counts(long a, long b, long c);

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
void __fastcall network_session_manager_leave_session_a(bool close);

/* Leaves the match session. With close it ends at once, without it the session is left in the regular way. */
void __fastcall network_session_manager_leave_session_b(bool close);

/* Closes both sessions and goes to the state without a session at once, not with the next update. */
void __fastcall network_session_manager_reset(void);

/* Returns whether the party's session is live and offline (network type 0). */
bool __fastcall network_session_manager_party_is_offline(void);

/* After matchmaking requests start-match or post-match, mode 2 redirects the lookup to start-match. */
long __fastcall network_session_manager_get_match_mode(void);

/* Returns the status that the party's session reports to the lobby, or 1 when there is no live session. */
long __fastcall network_session_manager_get_lobby_status_code(void);

/* Clears the status that the party's session reports, if this machine leads the party. value is not used. */
void __fastcall network_session_manager_clear_lobby_status_code(long value);

/* Returns the seconds left before the match starts, or NONE when no countdown runs. */
long __fastcall network_session_manager_get_countdown_seconds(void);

/* Asks the party's session to stop matchmaking, which also ends the online round early. */
void __fastcall network_session_manager_request_matchmaking_stop(void);

/* Returns true for anyone already in the pre-game lobby. Otherwise only the leader of a live party can
   request lobby mode 1, and the request can succeed before the host applies it. */
bool __fastcall network_session_manager_set_mode(void);

/* Uses the party through joining and the match from start-match through post-match. During matchmaking the
   match takes precedence only if it exists and the selected hopper is valid and does not limit the
   party. */
bool __fastcall network_session_manager_get_session(c_network_game_session **session);

/* Gets the match session or, if there is none, the party's. */
bool __fastcall network_session_manager_get_any_session(c_network_game_session **session);

/* Gets the party's session if this machine hosts it over System Link (network type 1). */
bool __fastcall network_session_manager_get_hosted_session(c_network_game_session **session);

void __fastcall session_property_value_set_kind2(s_session_property_value *value, long value14);
void __fastcall session_property_value_set_kind3(s_session_property_value *value, long value18);
void __fastcall session_property_value_set_kind1(
	s_session_property_value *value, long value04, long value08, long value0c, long value10);
void __fastcall session_property_value_set_kind4(s_session_property_value *value);

/* Sets up the client, the owner, the ten states and the searches. The first argument supplies the sender,
   unknown44 the channel monitor and unknown2c the session list. */
bool __fastcall network_session_manager_initialize(
	long out_of_band_sender, long unknown44, void *unknown2c, c_network_game_session *session_a,
	c_network_game_session *session_c, c_network_game_session *session_b);

/* Takes down all that network_session_manager_initialize set up and answers the join requests that still
   wait. */
void __fastcall network_session_manager_dispose(void);

/* Starts to join a session by its target, with the given users. An online round ends early. */
void __fastcall network_session_manager_join(const void *target, long count, const void *entries, bool flag);

/* Starts to join a session that a search found, with the given users. An online round ends early. */
void __fastcall network_session_manager_join_description(
	const s_session_description *description, long count, const void *entries);

/* The network that a session runs on. */
enum e_network_of_session
{
	_session_network_none = 0,
	_session_network_system_link,
	_session_network_online
};

/* Hosts a new party session if there is none, on the network of an e_network_of_session.
   Networked sessions reuse the supplied ID and key when both are present and create new ones otherwise. */
bool __stdcall network_session_manager_host_session(long mode, const XNKID *kid, const XNKEY *key);

bool __fastcall network_session_manager_host_offline(void);

bool __fastcall network_session_manager_host_system_link(void);

#endif