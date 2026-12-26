/* The session manager moves the party from the lobby into a game or a match and back.
   Its ten states share an owner and a client that handles requests to join the match. */

#ifndef SESSION_STATES_H
#define SESSION_STATES_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "network_session_records.h"
#include "online_mutelist.h"

/* The states of the session manager, in the order of its table. Each is a c_session_state. A session
   has a link state (e_network_session_state) and a play mode (e_network_session_mode) of its own. */
enum e_session_manager_state
{
	_session_manager_state_none,
	_session_manager_state_pre_game,
	_session_manager_state_start_game,
	_session_manager_state_in_game,
	_session_manager_state_post_game,
	_session_manager_state_joining,
	_session_manager_state_matchmaking,
	_session_manager_state_start_match,
	_session_manager_state_in_match,
	_session_manager_state_post_match,

	k_session_manager_state_count
};

/* How matchmaking goes and why it ended. The party's host publishes it as the lobby status code, and
   the lobby shows a message for each end but a confirmed departure. */
enum e_matchmaking_status
{
	_matchmaking_status_none,              /* the lobby has cleared the last one */
	_matchmaking_status_inactive,          /* not looking for a match, also after an end without a reason */
	_matchmaking_status_match_started,
	_matchmaking_status_running,
	_matchmaking_status_stopped,           /* a member asked for it */
	_matchmaking_status_map_copy_failed,
	_matchmaking_status_party_changed,     /* a player came or went, or a machine lacks the maps */
	_matchmaking_status_not_eligible,      /* the party does not meet the playlist's conditions */
	_matchmaking_status_no_destination,    /* the party did not take the found match as its destination */
	_matchmaking_status_join_failed,
	_matchmaking_status_hosting_failed,
	_matchmaking_status_map_not_found = 12,
	_matchmaking_status_no_map_choice,
	_matchmaking_status_match_host_lost,   /* the party's host no longer hosts the match it opened */
	_matchmaking_status_search_failed,
	_matchmaking_status_registration_failed = 17,
	_matchmaking_status_no_ratings,        /* the players' ratings did not arrive in five seconds */
	_matchmaking_status_party_host_changed,

	k_matchmaking_status_count
};

/* The steps of matchmaking that the menus tell apart. */
enum e_matchmaking_step
{
	_matchmaking_step_none,
	_matchmaking_step_searching,
	_matchmaking_step_gathering,
	_matchmaking_step_joining,
	_matchmaking_step_registering,         /* the match has the ID of its online round */
	_matchmaking_step_starting
};

/* How the attempt to join another session ended. Zero while it runs. */
enum e_joining_state_result
{
	_session_join_result_pending,
	_session_join_result_canceled,
	_session_join_result_joined,
	_session_join_result_not_found,         /* the online service does not know the session */
	_session_join_result_no_probe,          /* the probe of its host could not start */
	_session_join_result_no_reply,
	_session_join_result_bad_reply,         /* the reply holds no valid description */
	_session_join_result_full,
	_session_join_result_closed,
	_session_join_result_other_version,
	_session_join_result_other_network,     /* a System Link game while online, or the reverse */
	_session_join_result_in_match = 12,     /* the target looks for a match or plays one */
	_session_join_result_target_joining = 13,
	_session_join_result_not_leader = 14,
	_session_join_result_wrong_state = 15,  /* this machine plays or already joins */
	_session_join_result_failed = 16
};

/* What a session client does with requests to reserve places in the match. */
enum e_session_client_mode
{
	_session_client_mode_hold,
	_session_client_mode_refuse,
	_session_client_mode_admit             /* the best parties first */
};

/* Each state points to its owner at offset 8. The owner keeps the party's session, the session of the
   match and the one being joined, which becomes the party's when the join succeeds. */
struct s_session_owner
{
	void session_owner_initialize(long out_of_band_sender, long channel_monitor, void *session_list, c_network_game_session *party_session, c_network_game_session *joining_session, c_network_game_session *match_session, void *client);

	byte unknown00[0x30];
	c_network_game_session *party_session;
	c_network_game_session *joining_session;
	c_network_game_session *match_session;
	class c_session_client *client;
	byte unknown40[0x4a - 0x40];
	byte state_change_pending;
	byte unknown4b;
	long requested_state;
	long data_size;
	long data[1];      /* The new state receives data_size bytes on entry. */
};

