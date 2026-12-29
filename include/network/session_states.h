/* The session manager moves the party from the lobby into a game or a match and back. A party is the group that
   stays together between games. A match is an online game that matchmaking fills with one or more parties.
   Start with e_session_manager_state for the ten states and c_session_state for what they share.
   session_owner_update in session_state_machine.cpp runs the states.
   The joining state moves this machine or its party to another session.
   The owner's c_session_client handles requests from other parties to join a match.
   For matchmaking, start with c_session_state_matchmaking for the search and its timers.
   s_matchmaking_setup holds the roster and playlist settings used to find or host a match. */

#ifndef SESSION_STATES_H
#define SESSION_STATES_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "network_session_records.h"
#include "network_session_summary.h"
#include "matchmaking_hopper.h"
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
   the lobby reports failures and cancellations. Confirming a departure suppresses the cancellation message.
   The game never sets 11 or 16. */
enum e_matchmaking_status
{
	_matchmaking_status_none,              /* the lobby has cleared the last one */
	_matchmaking_status_inactive,          /* not looking for a match, also after an end without a reason */
	_matchmaking_status_match_started,     /* matchmaking succeeded, even if the match is starting or already over */
	_matchmaking_status_running,
	_matchmaking_status_stopped,           /* a member asked for it */
	_matchmaking_status_map_copy_failed,
	_matchmaking_status_party_changed,     /* The roster changes or a machine has yet to confirm it has the playlist's maps. */
	_matchmaking_status_not_eligible,      /* ineligible party or missing playlist or roster while gathering */
	_matchmaking_status_no_destination,    /* the party did not take the found match as its destination */
	_matchmaking_status_join_failed,
	_matchmaking_status_hosting_failed,
	_matchmaking_status_map_not_found = 12,
	_matchmaking_status_no_map_choice,
	_matchmaking_status_match_host_lost,   /* the party's host no longer hosts the match it opened */
	_matchmaking_status_search_failed,
	_matchmaking_status_registration_failed = 17,
	_matchmaking_status_no_ratings,        /* non-guest lacks a level or rating after five seconds */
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
	_matchmaking_step_starting             /* The manager is in start-match. matchmaking_get_step never returns this. */
};

/* How the attempt to join another session ended. Zero while it runs. */
enum e_joining_state_result
{
	_session_join_result_pending,
	_session_join_result_canceled,
	_session_join_result_joined,
	_session_join_result_not_found,         /* the completed lookup yields no usable session */
	_session_join_result_no_probe,          /* the probe of its host could not start */
	_session_join_result_no_reply,
	_session_join_result_bad_reply,         /* the reply holds no valid description */
	_session_join_result_full,
	_session_join_result_closed,
	_session_join_result_other_version,
	_session_join_result_other_network,     /* The target uses System Link while this machine is online, or the reverse. */
	_session_join_result_unused_11,         /* the menus handle it, but the session never selects it */
	_session_join_result_in_match,          /* the target looks for a match, starts one or plays one */
	_session_join_result_target_joining,
	_session_join_result_not_leader,
	_session_join_result_wrong_state,       /* can join only from none, pre-game, post-game or post-match */
	_session_join_result_failed
};

/* What a session client does with requests to reserve places in the match. */
enum e_session_client_mode
{
	_session_client_mode_hold,             /* requests wait in the queue */
	_session_client_mode_refuse,
	_session_client_mode_admit             /* the best parties first */
};

enum
{
	k_session_client_maximum_requests = 30,
	k_matchmaking_setup_word_count = 0x254, /* the longs of s_matchmaking_setup from is_setup_done to its end */
	k_search_criteria_size = 0x64,          /* the bytes of an s_session_search from total_result_count through language */
	k_selected_session_size = 0x44          /* the bytes of an s_search_session */
};

struct s_matchmaking_ratings;
struct s_game_variant;

/* The session manager owns three sessions. A successful join swaps party_session and joining_session.
   s_session_owner_view in party_and_match_sessions.h is a second declaration of the same record, for the
   functions that set up the manager, run its states and list its sessions online. */
