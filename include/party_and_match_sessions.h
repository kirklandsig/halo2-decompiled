/* The session manager (g_session_lifecycle_state). It keeps the party's session and the match session and is
   always in one of ten states, such as joining, matchmaking, playing a match or having no session. */

#ifndef PARTY_AND_MATCH_SESSIONS_H
#define PARTY_AND_MATCH_SESSIONS_H

#include "base_definitions.h"
#include <xtl.h>
#include "session_states.h"
#include "network_message_types.h"

/* a session that a search found; only the fields that the joining state reads are named */
struct s_session_description
{
	short unknown00;
	short unlisted;
	long protocol;
	long build;
	long compatible_build;
	short network_kind;
	byte unknown12[2];
	short mode;
	byte unknown16[0x58 - 0x16];
	XNKID kid;
	XNKEY key;
	XNADDR address;
	short public_open_count;
	short private_open_count;
	byte unknown98[6];
	short state;
};

/* The session manager from its field state on. The states point to this as their owner. The three sessions
   are the party's (session_a), the match's (session_b) and the one being joined (session_c). */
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
	bool failed;
	byte unknown4b;
	long error_code;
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
	s_parameters_part part;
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

/* The session manager with its states and its client. state is the index of the current state: 0 none, 1
   pre-game, 2 start-game, 3 in-game, 4 post-game, 5 joining, 6 matchmaking, 7 start-match, 8 in-match, 9
   post-match. */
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
	bool failed;
	byte unknown4f;
	long error_code;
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

#endif