enum { k_session_client_maximum_requests = 30 };

/* A request in the client's queue, with the reply address and admission score. */
struct s_session_request
{
	s_session_request *next;
	dword sender_address[5];
	s_session_join_request remote;
	long score;
};
CHECK_SIZE(s_session_request, 0x1c8);
CHECK_OFFSET(s_session_request, remote, 0x18);
CHECK_OFFSET(s_session_request, score, 0x1c4);

/* The host uses virtual slots 0 and 1 to handle requests and departures.
   Slot 2 refuses pending requests when the session closes. Slot 3 checks players against the roster. */
class c_session_client
{
public:
	virtual void session_client_receive_join_request(long address, s_session_join_request *request);
	virtual void session_client_member_left(const s_session_id *id);
	virtual void session_client_session_closed();
	virtual bool session_client_player_may_join(long user_address);

	bool session_client_request_is_valid(s_session_join_request *request);
	bool session_client_has_request_from(s_session_join_request *request);
	bool session_client_add_request(long address, s_session_join_request *request);

	c_network_game_session *session;
	long mode;                      /* an e_session_client_mode */
	s_session_request *requests;
	long request_count;
};


/* The virtual tables start at 0x450990. Slots 0 through 3 update, enter, leave and name the state.
   When update returns true, session_owner_update runs another step immediately. */
class c_session_state
{
public:
	virtual bool update() { return false; }
	virtual void enter(long previous_state, long data_size, long data);
	virtual void leave(long next_state) {}
	virtual const char *describe_session_state() { return 0; }

	bool leave_ended_sessions();
	void session_state_launch_game(c_network_game_session *session);

	long index;                     /* an e_session_manager_state */
	s_session_owner *owner;
	bool skip_cleanup;
	bool exits_on_party_loss;
};

/* The saved game ID keeps this state from halting a different game on exit. */
class c_session_state_in_game : public c_session_state
{
public:
	virtual bool update();
	virtual void enter(long previous_state, long data_size, long data);
	virtual void leave(long next_state);
	virtual const char *describe_session_state();

	long game_id_low;
	long game_id_high;
};

class c_session_state_in_match : public c_session_state
{
public:
	virtual bool update();
	virtual void enter(long previous_state, long data_size, long data);
	virtual void leave(long next_state);
	virtual const char *describe_session_state();

	long leave_time;
	long unknown14;
	long game_id_low;
	long game_id_high;
};

class c_session_state_start_match : public c_session_state
{
public:
	virtual bool update();
	virtual void enter(long previous_state, long data_size, long data);
	virtual void leave(long next_state);
	virtual const char *describe_session_state();

	void network_session_host_reseed_match();

	long status;                    /* an e_matchmaking_status */
	byte has_settled_host;
	byte unknown15[3];
	long countdown_start_time;
};

/* The party leader advances the countdown in seconds. At zero the host checks whether play can start. */
class c_session_state_pre_game : public c_session_state
{
public:
	virtual bool update();
	virtual void enter(long previous_state, long data_size, long data);
	virtual const char *describe_session_state();

	bool tick_start_countdown();
	bool start_when_countdown_ends();

	class c_session_state_matchmaking *matchmaking;
	long countdown_tick_time;
	long last_countdown_seconds;
	long unknown1c;
};

/* The party can search for a match or host one. Each attempt has its own start time in milliseconds. */
class c_session_state_matchmaking : public c_session_state
{
public:
	virtual bool update();
	virtual void enter(long previous_state, long data_size, long data);
	virtual void leave(long next_state);
	virtual const char *describe_session_state();

	void session_state_matchmaking_initialize(s_session_owner *owner);
	void finish_search_timing(bool succeeded);
	void finish_hosting_timing(bool succeeded);