struct s_session_owner
{
	/* Start without a session. Each state registers itself in the empty table. */
	void session_owner_initialize(long out_of_band_sender, long observer, void *session_list,
		c_network_game_session *party_session, c_network_game_session *joining_session,
		c_network_game_session *match_session, void *client);

	long state;                     /* an e_session_manager_state */
	class c_session_state *states[k_session_manager_state_count];
	void *session_list;             /* an s_network_session_list */
	c_network_game_session *party_session;
	c_network_game_session *joining_session;
	c_network_game_session *match_session;
	class c_session_client *client;
	long out_of_band_sender;        /* address of the s_network_message_gateway, for messages outside a connection */
	long observer;                  /* address of the s_network_observer, which opens and measures the channels */
	bool is_changing_state;
	bool is_updating_state;
	byte state_change_pending;
	byte unknown4b;
	long requested_state; /* A pending change names the next e_session_manager_state here. */
	long data_size; /* Bytes copied from the request for the next state. */
	long transition_data[1]; /* Cleared as a long, passed as bytes through s_session_owner_view. */
};
CHECK_OFFSET(s_session_owner, party_session, 0x30);
CHECK_OFFSET(s_session_owner, state_change_pending, 0x4a);

/* A request in the client's queue, with the reply address and admission score. */
struct s_session_request
{
	s_session_request *next; /* Newest first. NULL ends the queue. */
	dword sender_address[sizeof(s_network_address_and_port) / sizeof(dword)];
	s_session_join_request join_request;
	long score; /* The host takes the highest score and breaks ties in favor of the newest request. */
};
CHECK_SIZE(s_session_request, 0x1c8);
CHECK_OFFSET(s_session_request, join_request, 0x18);
CHECK_OFFSET(s_session_request, score, 0x1c4);

/* The match host keeps a queue of incoming requests and a roster of the parties it has admitted.
   c_network_session_listener in network_session_host_and_peers.cpp calls the first four methods
   with pointers for the sender and player ID. */
class c_session_client
{
public:
	/* Queue valid requests with their reply addresses. Ignore repeats and refuse conflicting reservations. */
	virtual void session_client_receive_join_request(long address, s_session_join_request *request);

	/* Remove a departing machine's party from the match while the host admits parties in the lobby.
	   Leave our own party alone. Skip removal if the session is leaving, disbanding or set to leave
	   after a host handoff. Otherwise release the reservations and remove the roster entry.
	   Remove the party's other machines too unless the session is changing hosts. */
	virtual void session_client_member_left(const s_session_id *id);

	/* Refuse all waiting requests. */
	virtual void session_client_session_closed();

	/* True if the online user ID (XUID) at user_address appears on the live match's roster. */
	virtual bool session_client_player_may_join(long user_address);

	/* Return true if the match is live, its hopper exists and the requested minimum level
	   does not exceed the maximum. A hopper is an online playlist with rules for matching players. */
	bool session_client_request_is_valid(s_session_join_request *request);

	/* Return true if the queue already holds a request from the same machine.
	   Compare the sending machine's identity with those in the queue. */
	bool session_client_has_request_from(s_session_join_request *join_request);

	/* Return true if the client queues a copy of the request and its sender's address.
	   Fail if the queue is full or the network heap cannot supply the memory. */
	bool session_client_add_request(long address, s_session_join_request *join_request);

	c_network_game_session *session;
	long mode;                      /* an e_session_client_mode */
	s_session_request *requests;
	long request_count;
};

/* One entry in the manager's state table. A true update result asks for another step immediately.
   enter and leave receive the addresses of the adjacent states. data points to data_size bytes
   saved by the owner, or is zero when there is no data. */
class c_session_state
{
public:
	virtual bool update() { return false; }
	virtual void enter(long previous_state, long data_size, long data);
	virtual void leave(long next_state) {}
	virtual const char *describe_session_state() { return 0; }

	/* Leave ended sessions and return true only when starting to leave an unused match.
	   A disconnect in either session ends both. */
	bool leave_ended_sessions();

	/* Launch the party's game and save its ID on success.
	   If the launch fails on this machine, return the party to the lobby if hosting or leave it otherwise.
	   The ID goes into the fields of c_session_state_in_game, so only that state may call this. */
	void session_state_launch_game(c_network_game_session *session);

