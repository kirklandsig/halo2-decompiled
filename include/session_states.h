/* The session manager moves the party from the lobby into a game or a match and back.
   Its ten states share an owner and a client that handles requests to join the match. */

#ifndef SESSION_STATES_H
#define SESSION_STATES_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "network_session_records.h"
#include "online_mutelist.h"

/* Each state points to its owner at offset 8. The owner keeps the party in session_a,
   the match in session_b and the session being joined in session_c. */
/* Session state tracks the link (3 peer, 5 host), session_mode tracks play (1 lobby, 4 game,
   6 to 13 matchmaking, 15 to 18 joining) and owner mode selects manager state 0 through 9. */
struct s_session_owner
{
	void session_owner_initialize(long out_of_band_sender, long unknown44, void *unknown2c, c_network_game_session *session_a, c_network_game_session *session_c, c_network_game_session *session_b, void *unknown3c);

	byte unknown00[0x30];
	c_network_game_session *session_a;
	c_network_game_session *session_c;
	c_network_game_session *session_b;
	class c_session_client *client;
	byte unknown40[0x4a - 0x40];
	byte state_change_pending;
	byte unknown4b;
	long requested_state;
	long data_size;
	long data[1];      /* The new state receives data_size bytes on entry. */
};

struct s_matchmaking_join_details
{
	long join_type;
	long host_downstream_bandwidth;
	long host_upstream_bandwidth;
	long search_time;
	long median_round_trip_time;
	long average_level;
	long maximum_level;
	long minimum_level;
	dword common_group_id[3];
};
CHECK_SIZE(s_matchmaking_join_details, 0x2c);
CHECK_OFFSET(s_matchmaking_join_details, join_type, 0x0);
CHECK_OFFSET(s_matchmaking_join_details, search_time, 0xc);
CHECK_OFFSET(s_matchmaking_join_details, average_level, 0x14);
CHECK_OFFSET(s_matchmaking_join_details, maximum_level, 0x18);
CHECK_OFFSET(s_matchmaking_join_details, minimum_level, 0x1c);
CHECK_OFFSET(s_matchmaking_join_details, common_group_id, 0x20);

/* The party leader sets has_address to reserve places for the party. */
struct s_session_remote
{
	long player_count;
	byte player_identities[16 * 12];
	long hopper_levels[16];
	long hopper_ratings[16];
	byte party_session_id[8];
	byte has_address;
	byte unknown14d[3];
	long reservation_timeout;
	s_matchmaking_join_details details;
	long nonce[2];
	dword member_identity[9];
};
CHECK_SIZE(s_session_remote, 0x1ac);
CHECK_OFFSET(s_session_remote, player_count, 0x0);
CHECK_OFFSET(s_session_remote, player_identities, 0x4);
CHECK_OFFSET(s_session_remote, hopper_levels, 0xc4);
CHECK_OFFSET(s_session_remote, hopper_ratings, 0x104);
CHECK_OFFSET(s_session_remote, party_session_id, 0x144);
CHECK_OFFSET(s_session_remote, has_address, 0x14c);
CHECK_OFFSET(s_session_remote, reservation_timeout, 0x150);
CHECK_OFFSET(s_session_remote, details, 0x154);
CHECK_OFFSET(s_session_remote, nonce, 0x180);
CHECK_OFFSET(s_session_remote, member_identity, 0x188);

/* The client queues up to 30 requests. Each 0x1c8-byte entry holds the reply address and admission score. */
struct s_session_request
{
	s_session_request *next;
	dword sender_address[5];
	s_session_remote remote;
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
	virtual void session_client_receive_join_request(long a, s_session_remote *remote);
	virtual void session_client_member_left(const s_session_id *id);
	virtual void session_client_session_closed();
	virtual bool session_client_player_may_join(long a);

	bool session_client_request_is_valid(s_session_remote *remote);
	bool session_client_has_request_from(s_session_remote *remote);
	bool session_client_add_request(long a, s_session_remote *remote);

	c_network_game_session *session;
	long mode;
	s_session_request *requests;
	long request_count;
};