	byte was_host_on_enter;
	byte unknown11[3];
	/* What the host prepares before it searches. s_matchmaking_setup names the rest of the block. */
	union
	{
		bool is_setup_done;
		long setup_words[0x254];
	};
	long enter_time;
	long search_epoch_time;         /* in seconds */
	long extra_search_time;
	long transfer_start_time;
	long extra_gather_time;
	long status;                    /* an e_matchmaking_status */
	/* The search runs from here to selected_session (s_session_search, src/online_session_search.cpp). */
	byte is_search_active;
	byte unknown97d[3];
	dword search_start_tick;
	long search_state;              /* an e_session_search_state */
	byte unknown988[0x9ec - 0x988];
	long online_query_index;
	long quality_probe_index;
	long initial_probe_index;
	byte unknown9f8[0xa08 - 0x9f8];
	long search_results;
	long previous_results;
	byte unknowna10[0xa1c - 0xa10];
	long seen_session_ids;
	byte selected_session[0x44];    /* the s_search_session that the search has chosen */
	byte is_timing_hosting;
	byte unknowna65[3];
	long hosting_start_time;
	dword last_player_count;
	long last_player_time;
	long unknowna74;                /* cleared when hosting begins */
	byte is_timing_search;
	byte unknowna79[3];
	long search_start_time;
	long hosting_attempt_count;
	long hosting_success_count;
	long successful_hosting_time;
	long search_attempt_count;
	long search_success_count;
	long successful_search_time;
};

/* The same state from its start, with the setup in it. matchmaking_setup_search saves the roster and
   matchmaking_update_player_levels adds levels and ratings in its order, with NONE for guests. */
struct s_matchmaking_setup
{
	byte unknown00[0x18];
	long hopper_index;
	byte hopper_definition[0x614];
	/* The roster summary (s_session_summary) starts with its machines. */
	byte summary[0x184];
	long player_count;
	XUID player_identities[MAXIMUM_PLAYERS_PER_SESSION];
	long hopper_levels[16];
	long hopper_ratings[16];
	long machine_indices[16];
	long player_limit;              /* NONE if the party cannot host a match large enough */
	bool has_common_group;
	byte common_group_id[12];
	byte unknown949[3];
	long host_downstream_bandwidth;
	long host_upstream_bandwidth;
	bool has_all_levels;
	byte unknown955[3];
	long maximum_level;
	long minimum_level;
	long average_level;
};
CHECK_OFFSET(s_matchmaking_setup, hopper_definition, 0x1c);
CHECK_OFFSET(s_matchmaking_setup, summary, 0x630);
CHECK_OFFSET(s_matchmaking_setup, player_count, 0x7b4);
CHECK_OFFSET(s_matchmaking_setup, hopper_levels, 0x878);
CHECK_OFFSET(s_matchmaking_setup, player_limit, 0x938);
CHECK_OFFSET(s_matchmaking_setup, host_downstream_bandwidth, 0x94c);
CHECK_OFFSET(s_matchmaking_setup, has_all_levels, 0x954);
CHECK_SIZE(s_matchmaking_setup, 0x964);

class c_session_state_post_match : public c_session_state
{
public:
	virtual bool update();
	virtual const char *describe_session_state();
};

class c_session_state_none : public c_session_state
{
public:
	virtual bool update();
	virtual const char *describe_session_state();
};

class c_session_state_start_game : public c_session_state
{
public:
	virtual bool update();
	virtual void enter(long previous_state, long data_size, long data);
	virtual const char *describe_session_state();

	byte has_settled_host;
};

/* A join can start with a session description or wait for a lookup by ID. */
class c_session_state_joining : public c_session_state
{
public:
	virtual bool update();
	virtual void enter(long previous_state, long data_size, long data);
	virtual void leave(long next_state);
	virtual const char *describe_session_state();

	void session_state_joining_clean_up();
	void session_state_joining_check_allowed();
	void session_state_joining_begin_by_id(bool can_join_private, const void *target, long user_count, const void *users);
	void session_state_joining_check_description(const struct s_session_description *description, long user_count);
	void session_state_joining_begin_with_description(const struct s_session_description *description, long user_count, const void *users);

	/* s_session_state_joining_view names the rest of this block. */
	byte needs_target_lookup;
	byte unknown11[0xe9 - 0x11];
	bool is_cancel_requested;
	byte unknownea[0xf8 - 0xea];
	byte is_target_ready;
	byte unknownf9[3];
	long party_transfer_start_time;
	long party_ready_time;
	long join_result;               /* an e_joining_state_result */
};

class c_session_state_post_game : public c_session_state
{
public:
	virtual bool update();
	virtual const char *describe_session_state();
};