	long index;                     /* an e_session_manager_state */
	s_session_owner *owner;
	bool skip_cleanup;              /* Keep the match open on entry. */
	bool exits_on_party_loss;       /* Request the state without a session when the party leaves. */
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

/* A finished match goes to post-match. A halted simulation makes this machine leave the match. */
class c_session_state_in_match : public c_session_state
{
public:
	virtual bool update();
	virtual void enter(long previous_state, long data_size, long data);
	virtual void leave(long next_state);
	virtual const char *describe_session_state();

	long leave_time; /* Network time in milliseconds on exit. Never read. */
	long unknown14;
	long game_id_low;
	long game_id_high;
};

/* The match host starts a ten-second countdown once the roster and host are ready. */
class c_session_state_start_match : public c_session_state
{
public:
	virtual bool update();
	virtual void enter(long previous_state, long data_size, long data);
	virtual void leave(long next_state);
	virtual const char *describe_session_state();

	long status;                    /* an e_matchmaking_status */
	byte has_attempted_handoff; /* The host has requested a search for a better host. */
	byte unknown15[3];
	long countdown_start_time; /* Network time in ms, zero until ready. */
};

/* The party leader advances the countdown in seconds. At zero the host checks whether play can start. */
class c_session_state_pre_game : public c_session_state
{
public:
	virtual bool update();
	virtual void enter(long previous_state, long data_size, long data);
	virtual const char *describe_session_state();

	/* Take at most one second off per update. Both countdown steps always return false. */
	bool tick_start_countdown();

	/* Try to start matchmaking or a game at zero. Always return false.
	   For the party's game, request another second while any map is unready, even after a load failure. */
	bool start_when_countdown_ends();

	class c_session_state_matchmaking *matchmaking;
	long countdown_tick_time; /* Network time in ms at the last change. */
	long last_countdown_seconds; /* NONE while idle. */
	long unused_pre_game_value; /* Cleared on entry and never read. */
};

/* The party can search for a match or host one. Timers and durations here use milliseconds
   on the network clock, except for search_epoch_time. */
class c_session_state_matchmaking : public c_session_state
{
public:
	virtual bool update();
	virtual void enter(long previous_state, long data_size, long data);
	virtual void leave(long next_state);
	virtual const char *describe_session_state();

	/* Register the state and choose random adjustments to the search and gathering times. The default limits of
	   60000 ms become -5536 as signed shorts, so with them both adjustments shorten the time or leave it alone. */
	void session_state_matchmaking_initialize(s_session_owner *owner);

	/* Stop timing the attempt. Only successes add to the elapsed time totals. */
	void finish_search_timing(bool succeeded);
	void finish_hosting_timing(bool succeeded);