/* The virtual tables start at 0x450990. Slots 0 through 3 update, enter, leave and name the state.
   When update returns true, session_owner_update runs another step immediately. */
class c_session_state
{
public:
	virtual bool update() { return false; }
	virtual void enter(long a, long b, long c);
	virtual void leave(long a) {}
	virtual const char *describe_session_state() { return 0; }

	bool leave_ended_sessions();
	void session_state_launch_game(c_network_game_session *s);

	long index;
	s_session_owner *owner;
	bool skip_cleanup;
	bool exits_on_party_loss;
};

/* The saved game ID keeps this state from halting a different game on exit. */
class c_session_state_in_game : public c_session_state
{
public:
	virtual bool update();
	virtual void enter(long a, long b, long c);
	virtual void leave(long a);
	virtual const char *describe_session_state();

	long id_a;
	long id_b;
};

class c_session_state_in_match : public c_session_state
{
public:
	virtual bool update();
	virtual void enter(long a, long b, long c);
	virtual void leave(long a);
	virtual const char *describe_session_state();

	long time;
	long unknown14;
	long id_a;
	long id_b;
};

class c_session_state_start_match : public c_session_state
{
public:
	virtual bool update();
	virtual void enter(long a, long b, long c);
	virtual void leave(long a);
	virtual const char *describe_session_state();

	void network_session_host_reseed_match();

	long mode;
	byte has_settled_host;
	byte unknown15[3];
	long countdown_start_time;
};

/* The party leader advances the countdown in seconds. At zero the host checks whether play can start. */
class c_session_state_pre_game : public c_session_state
{
public:
	virtual bool update();
	virtual void enter(long a, long b, long c);
	virtual const char *describe_session_state();

	bool tick_start_countdown();
	bool start_when_countdown_ends();

	byte unknown0d[4];
	long countdown_tick_time;
	long last_countdown_seconds;
	long unknown1c;
};

/* The party can search for a match or host one. Each attempt has its own start time in milliseconds. */
class c_session_state_matchmaking : public c_session_state
{
public:
	virtual bool update();
	virtual void enter(long a, long b, long c);
	virtual void leave(long a);
	virtual const char *describe_session_state();

	void session_state_matchmaking_initialize(s_session_owner *owner);
	void finish_search_timing(bool flag);
	void finish_hosting_timing(bool flag);

	byte was_host_on_enter;
	byte unknown11[3];
	long search_parameters[0x254];
	long time;
	long search_epoch_time;
	byte unknown96c[4];
	long transfer_start_time;
	long extra_wait;
	long mode;
	byte is_search_active;
	byte unknown97d[0xa64 - 0x97d];
	byte is_timing_hosting;
	byte unknowna65[3];
	long hosting_start_time;
	dword last_player_count;
	long last_player_time;
	byte unknowna74[4];
	byte is_timing_search;
	byte unknowna79[3];
	long search_start_time;
};

/* This view of the matchmaking state uses the roster order saved by matchmaking_setup_search.
   matchmaking_update_player_levels stores levels and ratings in that order, with NONE for guests. */
struct s_matchmaking_player_values
{
	byte unknown00[0x18];
	long selected;
	byte hopper_definition[0x630 - 0x1c];
	byte summary[0x184];
	long player_count;
	byte player_identities[0x878 - 0x7b8];
	long ranks[16];
	long values[16];
	byte unknown8f8[0x938 - 0x8f8];
	long limit;
	bool common_found;
	byte common[12];
	byte unknown949[3];
	long first;
	long second;
	bool ready;
	byte unknown955[3];
	long maximum;
	long minimum;
	long average;
};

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
	virtual void enter(long a, long b, long c);
	virtual const char *describe_session_state();

	byte has_settled_host;
};

/* A join can start with a session description or wait for a lookup by ID. */
class c_session_state_joining : public c_session_state
{
public:
	virtual bool update();
	virtual void enter(long a, long b, long c);
	virtual void leave(long a);
	virtual const char *describe_session_state();