void __stdcall session_client_remove_machine(c_session_client *client, const s_session_id *id);

/* Answers every waiting request with this e_join_refusal, or judges each one if it is zero. */
void __stdcall session_client_answer_all_requests(c_session_client *client, long reason);
bool network_session_start_game(c_network_game_session *session, bool needs_playlist);
bool network_session_host_settle_hosting(c_network_game_session *session, byte *has_settled_host);
bool network_session_build_game_roster(c_network_game_session *session);

/* The manager enters the state (e_session_manager_state) on its next update and gives it the data. */
void session_owner_request_state(s_session_owner *owner, long manager_state, long data_size, long data);
bool network_session_local_is_leader(c_network_game_session *session);
void __stdcall session_search_stop(byte *search_or_size);
void session_state_joining_update_lookup(c_session_state_joining *self);
void session_state_joining_update_with_party(c_session_state_joining *self);
void session_state_joining_update_alone(c_session_state_joining *self);

/* This inline form of network_session_is_established tests the same range as SESSION_STATE_IS_LIVE.
   A session that has begun leaving can still be live. */
static inline bool session_state_is_live(c_network_game_session *session)
{
	bool result = false;
	long state = session->state;
	if (state > _network_session_state_leaving_join)
	{
		if (state <= _network_session_state_host_transition)
			result = true;
	}
	return result;
}

/* The host's roster is available only in a live session with a summary. Otherwise this returns null.
   matchmaking_update_gathering calls c_network_game_session::get_roster_summary for the same lookup. */
static inline byte *session_get_roster_summary(c_network_game_session *session)
{
	byte *result = 0;

	if (SESSION_STATE_IS_LIVE(session->state))
	{
		if (session->has_roster_summary)
			result = session->roster_summary;
	}
	return result;
}
void network_session_host_prepare_game(c_network_game_session *session);
void game_finish();
void simulation_halt();

struct s_match_player_list;

/* The host waits until every machine in the match has registered for the online round. */
bool __fastcall matchmaking_is_round_registered(c_session_state_matchmaking *state);

/* This machine registers for the round the match host announces. If the host clears the round ID, the
   current round ends early without statistics. */
void __fastcall matchmaking_update_round_registration(c_session_state_matchmaking *state);

/* The party host copies the roster and hopper settings for the search. */
void __fastcall matchmaking_setup_search(c_session_state_matchmaking *state);

/* Returns an e_matchmaking_step for the menus. */
long __fastcall matchmaking_get_stage(c_session_state_matchmaking *state);

/* Follows a live match that has started or is already over. Either counts as successful matchmaking and
   returns true. */
bool __fastcall matchmaking_enter_started_match(c_session_state_matchmaking *state);

/* Once the match session is live, the party host starts timing the transfer of the other players. If the
   join fails, the host marks that match in the active search and resumes searching. */
bool __fastcall matchmaking_update_joining(c_session_state_matchmaking *state);

/* While players gather, the menus use the match's player count and the hopper's limits. */
bool __fastcall matchmaking_get_player_counts(
	c_session_state_matchmaking *state, long *players, long *maximum, long *minimum);

/* A party member that registers for the round or is registered delays a stop request. Any other round
   status but none ends matchmaking. */
void __fastcall matchmaking_check_stop_request(c_session_state_matchmaking *state);

/* Peers leave immediately. The host sets the departure mode and waits for the others to leave or for the
   configured timeout, which defaults to ten seconds. */
void __fastcall matchmaking_leave_match_session(c_session_state_matchmaking *state);

/* The party host chooses a map and variant from the hopper and creates a separate match session. It
   publishes the join destination to the party before it starts gathering players. */
bool __fastcall matchmaking_update_hosting(c_session_state_matchmaking *state);

/* The party host has five seconds to collect player ratings. Once they are ready, it alternates between
   searching and hosting when possible. */
bool __fastcall matchmaking_update_role_choice(c_session_state_matchmaking *state);

/* The host matches players by identity because the team list and the session can use different slots. Each
   player gets the hopper index. Players absent from the list get NONE for the team, levels and rating. */
void __fastcall matchmaking_assign_teams(
	c_session_state_matchmaking *state, long hopper_index, const s_match_player_list *list,
	const long *team_indices);

#endif