	byte was_host_on_enter; /* Becoming party host during the search ends matchmaking. */
	byte unknown11[3];
	/* What the host prepares before it searches. s_matchmaking_setup names the rest of the block. */
	union
	{
		bool is_setup_done;
		long setup_words[k_matchmaking_setup_word_count];
	};
	long enter_time;
	long search_epoch_time;         /* Seconds since the epoch. */
	long extra_search_time;         /* Added to the search time, can be negative. */
	long transfer_start_time;
	long extra_gather_time;         /* Added to the gathering time, can be negative. */
	long status;                    /* an e_matchmaking_status */
	/* The search record starts at is_search_active and ends with seen_session_ids.
	   See s_session_search in src/network/online/online_session_search.cpp. The chosen session follows it. */
	byte is_search_active;
	byte unknown97d[3];
	dword query_start_time;        /* Reset for each query that starts successfully. */
	long search_state;              /* an e_session_search_state */
	/* The result count from earlier queries, then the party's and hopper's search criteria.
	   These fields run from total_result_count through language in s_session_search. */
	byte search_criteria[k_search_criteria_size];
	long online_query_index; /* The query and both probe handles are NONE when idle. */
	long quality_probe_index;
	long initial_probe_index;
	/* Entry 0 counts targets for latency probes after an initial reply. Entry 1 counts targets for initial replies.
	   Both counts can include a batch that fails to start. */
	long qos_counts[2];
	long result_count;
	long result_buffer_size;
	long search_results; /* Addresses of the current and previous result buffers. */
	long previous_results;
	long seen_count;
	long seen_capacity;
	long seen_buffer_size;
	long seen_session_ids; /* Address of the list of IDs already seen. */
	byte selected_session[k_selected_session_size];    /* the s_search_session that the search has chosen */
	byte is_timing_hosting;
	byte unknowna65[3];
	long hosting_start_time;
	dword peak_player_count; /* Largest player count so far while gathering. */
	long peak_player_time; /* Hosting began or the player count reached a new high. */
	long unused_hosting_value;      /* cleared when hosting begins and never read */
	byte is_timing_search;
	byte unknowna79[3];
	long search_start_time;        /* Start of the whole search attempt. */
	long hosting_attempt_count;
	long hosting_success_count;
	long successful_hosting_time;
	long search_attempt_count;
	long search_success_count;
	long successful_search_time;
};

/* This record starts at the same address as c_session_state_matchmaking.
   The first 0x18 bytes cover the base state, was_host_on_enter and the first word of setup_words,
   which holds is_setup_done. The playlist index follows that word.
   matchmaking_setup_search saves the roster. matchmaking_update_player_levels adds levels and
   ratings in roster order, with NONE for guests. */
struct s_matchmaking_setup
{
	byte state_and_setup_flag[0x18];
	long hopper_index;
	byte hopper_definition[sizeof(s_matchmaking_hopper)];
	/* The s_session_summary starts at party_list and ends just before player_limit.
	   It begins with the party count, session IDs, clan IDs and join times.
	   A party can include several machines.
	   The player fields stay separate to match the original's code for hosting a match. */
	byte party_list[offsetof(s_session_summary, player_count)];
	long player_count;
	XUID player_users[MAXIMUM_PLAYERS_PER_SESSION];
	long hopper_levels[MAXIMUM_PLAYERS_PER_SESSION];
	long hopper_ratings[MAXIMUM_PLAYERS_PER_SESSION];
	long party_indices[MAXIMUM_PLAYERS_PER_SESSION];
	long player_limit;              /* NONE if the party cannot host a match large enough */
	bool has_common_clan;
	byte common_clan_id[sizeof(XUID)]; /* Clan shared by the party when has_common_clan is set. */
	byte unknown949[3];
	long host_downstream_bandwidth; /* Rates of the best host, in bits per second. */
	long host_upstream_bandwidth;
	bool has_all_levels_and_ratings; /* Of every player but guests, who have neither. */
	byte unknown955[3];
	long maximum_level;
	long minimum_level;
	long average_level;
};
CHECK_OFFSET(s_matchmaking_setup, hopper_definition, 0x1c);
CHECK_OFFSET(s_matchmaking_setup, party_list, 0x630);
CHECK_OFFSET(s_matchmaking_setup, player_count, 0x7b4);
CHECK_OFFSET(s_matchmaking_setup, hopper_levels, 0x878);
CHECK_OFFSET(s_matchmaking_setup, player_limit, 0x938);
CHECK_LAYOUT(offsetof(s_matchmaking_setup, player_limit) - offsetof(s_matchmaking_setup, party_list) == sizeof(s_session_summary));
CHECK_OFFSET(s_matchmaking_setup, host_downstream_bandwidth, 0x94c);
CHECK_OFFSET(s_matchmaking_setup, has_all_levels_and_ratings, 0x954);
CHECK_SIZE(s_matchmaking_setup, 0x964);

/* Keep the finished match as the destination only while it is in post-game mode
   and the party waits for or requests a match start. Otherwise leave the match. */
class c_session_state_post_match : public c_session_state
{
public:
	virtual bool update();
	virtual const char *describe_session_state();
};

/* Wait for a party to form and leave any remaining match. */
class c_session_state_none : public c_session_state
{
public:
	virtual bool update();
	virtual const char *describe_session_state();
};

/* The party host prepares the roster and requests a host search if bandwidth estimates are enabled. */
class c_session_state_start_game : public c_session_state
{
public:
	virtual bool update();
	virtual void enter(long previous_state, long data_size, long data);
	virtual const char *describe_session_state();

