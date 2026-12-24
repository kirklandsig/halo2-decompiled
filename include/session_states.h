/* SESSION_STATES.H: the game-session state machine states (the vtables at
   0x450990) and the session structure they drive */

#ifndef SESSION_STATES_H
#define SESSION_STATES_H

#include "base_definitions.h"
#include "network_session_records.h"

/* the object the states act on (state +8): sessions and a message buffer */
struct s_session_owner
{
	void session_owner_initialize(long unknown40, long unknown44, void *unknown2c, c_network_game_session *session_a, c_network_game_session *session_c, c_network_game_session *session_b, void *unknown3c);

	byte unknown00[0x30];
	c_network_game_session *session_a;
	c_network_game_session *session_c;
	c_network_game_session *session_b;
	class c_session_client *client;
	byte unknown40[0x4a - 0x40];
	byte failed;
	byte unknown4b;
	long error_code;
	long data_size;
	long data[1];
};

/* the remote machine a session client talks to (only the fields it reads) */
struct s_session_remote
{
	long id;
	byte player_identities[0x140];
	byte party_session_id[8];
	byte has_address;
	byte unknown14d[0x16c - 0x14d];
	long maximum_level;
	long minimum_level;
	byte unknown174[0x188 - 0x174];
	dword member_identity[9];
};

/* a request the client queues (0x1c8 bytes; network_session_client.cpp) */
struct s_session_request
{
	s_session_request *next;
	dword sender_address[5];
	s_session_remote remote;
	byte score[4];
};

/* the client of a session: slot 0 connects, slot 1 checks an id, slot 3 asks
   whether the address is known */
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

/* a snapshot of a session member, built by 05a620 and compared with the live one */
struct s_session_snapshot
{
	long uses_lan_transport;
	byte session_id[8];
	byte session_key[0x10];
	dword words[9];
	long network_mode;
};

/* the common base of the states: slot 0 updates the state, slot 1 enters it,
   slot 2 leaves it and slot 3 names it */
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

/* in-game */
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

/* in-match */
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

/* start-match */
class c_session_state_start_match : public c_session_state
{
public:
	virtual bool update();
	virtual void enter(long a, long b, long c);
	virtual void leave(long a);
	virtual const char *describe_session_state();

	void function_072950();

	long mode;
	byte has_settled_host;
	byte unknown15[3];
	long countdown_start_time;
};

/* pre-game */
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

/* matchmaking */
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

/* the matchmaking state's player summary and rank values (matchmaking_setup_search,
   matchmaking_update_player_levels) */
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

/* post-match */
class c_session_state_post_match : public c_session_state
{
public:
	virtual bool update();
	virtual const char *describe_session_state();
};

/* none */
class c_session_state_none : public c_session_state
{
public:
	virtual bool update();
	virtual const char *describe_session_state();
};

/* start-game */
class c_session_state_start_game : public c_session_state
{
public:
	virtual bool update();
	virtual void enter(long a, long b, long c);
	virtual const char *describe_session_state();

	byte has_settled_host;
};

/* joining */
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

/* post-game */
class c_session_state_post_game : public c_session_state
{
public:
	virtual bool update();
	virtual const char *describe_session_state();
};

long __stdcall session_summary_find_player(void *p, long a);
long __stdcall session_summary_find_machine(void *p, void *q);
bool session_summary_has_any_player(void *p, void *a, long x);
void __stdcall session_client_remove_machine(c_session_client *client, const s_session_id *id);
void __stdcall session_client_answer_all_requests(c_session_client *client, long n);
bool __stdcall network_message_of_band_queue(void *x, long a, long ten, long twelve, void *local);
bool network_session_has_begun_leaving(c_network_game_session *s);
bool network_session_start_game(c_network_game_session *s, bool flag);
bool network_session_host_settle_hosting(c_network_game_session *s, byte *p);
bool network_session_build_game_roster(c_network_game_session *s);
void session_owner_request_state(s_session_owner *o, long a, long b, long c);
bool simulation_is_halted();
bool network_session_local_is_leader(c_network_game_session *s);
void __stdcall session_search_stop(byte *p);
void session_state_joining_update_lookup(c_session_state_joining *self);
void session_state_joining_update_with_party(c_session_state_joining *self);
void session_state_joining_update_alone(c_session_state_joining *self);
bool network_session_is_established(c_network_game_session *s);

/* the session is live (its state is 3..8): the session code inlines this
   test, while other code calls network_session_is_established */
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

/* the summary the session's host sent, NULL without one: the session code inlines this lookup, while
   matchmaking_update_gathering calls c_network_game_session::get_data_4a00 (0x5b080) */
static inline byte *session_get_data_4a00(c_network_game_session *s)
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
bool game_loop_running();
bool game_finish_countdown_done();
void game_finish();
void simulation_halt();

#endif