	void session_state_joining_clean_up();
	void session_state_joining_check_allowed();
	void session_state_joining_begin_by_id(bool flag, const void *target, long count, const void *entries);
	void session_state_joining_check_description(const struct s_session_description *description, long count);
	void session_state_joining_begin_with_description(const struct s_session_description *description, long count, const void *entries);

	byte needs_target_lookup;
	byte unknown11[0xe9 - 0x11];
	bool is_cancel_requested;
	byte unknownea[0xf8 - 0xea];
	byte is_target_ready;
	byte unknownf9[3];
	long party_transfer_start_time;
	long party_ready_time;
	long join_result;
};

class c_session_state_post_game : public c_session_state
{
public:
	virtual bool update();
	virtual const char *describe_session_state();
};

long __stdcall session_summary_find_machine(void *p, void *q);
bool session_summary_has_any_player(void *p, void *a, long x);
void __stdcall session_client_remove_machine(c_session_client *client, const s_session_id *id);
void __stdcall session_client_answer_all_requests(c_session_client *client, long n);
bool network_session_start_game(c_network_game_session *s, bool flag);
bool network_session_host_settle_hosting(c_network_game_session *s, byte *p);
bool network_session_build_game_roster(c_network_game_session *s);
void session_owner_request_state(s_session_owner *o, long a, long b, long c);
bool network_session_local_is_leader(c_network_game_session *s);
void __stdcall session_search_stop(byte *p);
void session_state_joining_update_lookup(c_session_state_joining *self);
void session_state_joining_update_with_party(c_session_state_joining *self);
void session_state_joining_update_alone(c_session_state_joining *self);

/* This inline form of network_session_is_established includes states 3 through 8.
   A session that has begun leaving can still be live. */
static inline bool session_state_is_live(c_network_game_session *s)
{
	bool result = false;
	long state = s->state;
	if (state > 2)
	{
		if (state <= 8)
			result = true;
	}
	return result;
}

/* The host's roster is available only in a live session with a summary. Otherwise this returns null.
   matchmaking_update_gathering calls c_network_game_session::get_roster_summary for the same lookup. */
static inline byte *session_get_roster_summary(c_network_game_session *s)
{
	byte *result = 0;

	if (s->state > 2 && s->state <= 8)
	{
		if (s->has_roster_summary)
			result = s->roster_summary;
	}
	return result;
}
void network_session_host_prepare_game(c_network_game_session *s);
void game_finish();
void simulation_halt();

struct s_match_player_list;

/* The host waits for every machine in the match to report status 2 before assigning teams. */
bool __fastcall matchmaking_is_round_registered(c_session_state_matchmaking *state);

/* This machine registers for the round the match host announces. If the host clears the round ID, the
   current round ends early without statistics. */
void __fastcall matchmaking_update_round_registration(c_session_state_matchmaking *state);

/* The party host copies the roster and hopper settings for the search. */
void __fastcall matchmaking_setup_search(c_session_state_matchmaking *state);

/* The manager reports 1 for searching, 2 for gathering players and 3 for joining. */
long __fastcall matchmaking_get_stage(c_session_state_matchmaking *state);

/* For a live match that is not leaving, modes 2 through 4 request start-match and 5 requests post-match.
   Both transitions count as successful matchmaking and return true. */
bool __fastcall matchmaking_enter_started_match(c_session_state_matchmaking *state);

/* Once the match session is live, the party host starts timing the transfer of the other players. If the
   join fails, the host marks that match in the active search and resumes searching. */
bool __fastcall matchmaking_update_joining(c_session_state_matchmaking *state);

/* While players gather, the menus use the match's player count and the hopper's limits. */
bool __fastcall matchmaking_get_player_counts(
	c_session_state_matchmaking *state, long *players, long *maximum, long *minimum);

/* A party member registering (1) or already registered (2) delays a stop request. Any other nonzero round
   status among party members ends matchmaking with code 17. */
void __fastcall matchmaking_check_stop_request(c_session_state_matchmaking *state);

/* Peers leave immediately. The host announces departure with mode 14 and waits for the others to leave or
   for the configured timeout, which defaults to ten seconds. */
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
	c_session_state_matchmaking *state, long value, const s_match_player_list *list, const long *indices);

#endif