	byte has_attempted_handoff; /* The host has requested a search for a better host. */
};

/* A join can start with a session description or wait for a lookup by ID. */
class c_session_state_joining : public c_session_state
{
public:
	virtual bool update();
	virtual void enter(long previous_state, long data_size, long data);
	virtual void leave(long next_state);
	virtual const char *describe_session_state();

	/* Release the query and probe, reset join flags and count an unfinished join as failure.
	   Leave the old party on success or the target on failure if still open and not leaving. */
	void session_state_joining_clean_up();

	/* Record a failure unless the manager is in none, pre-game, post-game or post-match.
	   If a party session exists, this machine must also be its leader. */
	void session_state_joining_check_allowed();

	/* Request a join by copying the XONLINE_FRIEND at target and saving the local users.
	   The joining state looks up the friend's sessionID on a later update.
	   can_join_private allows private slots. Both ways to join take up to four local XUIDs in users. */
	void session_state_joining_begin_by_id(bool can_join_private, const void *target,
		long user_count, const void *users);

	/* Check protocol, build, network, privacy and room for local users. Record failure in join_result.
	   A target that is joining, matchmaking, starting a match or playing one overrides earlier failures. */
	void session_state_joining_check_description(const struct s_session_description *description, long user_count);

	/* Start joining the session described by a browser result. The result supplies the
	   destination directly, so the join skips the lookup. */
	void session_state_joining_begin_with_description(const struct s_session_description *description,
		long user_count, const void *users);

	/* s_session_state_joining_view in party_and_match_sessions.h is a second declaration of the same record,
	   which the functions of the join attempt use. */
	byte needs_target_lookup;
	bool can_join_private; /* A private session with room for all local players is allowed too. */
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
	byte is_target_ready;
	bool has_started_connection;
	byte unknownfa[2];
	long party_transfer_start_time; /* Network time in ms when the host signalled the move. */
	long party_ready_time; /* Network time in ms when the party reached the target. */
	long join_result;               /* an e_joining_state_result */
};
CHECK_OFFSET(c_session_state_joining, is_cancel_requested, 0xe9);
CHECK_OFFSET(c_session_state_joining, is_target_ready, 0xf8);

/* Return to the lobby once the party leaves the post-game mode. */
class c_session_state_post_game : public c_session_state
{
public:
	virtual bool update();
	virtual const char *describe_session_state();
};

/* Cancel the party's reservations and remove its roster entry. Remove its remote machines
   except during host handoff, host transition or disbanding. */
void __stdcall session_client_remove_party(c_session_client *client, const s_session_id *id);

/* Answers every waiting request with this e_join_refusal, or judges each one if it is zero. */
void __stdcall session_client_answer_all_requests(c_session_client *client, long reason);

/* Try to launch the game with the session's map, rules and roster and return true if it starts.
   A match requires a playlist. */
bool network_session_start_game(c_network_game_session *session, bool require_playlist);

/* Return true when the host can start the game or match countdown.
   With bandwidth estimates enabled, request a better host once and wait for the hosting state.
   A nonhost clears the flag and returns false. */
bool network_session_host_settle_hosting(c_network_game_session *session, byte *has_attempted_handoff);

/* Prepare the game roster and return true if this machine is in the hosting state.
   Keep an existing roster or build one from players with assigned controllers. */
bool network_session_build_game_roster(c_network_game_session *session);

/* Queue an e_session_manager_state and copy data_size bytes from state_data for the next step.
   The owner has room for sizeof(long) bytes and does not check the size. The game always passes none.
   A later request replaces this one. Requesting the current state skips entry and exit. */
void session_owner_request_state(s_session_owner *owner, long manager_state, long data_size, long state_data);

/* True only when the session is live and this machine is its leader. */
bool network_session_local_is_leader(c_network_game_session *session);

/* Close the matchmaking query and probes and release the result buffers.
   Pass the address of is_search_active, the start of the search record. */
void __stdcall session_search_stop(byte *search_record);

/* Look up the host and probe it for a session description. */
void session_state_joining_update_lookup(c_session_state_joining *self);

/* Move the party to the target. The host reserves places for everyone before the other
   machines connect with their own players. */
void session_state_joining_update_with_party(c_session_state_joining *self);

/* Request places for just this machine and wait for the target to go live. */
void session_state_joining_update_alone(c_session_state_joining *self);

/* Return true if the session is live, which means it has a roster and settings.
   A session that has begun leaving can still be live. This inline form of
   network_session_is_live tests the same range as SESSION_STATE_IS_LIVE. */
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

/* Return a pointer to the host's published roster summary, or null if the session is not live
   or has no summary. The summary includes players with reservations who have yet to arrive.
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

/* Prepare the next game with a new ID and seed and clear the roster and end request.
   Only the host does this, and only in start-game mode. */
void network_session_host_prepare_game(c_network_game_session *session);

/* Advance a running campaign or start the multiplayer finish countdown. */
void game_finish();

/* Record the halt time and disconnect the active simulation once. */
void simulation_halt();

/* True if every machine in the match has registered for the online round. */
bool __fastcall matchmaking_is_round_registered(c_session_state_matchmaking *state);

/* Register this machine for the round the match host announces if the ID changes or the local
   round has no status. If the host clears the ID, request an early end to any active local round
   without statistics. */
void __fastcall matchmaking_update_round_registration(c_session_state_matchmaking *state);

/* The party host copies the roster and hopper settings for the search. */
void __fastcall matchmaking_setup_search(c_session_state_matchmaking *state);

/* Returns an e_matchmaking_step for the menus. */
long __fastcall matchmaking_get_step(c_session_state_matchmaking *state);

/* Return true when the manager requests start-match for a starting or running match,
   or post-match for a finished one. Both require a live match that is not leaving
   and count as successful matchmaking. */
bool __fastcall matchmaking_enter_started_match(c_session_state_matchmaking *state);

/* Follow the party host's attempt to join the match. Return true when the match goes live and the host
   starts timing the transfer of the other players, or when the host resumes searching after the match closes.
   An active search marks the match as seen only if the result is valid and has a measured round-trip time. */
bool __fastcall matchmaking_update_joining(c_session_state_matchmaking *state);

/* Return true when player counts are available for a live match that is not leaving.
   Matchmaking must be running, from gathering through the wait after joining.
   False leaves all outputs untouched. With a hopper, all outputs are optional.
   Without one, asking for maximum requires space for minimum too. Both get the session capacity.
   Asking for minimum alone leaves it untouched. */
bool __fastcall matchmaking_get_player_counts(
	c_session_state_matchmaking *state, long *players, long *maximum, long *minimum);

/* Check round registration for party members in the live match. A status of none has no effect.
   A member registering or already registered delays the party's stop request.
   Any registration failure ends matchmaking immediately. */
void __fastcall matchmaking_check_stop_request(c_session_state_matchmaking *state);

/* Begin leaving an open match. Peers request departure at once.
   The host sets departure mode unless changing hosts. It leaves when alone or after
   the configured time in departure mode, ten seconds by default. */
void __fastcall matchmaking_leave_match_session(c_session_state_matchmaking *state);

/* Try to create a match for the party and return true to request another step
   when hosting succeeds or fails.
   The party host chooses a map and variant from the hopper and creates a separate match session.
   It publishes the destination before gathering players. */
bool __fastcall matchmaking_update_hosting(c_session_state_matchmaking *state);

/* Choose whether to search or host. Return true when the party host starts either attempt.
   The host has five seconds from matchmaking entry to get all non-guests' levels and ratings.
   It alternates between searching and hosting when possible. */
bool __fastcall matchmaking_update_role_choice(c_session_state_matchmaking *state);

/* Assign teams, levels and ratings by player identity because the list and match can use different slots.
   All players get the hopper index. Missing players get NONE for the team, levels and rating.
   Only a live host that is neither disbanding nor changing hosts can make the assignments. */
void __fastcall matchmaking_assign_teams(
	c_session_state_matchmaking *state, long hopper_index, const s_matchmaking_ratings *list,
	const long *team_indices);

/* Returns an e_session_simulation_kind: distributed for the multiplayer game types of e_match_engine that the
   function lists, synchronous for all others. */
long __fastcall game_variant_get_simulation_kind(s_game_variant const *variant);

#endif
