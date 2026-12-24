#include "transport_and_player_cache.h"
// @flags /O2 /Gr
/* SESSION_STATES.CPP: the game-session state machine states */

#include "base_definitions.h"
#include "globals.h"
#include "session_states.h"
#include "party_and_match_sessions.h"
#include "network_configuration_records.h"
#include <xtl.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>

void transport_get_random_bytes(long count, byte *buffer);
bool network_session_host_leave_to_peer(c_network_game_session *session, long peer_index);
struct s_surface_description;
s_surface_description *matchmaking_hopper_get(long index);


#define SESSION_STATE_IS_LIVE(state) ((state) > 2 && (state) <= 8)

/* ---- names ---- */

// Returns the name of the session state as text.
// @retail 0x58dd0
const char *c_session_state_none::describe_session_state()
{
	return "none";
}

// Returns the name of the session state as text.
// @retail 0x58de0
const char *c_session_state_pre_game::describe_session_state()
{
	return "pre-game";
}

// Returns the name of the session state as text.
// @retail 0x58df0
const char *c_session_state_start_match::describe_session_state()
{
	return "start-match";
}

// Returns the name of the session state as text.
// @retail 0x58e00
const char *c_session_state_start_game::describe_session_state()
{
	return "start-game";
}

// Returns the name of the session state as text.
// @retail 0x58e10
const char *c_session_state_in_match::describe_session_state()
{
	return "in-match";
}

// Returns the name of the session state as text.
// @retail 0x58e20
const char *c_session_state_in_game::describe_session_state()
{
	return "in-game";
}

// Returns the name of the session state as text.
// @retail 0x58e30
const char *c_session_state_post_game::describe_session_state()
{
	return "post-game";
}

// Returns the name of the session state as text.
// @retail 0x58e40
const char *c_session_state_joining::describe_session_state()
{
	return "joining";
}

// Returns the name of the session state as text.
// @retail 0x58e50
const char *c_session_state_matchmaking::describe_session_state()
{
	return "matchmaking";
}

// Returns the name of the session state as text.
// @retail 0x58e60
const char *c_session_state_post_match::describe_session_state()
{
	return "post-match";
}

/* ---- the default enter, shared by post-match, none and post-game ---- */

// @retail 0x6e1b0
void c_session_state::enter(long a, long b, long c)
{
	if (!skip_cleanup)
	{
		c_network_game_session *s = owner->session_b;
		if (s->state != 0 && !network_session_has_begun_leaving(s))
		{
			network_session_leave(s, false);
		}
	}
}

/* ---- none ---- */

// @retail 0x6e130
bool c_session_state_none::update()
{
	s_session_owner *o = owner;
	c_network_game_session *s = o->session_a;
	if (s->state != 0 && !network_session_has_begun_leaving(s))
	{
		o->data_size = 0;
		o->failed = true;
		o->error_code = 1;
		long *d = o->data;
		*d = 0;
		if (o->data_size > 0)
		{
			memcpy(d, 0, o->data_size);
		}
	}
	else
	{
		s = o->session_b;
		if (s->state != 0 && !network_session_has_begun_leaving(s))
		{
			network_session_leave(s, false);
			return false;
		}
	}
	return false;
}

/* ---- pre-game ---- */

// @retail 0x6e1e0
bool c_session_state_pre_game::update()
{
	s_session_owner *o = owner;
	c_network_game_session *a = o->session_a;
	bool result = leave_ended_sessions();
	if (!result && !o->failed)
	{
		switch (a->type)
		{
		case 0:
			if (a->state != 1)
			{
				session_owner_request_state(o, 0, 0, 0);
			}
			break;
		case 5:
			session_owner_request_state(o, 4, 0, 0);
			break;
		case 2:
		case 3:
		case 4:
			if (network_session_is_established(a))
			{
				long member_index = a->current_member;
				if (a->members[member_index].unknown88 == 3 || a->members[member_index].unknown88 == 4)
				{
					session_owner_request_state(o, 2, 0, 0);
				}
			}
			break;
		case 1:
			if (network_session_local_is_leader(a))
			{
				result = tick_start_countdown();
			}
			if (a->is_session_host())
			{
				result = start_when_countdown_ends();
			}
			break;
		case 15:
		case 16:
		case 17:
		case 18:
			session_owner_request_state(o, 5, 0, 0);
			break;
		case 6:
		case 7:
		case 8:
		case 9:
		case 10:
		case 11:
		case 12:
		case 13:
			session_owner_request_state(o, 6, 0, 0);
			break;
		default:
			__assume(0);
		}
	}
	return result;
}

// @retail 0x6e310
void c_session_state_pre_game::enter(long a, long b, long c)
{
	if (!skip_cleanup)
	{
		c_network_game_session *s = owner->session_b;
		if (s->state != 0 && !network_session_has_begun_leaving(s))
		{
			network_session_leave(s, false);
		}
	}
	unknown18 = NONE;
	unknown14 = 0;
	unknown1c = 0;
}

/* ---- start-game ---- */

// @retail 0x6e500
bool c_session_state_start_game::update()
{
	s_session_owner *o = owner;
	c_network_game_session *a = o->session_a;
	bool result = leave_ended_sessions();
	if (!result && !o->failed && SESSION_STATE_IS_LIVE(a->state))
	{
		if (a->type == 4)
		{
			session_owner_request_state(o, 3, 0, 0);
		}
		else if (a->type == 2)
		{
			if (a->is_session_host() && network_session_build_game_roster(a) && network_session_host_settle_hosting(a, &flag10))
			{
				network_session_stop_countdown(a);
				network_session_set_mode(a, 4);
				result = true;
			}
		}
		else
		{
			session_owner_request_state(o, 1, 0, 0);
		}
	}
	return result;
}

// @retail 0x6e5d0
void c_session_state_start_game::enter(long a, long b, long c)
{
	c_network_game_session *s = owner->session_a;
	if (!skip_cleanup)
	{
		c_network_game_session *t = owner->session_b;
		if (t->state != 0 && !network_session_has_begun_leaving(t))
		{
			network_session_leave(t, false);
		}
	}
	network_session_host_prepare_game(s);
	flag10 = 0;
}

/* ---- in-game ---- */

// @retail 0x6ea20
bool c_session_state_in_game::update()
{
	s_session_owner *o = owner;
	c_network_game_session *a = o->session_a;
	bool result = leave_ended_sessions();
	if (!result && !o->failed && SESSION_STATE_IS_LIVE(a->state))
	{
		if (a->type == 4)
		{
			if (simulation_is_halted())
			{
				if (a->is_session_host())
				{
					network_session_set_mode(a, 1);
					result = true;
				}
				else
				{
					network_session_leave(a, false);
					result = true;
				}
				goto local_6ea21;
			}
			if (a->is_session_host())
			{
				if (game_finish_countdown_done())
				{
					network_session_set_mode(a, 5);
					result = true;
				}
				else if (a->get_value_49c4())
				{
					game_finish();
				}
			}
			if (game_loop_running())
			{
				s_game_options_view *options = g_current_game_options;
				if (options->id_a == id_a && options->id_b == id_b)
				{
					long x = NONE;
					long y = NONE;
					byte *z;
					if (a->get_values_4d08(&x, &y, &z))
					{
						if (options->position_a != x || options->position_b != y)
						{
							session_state_launch_game(a);
						}
					}
				}
			}
		}
		else
		{
			if (a->type == 5)
				session_owner_request_state(o, 4, 0, 0);
			else
				session_owner_request_state(o, 1, 0, 0);
		}
	}
local_6ea21:
	return result;
}

// @retail 0x6eb90
void c_session_state_in_game::enter(long a, long b, long c)
{
	c_network_game_session *s = owner->session_a;
	if (!skip_cleanup)
	{
		c_network_game_session *t = owner->session_b;
		if (t->state != 0 && !network_session_has_begun_leaving(t))
		{
			network_session_leave(t, false);
		}
	}
	session_state_launch_game(s);
}

// @retail 0x6ebe0
void c_session_state_in_game::leave(long a)
{
	s_game_options_view *options = g_current_game_options;
	if (options && options->flag1120 && options->id_a == id_a && options->id_b == id_b)
	{
		simulation_halt();
	}
}

/* ---- in-match ---- */

// @retail 0x729a0
bool c_session_state_in_match::update()
{
	s_session_owner *o = owner;
	c_network_game_session *b = o->session_b;
	c_network_game_session *a = o->session_a;
	bool result = leave_ended_sessions();
	if (!result && !o->failed && SESSION_STATE_IS_LIVE(b->state))
	{
		if (b->type == 4)
		{
			if (simulation_is_halted())
			{
				network_session_leave(b, false);
				if (a->is_session_host())
				{
					network_session_set_mode(a, 1);
				}
				else
				{
					network_session_leave(a, false);
				}
				result = true;
				goto local_0;
			}
			if (game_finish_countdown_done() && b->is_session_host())
			{
				network_session_set_mode(b, 5);
				result = true;
				goto local_0;
			}
		}
		else if (b->type == 5)
		{
			session_owner_request_state(o, 9, 0, 0);
			result = true;
			goto local_0;
		}
		else
		{
			network_session_leave(b, false);
			result = true;
		}
	}
local_0:
	return result;
}

// @retail 0x72a90
void c_session_state_in_match::enter(long a, long b, long c)
{
	c_network_game_session *s = owner->session_b;
	if (!skip_cleanup && s->state != 0 && !network_session_has_begun_leaving(s))
	{
		network_session_leave(s, false);
	}
	id_a = NONE;
	id_b = NONE;
	if (network_session_start_game(s, true))
	{
		s_game_options_view *options = g_current_game_options;
		id_a = options->id_a;
		id_b = options->id_b;
	}
	else
	{
		network_session_leave(s, false);
	}
}

// @retail 0x72b00
void c_session_state_in_match::leave(long a)
{
	s_game_options_view *options = g_current_game_options;
	if (options && options->flag1120 && options->id_a == id_a && options->id_b == id_b)
	{
		simulation_halt();
	}
	if (g_network_time_is_fixed)
	{
		time = g_network_time_fixed_value;
	}
	else
	{
		time = GetTickCount();
	}
}

/* ---- start-match ---- */

void network_session_host_renew_seed(c_network_game_session *session);

// @retail 0x728b0
void c_session_state_start_match::enter(long a, long b, long c)
{
	c_network_game_session *s = owner->session_b;
	if (!skip_cleanup && s->state != 0 && !network_session_has_begun_leaving(s))
	{
		network_session_leave(s, false);
	}
	network_session_host_renew_seed(s);
	mode = 3;
	unknown14 = 0;
	unknown18 = 0;
}

#pragma inline_depth(0)
// @retail 0x72900
void c_session_state_start_match::leave(long a)
{
	c_network_game_session *s = owner->session_a;
	if (mode == 3)
	{
		mode = 1;
	}
	long state = s->state;
	if (state == 5 || state == 6 || state == 7 || state == 8)
	{
		network_session_host_set_value49f8(s, mode);
	}
	else
	{
		volatile long local_0 = state;
	}
}
#pragma inline_depth(255)

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)

/* ---- matchmaking ---- */

// @retail 0x70a20
void c_session_state_matchmaking::enter(long a, long b, long c)
{
	c_network_game_session *s = owner->session_a;
	if (!skip_cleanup)
	{
		c_network_game_session *t = owner->session_b;
		if (t->state != 0 && !network_session_has_begun_leaving(t))
		{
			network_session_leave(t, false);
		}
	}
	unknown968 = 0;
	unknowna7c = 0;
	unknown970 = 0;
	unknowna68 = 0;
	if (g_network_time_is_fixed)
	{
		time = g_network_time_fixed_value;
	}
	else
	{
		time = GetTickCount();
	}
	mode = 3;
	long state = s->state;
	bool live = false;
	if (state == 5 || state == 6 || state == 7 || state == 8)
	{
		live = true;
	}
	else
	{
		volatile long local_0 = state;
	}
	flag10 = live;
	memset(unknown14, 0, sizeof(unknown14));
}

#pragma inline_depth(0)
// @retail 0x70ad0
void c_session_state_matchmaking::leave(long a)
{
	c_network_game_session *s = owner->session_a;
	if (mode == 3)
	{
		mode = 1;
	}
	if (flag97c)
	{
		session_search_stop(&flag97c);
	}
	if (flaga78)
	{
		finish_search_timing(mode == 2);
	}
	if (flaga64)
	{
		finish_hosting_timing(mode == 2);
	}
	long state = s->state;
	if (state == 5 || state == 6 || state == 7 || state == 8)
	{
		network_session_host_set_value49f8(s, mode);
	}
	else
	{
		volatile long local_0 = state;
	}
}
#pragma inline_depth(255)

/* ---- post-match ---- */

// @retail 0x72b50
bool c_session_state_post_match::update()
{
	bool result;
	s_session_owner *o = owner;
	c_network_game_session *a = o->session_a;
	c_network_game_session *b = o->session_b;
	result = leave_ended_sessions();
	volatile bool local_0 = result;
	if (!result && !o->failed)
	{
		if (b->type == 5 && (a->type == 13 || a->type == 12))
		{
			if (!SESSION_STATE_IS_LIVE(b->state) || !a->is_session_host())
				goto local_1;
			long index = b->member_index;
			s_session_snapshot snapshot;
			s_session_snapshot compare;
			memset(&snapshot, 0, sizeof(snapshot));
			snapshot.unknown40 = 2;
			network_session_get_key(b, (s_session_id *)snapshot.unknown04, snapshot.unknown0c, NULL, &snapshot.unknown00);
			memcpy(snapshot.words, b->members[index].words, sizeof(snapshot.words));
			if (!network_session_get_data5ddc(a, (s_parameters_part *)&compare) || memcmp(&compare, &snapshot, sizeof(snapshot)) != 0)
				network_session_host_set_data5ddc(a, (const s_parameters_part *)&snapshot);
			result = local_0;
		}
		else
		{
			network_session_leave(b, false);
			result = true;
		}
	}
local_1:
	return result;
}

/* ---- joining ---- */

// @retail 0x6fd10
bool c_session_state_joining::update()
{
	s_session_owner *o = owner;
	c_network_game_session *c = o->session_c;
	c_network_game_session *a = o->session_a;
	if (unknown104 == 0 && flag10)
	{
		session_state_joining_update_lookup(this);
	}
	if (unknown104 == 0 && !flag10)
	{
		if (a->state != 0)
		{
			session_state_joining_update_with_party(this);
		}
		else
		{
			session_state_joining_update_alone(this);
		}
	}
	if (unknown104 != 0)
	{
		if (a->is_session_host())
			network_session_set_mode(a, 1);
	}
	if (flagf8)
	{
		c_network_game_session *swap = o->session_a;
		o->session_a = o->session_c;
		o->session_c = swap;
		c = swap;
		unknown104 = 2;
	}
	if (unknown104 != 0)
	{
		network_session_leave(c, false);
		o->failed = true;
		o->error_code = 1;
		o->data_size = 0;
		long *d = o->data;
		*d = 0;
		if (o->data_size > 0)
		{
			memcpy(d, 0, o->data_size);
		}
	}
	return false;
}

// @retail 0x6fe20
void c_session_state_joining::enter(long a, long b, long c)
{
	if (!skip_cleanup)
	{
		c_network_game_session *s = owner->session_b;
		if (s->state != 0 && !network_session_has_begun_leaving(s))
		{
			network_session_leave(s, false);
		}
	}
	unknownfc = 0;
	unknown100 = 0;
	unknown104 = 0;
}

// @retail 0x6fe80
void c_session_state_joining::leave(long a)
{
	session_state_joining_clean_up();
}

/* ---- post-game ---- */

#pragma inline_depth(0)
// @retail 0x6f050
bool c_session_state_post_game::update()
{
	s_session_owner *o = owner;
	c_network_game_session *a = o->session_a;
	bool result = leave_ended_sessions();
	if (!result && !o->failed && a->type != 5)
	{
		session_owner_request_state(o, 1, 0, 0);
		result = true;
	}
	return result;
}
#pragma inline_depth(255)


/* ---- the session client ---- */

// Tells whether the player is one of those listed in the match session's published summary.
// @retail 0x6daa0
bool c_session_client::session_client_player_may_join(long a)
{
	c_network_game_session *s = session;
	bool result = false;
	if (SESSION_STATE_IS_LIVE(s->state) && s->flag49fd)
	{
		void *address = s->data4a00;
		if (address)
		{
			result = session_summary_find_player(address, a) != NONE;
		}
	}
	return result;
}

struct s_session_join_request;
bool network_session_reply_join_request(c_network_game_session *session, long address, const s_session_join_request *request, long reason);

// Queues a machine's request to join the match session, or refuses it when it is invalid or already in.
// @retail 0x6dae0
void c_session_client::session_client_receive_join_request(long a, s_session_remote *remote)
{
	c_network_game_session *s = session;
	if (SESSION_STATE_IS_LIVE(s->state) && s->flag49fd)
	{
		void *address = s->data4a00;
		if (address && session_client_request_is_valid(remote))
		{
			if (session_client_has_request_from(remote))
			{
				return;
			}
			if (remote->has_address && session_summary_find_machine(address, remote->address144) != NONE)
			{
				return;
			}
			if (remote->has_address && session_summary_has_any_player(address, remote->address04, remote->id))
			{
				goto fallback;
			}
			if (session_client_add_request(a, remote))
			{
				return;
			}
		}
	}
fallback:
	network_session_reply_join_request(session, a, (const s_session_join_request *)remote, 3);
}

// Refuses all waiting requests to join when the session closes.
// @retail 0x6dbc0
void c_session_client::session_client_session_closed()
{
	session_client_answer_all_requests(this, 3);
}

// The member index is a named local with a reference bound to it, so it is not folded
// back into the member address: it takes EDX ahead of this, which moves this to EBX as
// in retail. Cases 7 and 8 written apart give retail's direct seven-entry jump table.
// @retail 0x6dbd0
void c_session_client::session_client_member_left(const s_session_id *id)
{
	c_network_game_session *s = session;
	switch (s->state)
	{
	case 2:
		return;
	case 3:
		break;
	case 4:
		return;
	case 5:
		break;
	case 6:
		return;
	case 7:
		if (s->flag7420)
		{
			return;
		}
		break;
	case 8:
		if (s->flag7420)
		{
			return;
		}
		break;
	}
	if (mode == 2 && s->type == 1)
	{
		long member_index = s->current_member;
		long &index = member_index;
		if (memcmp(&s->members[index].id, id, sizeof(*id)) != 0)
		{
			session_client_remove_machine(this, id);
		}
	}
}

/* ---- shared by the states ---- */

/* ends the hosted game early (network configuration) */


static inline long session_time_get(void)
{
	long time;
	if (g_network_time_is_fixed)
	{
		time = g_network_time_fixed_value;
	}
	else
	{
		time = GetTickCount();
	}
	return time;
}

#pragma inline_depth(0)
PRIVATE __forceinline void session_owner_request_pre_game(s_session_owner *arg_0)
{
 session_owner_request_state(arg_0, 1, 0, 0);
}
#pragma inline_depth(255)

// Leaves sessions that ended or that the state does not use, and asks for the state that fits what is left.
// @retail 0x6dfa0 standard
bool c_session_state::leave_ended_sessions()
{
	s_session_owner *o = owner;
	c_network_game_session *a = o->session_a;
	c_network_game_session *b = o->session_b;
	bool result = false;
	if (b->state == 10)
	{
		if (b->value7420 == 1)
		{
			g_session_lobby_state.session_booted = true;
		}
		network_session_leave(b, false);
		network_session_leave(a, false);
	}
	if (a->state == 10)
	{
		if (a->value7420 == 1)
		{
			g_session_lobby_state.session_booted = true;
		}
		network_session_leave(b, false);
		network_session_leave(a, false);
	}
	if (skip_cleanup)
	{
		if (b->state == 0)
		{
			session_owner_request_state(owner, 1, 0, 0);
		}
		else if (network_session_has_begun_leaving(b))
		{
			session_owner_request_pre_game(owner);
		}
	}
	else
	{
		if (b->state != 0 && !network_session_has_begun_leaving(b) && index != 5)
		{
			network_session_leave(b, false);
			result = true;
		}
	}
	if (unknown0d)
	{
		if (a->state == 0 || network_session_has_begun_leaving(a))
		{
			session_owner_request_state(owner, 0, 0, 0);
		}
	}
	return result;
}

static inline long session_get_countdown(c_network_game_session *session)
{
	long result = NONE;
	if (session_state_is_live(session) && session->flag49a8)
	{
		result = session->value49ac;
	}
	return result;
}

// Lowers the session's start countdown by one for each second that passes.
// @retail 0x6e360
bool c_session_state_pre_game::tick_start_countdown()
{
	c_network_game_session *session = owner->session_a;
	long countdown = session_get_countdown(session);
	if (countdown != unknown18)
	{
		unknown14 = session_time_get();
		unknown18 = countdown;
	}
	if (countdown >= 0)
	{
		long local_0 = unknown14;
		if (session_time_get() - local_0 >= 1000 && countdown > 0)
		{
			unknown14 = session_time_get();
			unknown18 = --countdown;
			network_session_start_countdown(session, true, countdown, 0, NULL);
		}
	}
	return false;
}

// Gives the host's session a new game id and random seed, and clears the old player table and finish flag.
// @retail 0x6e620
void network_session_host_prepare_game(c_network_game_session *s)
{
	if (s->is_session_host() && s->type == 2)
	{
		long now = time(NULL);
		long seed = rand() ^ GetTickCount() ^ now;
		long id[2];
		transport_get_random_bytes(sizeof(id), (byte *)id);
		s->set_values_4da0(id[0], id[1]);
		s->set_value_4da8(seed);
		s->clear_value_49c4();
		s->set_data_4f24(NULL, NULL);
	}
}

// Hands the hosting over to a better machine once before an online game, and tells when that is settled.
// @retail 0x6e6b0
bool network_session_host_settle_hosting(c_network_game_session *s, byte *p)
{
	if (!s->is_session_host())
	{
		*p = false;
		return false;
	}
	if (!g_bandwidth_estimate_enabled)
		goto local_0;
	{
		if (s->state == 7 && !s->flag7420)
		{
			return false;
		}
		if (s->state != 5)
		{
			return false;
		}
		if (*p)
		{
			goto local_0;
		}
		*p = true;
		return network_session_host_leave_to_peer(s, NONE) ? false : true;
	}
local_0:
	return true;
}

// Tells whether the session has a valid hopper and the level range of the request is in order.
// @retail 0x6dcc0
bool c_session_client::session_client_request_is_valid(s_session_remote *remote)
{
	bool result = true;
	c_network_game_session *current = session;
	long index = NONE;
	if (current->state > 2 && current->state <= 8)
		index = current->value49c8;
	if (!matchmaking_hopper_get(index) || remote->unknown170 > remote->unknown16c)
	{
		result = false;
	}
	return result;
}

// Returns the milliseconds since the session's mode last changed.
// @retail 0x70160
long network_session_get_mode_time(c_network_game_session *session)
{
	long started = session->time4984;
	return session_time_get() - started;
}

// Ends the timing of a search for sessions and, if it succeeded, adds it to the totals.
// @retail 0x70c50
void c_session_state_matchmaking::finish_search_timing(bool flag)
{
	if (flag)
	{
		long started = unknowna7c;
		long elapsed = session_time_get() - started;
		s_session_state_matchmaking_view *state = (s_session_state_matchmaking_view *)this;
		state->unknowna90++;
		state->unknowna94 += elapsed;
	}
	flaga78 = false;
}

// Ends the timing of a match hosted here and, if it succeeded, adds it to the totals.
// @retail 0x70d20
void c_session_state_matchmaking::finish_hosting_timing(bool flag)
{
	if (flag)
	{
		long started = unknowna68;
		long elapsed = session_time_get() - started;
		s_session_state_matchmaking_view *state = (s_session_state_matchmaking_view *)this;
		state->unknowna84++;
		state->unknowna88 += elapsed;
	}
	flaga64 = false;
}

// Puts the party's session into searching for a match to join, and starts timing it.
// @retail 0x70c00
void matchmaking_begin_search(c_session_state_matchmaking *state)
{
	network_session_set_mode(state->owner->session_a, 7);
	state->unknown968 = time(NULL);
	state->unknowna7c = session_time_get();
	((s_session_state_matchmaking_view *)state)->unknowna8c++;
	state->flaga78 = true;
}

PRIVATE __forceinline void matchmaking_begin_hosting(c_session_state_matchmaking *arg_0, long arg_1)
{
	*(long *)((byte *)arg_0 + 0xa70) = arg_1;
	*(long *)((byte *)arg_0 + 0xa74) = 0;
}

// Puts the party's session into hosting a match of its own, and starts timing it.
// @retail 0x70c90
void matchmaking_begin_hosting(c_session_state_matchmaking *state)
{
	c_session_state_matchmaking *const *state_reference = &state;
	network_session_set_mode((*state_reference)->owner->session_a, 10);
	long now = session_time_get();
	long attempts = ((s_session_state_matchmaking_view *)state)->unknowna80;
	state->unknowna68 = now;
	((s_session_state_matchmaking_view *)state)->unknowna80 = attempts + 1;
	state->flaga64 = true;
	*(long *)((byte *)state + 0xa6c) = 0;
	matchmaking_begin_hosting(state, session_time_get());
}

// Tells whether every member of the match session has registered for its online round.
// @retail 0x72140
bool matchmaking_is_round_registered(c_session_state_matchmaking *state)
{
	c_network_game_session *session = state->owner->session_b;
	bool result = true;
	for (long index = 0; index < session->member_count && result; index++)
	{
		if (session->members[index].properties.unknownc4 != 2)
			result = false;
	}
	return result;
}

#include "online_round_state.h"
long __stdcall online_round_get_status(long a, long b);
void online_round_begin(const s_session_id *session_id, const s_session_id *round_key,
	__int64 arg_2, bool free_for_all);

PRIVATE __forceinline bool matchmaking_update_round_registration(s_session_id arg_0, s_session_id arg_1)
{
	return *(__int64 *)&arg_0 != *(__int64 *)&arg_1;
}

// Registers this machine for the match session's online round, and ends the old round when it has none.
// @retail 0x72170
void matchmaking_update_round_registration(c_session_state_matchmaking *state)
{
	c_network_game_session *session = state->owner->session_b;
	if (session_state_is_live(session))
	{
		if (session_state_is_live(session) && session->flag49e8)
		{
			s_session_id key;
			key.a = session->value49f0;
			key.b = session->value49f4;
			if (matchmaking_update_round_registration(g_online_round_state.round_key, key) ||
				!online_round_get_status(g_online_round_state.unknown_510540.a, g_online_round_state.unknown_510540.b))
			{
				byte *variant = NULL;
				if (session_state_is_live(session))
					variant = session->data4db0;
				bool free_for_all = (variant[0x48] & 1) != 0;
				const s_session_id *id = NULL;
				if (session->state && session->flag24)
					id = (const s_session_id *)&session->unknown1c;
				online_round_begin(id, &key, session->get_values_4da0(), free_for_all);
			}
		}
		else if (g_online_round_state.state)
		{
			g_online_round_state.unknown_51051c = true;
			g_online_round_state.unknown_51051d = true;
		}
	}
}

bool network_session_host_clear_flag49fc(c_network_game_session *session);
struct s_member_quality_collection;
struct s_message_identities;
struct s_message_identity;
void network_session_choose_best_host(long current, const s_member_quality_collection *collection,
	long *selected, long *first, long *second, long *level);
bool session_players_share_group(const s_message_identities *message, s_message_identity *common, bool *missing, bool *different);
long matchmaking_hopper_get_minimum_players(s_surface_description *variant);
long matchmaking_hopper_get_player_capacity(s_surface_description *variant);
long matchmaking_hopper_minimum_team_size(s_surface_description *variant);
long matchmaking_hopper_maximum_team_size(s_surface_description *variant);
long matchmaking_hopper_get_team_count(s_surface_description *variant);

#pragma inline_depth(0)
static __forceinline void matchmaking_clear_stop_request(c_network_game_session *arg_0)
{
	network_session_host_clear_flag49fc(arg_0);
}

static __forceinline long matchmaking_get_minimum_players(s_surface_description *arg_0)
{
	return matchmaking_hopper_get_minimum_players(arg_0);
}
#pragma inline_depth(255)

// 0x1932c0 stays out of line through the wrapper above (inlined in the default arm otherwise),
// and the barrier keeps the inlined 0x193440 reloading the type.
// @retail 0x72330
void matchmaking_setup_search(c_session_state_matchmaking *state)
{
	s_session_owner *owner = state->owner;
	c_network_game_session *session = owner->session_a;
	long member = session->member_index;
	s_member_quality_collection *members = (s_member_quality_collection *)&session->value4c;
	s_matchmaking_player_values *values = (s_matchmaking_player_values *)state;
	matchmaking_clear_stop_request(session);
	if (state->mode == 3)
	{
		const byte *summary = session_state_is_live(session) && session->flag49fd ? session->data4a00 : NULL;
		if (summary)
		{
			memcpy(values->summary, summary, 0x308);
			if (!values->player_count) state->mode = 1;
		}
		else state->mode = 1;
	}
	if (state->mode == 3)
	{
		long selected = session_state_is_live(session) ? session->value49c8 : NONE;
		if (selected != NONE) values->selected = selected;
		else state->mode = 1;
		if (state->mode == 3)
		{
			s_surface_description *variant = matchmaking_hopper_get(values->selected);
			if (variant) memcpy(values->unknown1c, variant, 0x614);
			else state->mode = 1;
		}
	}
	if (state->mode == 3)
	{
		long level;
		network_session_choose_best_host(member, members, NULL, NULL, NULL, &level);
		values->limit = NONE;
		s_surface_description *variant = (s_surface_description *)values->unknown1c;
		long type = *(long *)variant;
		bool depth_type = type == 5 || type == 3 || type == 4;
		if (depth_type)
		{
			_ReadWriteBarrier();
			if (matchmaking_hopper_get_team_count(variant) > 0 && matchmaking_hopper_minimum_team_size(variant) > 0)
			{
				long count = level / matchmaking_hopper_get_team_count(variant);
				if (count >= matchmaking_hopper_minimum_team_size(variant))
				{
					if (count > matchmaking_hopper_maximum_team_size(variant)) count = matchmaking_hopper_maximum_team_size(variant);
					values->limit = matchmaking_hopper_get_team_count(variant) * count;
				}
			}
		}
		else
		{
			if (level >= matchmaking_get_minimum_players(variant))
			{
				if (level > matchmaking_hopper_get_player_capacity(variant)) level = matchmaking_hopper_get_player_capacity(variant);
				values->limit = level;
			}
		}
	}
	if (state->mode == 3)
	{
		values->common_found = session_players_share_group((const s_message_identities *)members,
			(s_message_identity *)values->common, NULL, NULL);
		network_session_choose_best_host(member, members, NULL, &values->first, &values->second, NULL);
		if (state->mode == 3) *(bool *)state->unknown14 = true;
	}
}
#pragma function(_ReadWriteBarrier)

// Numbers the matchmaking step for the menus: searching, gathering players, joining or round registered.
// @retail 0x70570
long matchmaking_get_stage(c_session_state_matchmaking *state)
{
	long result = 0;
	c_network_game_session *session = state->owner->session_b;
	switch (state->owner->session_a->type)
	{
	case 6:
		result = 1;
		break;
	case 7:
		result = 1;
		break;
	case 8:
		result = 3;
		break;
	case 9:
		result = 3;
		break;
	case 10:
		result = 2;
		break;
	case 11:
	case 12:
	case 13:
		result = session_state_is_live(session) && session->flag49e8 ? 4 : 2;
		break;
	}
	return result;
}

// Goes on to the start-match state once the match session starts, or to post-match if it is over.
// @retail 0x71f80
bool matchmaking_enter_started_match(c_session_state_matchmaking *state)
{
	bool local_0 = false;
	s_session_owner *owner = state->owner;
	c_network_game_session *session = owner->session_b;
	long current = session->state;
	if (current != 0)
	{
		if (!network_session_has_begun_leaving(session) && current > 2 && current <= 8)
		{
			switch (session->type)
			{
			case 2:
			case 3:
			case 4:
				session_owner_request_state(owner, 7, 0, 0);
				state->mode = 2;
				local_0 = true;
				break;
			case 5:
				session_owner_request_state(owner, 9, 0, 0);
				state->mode = 2;
				local_0 = true;
				break;
			}
		}
	}
	return local_0;
}

bool network_session_is_leaving(c_network_game_session *session);

struct s_session_search;
struct s_search_session;
void session_search_mark_session(s_session_search *search, const s_search_session *session);

// Waits until the found session is joined, or marks it as failed and searches again.
// @retail 0x71210
bool matchmaking_update_joining(c_session_state_matchmaking *state)
{
	bool result = false;
	s_session_owner *owner = state->owner;
	c_network_game_session *session = owner->session_a;
	c_network_game_session *other = owner->session_b;
	if (session->is_session_host() && session->type == 8)
	{
		if (other->state == 0)
		{
			if (state->flag97c)
				session_search_mark_session((s_session_search *)((byte *)state + 0x97c), (const s_search_session *)((byte *)state + 0xa20));
			network_session_set_mode(session, 7);
			result = true;
		}
		else if (session_state_is_live(other))
		{
			network_session_set_mode(session, 9);
			state->unknown970 = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
			result = true;
		}
	}
	return result;
}

long matchmaking_hopper_get_minimum_players(s_surface_description *variant);
long matchmaking_hopper_get_player_capacity(s_surface_description *variant);
long network_session_get_maximum_players(c_network_game_session *session);

// Gets the players gathered in the match session, and the most and the fewest it takes.
// @retail 0x705f0
bool matchmaking_get_player_counts(c_session_state_matchmaking *state, long *players, long *maximum, long *minimum)
{
	bool result = false;
	if (state->mode == 3)
	{
		long type = state->owner->session_a->type;
		if (type >= 11 && type <= 13)
		{
			c_network_game_session *session = state->owner->session_b;
			if (session && session_state_is_live(session) && !network_session_has_begun_leaving(session))
			{
				byte *membership = (byte *)session + 0x4c;
				s_surface_description *variant = matchmaking_hopper_get(session->get_value_49c8());
				if (variant)
				{
					if (membership)
					{
						if (minimum)
							*minimum = matchmaking_hopper_get_minimum_players(variant);
						if (maximum)
							*maximum = matchmaking_hopper_get_player_capacity(variant);
						if (players)
							*players = *(long *)(membership + 0x10cc);
					}
				}
				else if (membership)
				{
					long limit = network_session_get_maximum_players(session);
					if (players)
						*players = *(long *)(membership + 0x10cc);
					if (maximum)
					{
						*maximum = limit;
						*minimum = limit;
					}
				}
				result = true;
			}
		}
	}
	return result;
}

long network_session_find_member(c_network_game_session *session, const s_session_member_identity *identity);

// Ends matchmaking if a party member failed to register for the round, or if the party asked to stop.
// @retail 0x72260
void matchmaking_check_stop_request(c_session_state_matchmaking *state)
{
	c_network_game_session *other = state->owner->session_b;
	c_network_game_session *session = state->owner->session_a;
	bool waiting = false;
	bool failed = false;
	if (session_state_is_live(other))
	{
		for (long i = 0; i < other->member_count; i++)
		{
			if (network_session_find_member(session, (const s_session_member_identity *)other->members[i].words) != NONE)
			{
				long status = other->members[i].properties.unknownc4;
				if (status != 0)
				{
					if (status > 0 && status <= 2)
						waiting = true;
					else
						failed = true;
				}
			}
		}
	}
	if (failed)
		state->mode = 17;
	else if (!waiting && session_state_is_live(session) && session->flag49fc)
		state->mode = 4;
}

#pragma inline_depth(0)
// Gives the host's session a new random seed and clears its finish flag.
// @retail 0x72950
void network_session_host_renew_seed(c_network_game_session *session)
{
	long seed = 0;
	long current = session->state;
	if (current == 5 || current == 6 || current == 7 || current == 8)
	{
		time_t now = time(NULL);
		seed = rand();
		long &value = seed;
		value ^= GetTickCount();
		value ^= (long)now;
		session->set_value_4da8(seed);
		session->clear_value_49c4();
	}
	else
	{
		volatile long unused = current;
	}
}
#pragma inline_depth(255)

#pragma inline_depth(0)
// Leaves the match session; as its host, first lets the other members go for up to ten seconds.
// @retail 0x70b70
void matchmaking_leave_match_session(c_session_state_matchmaking *state)
{
	c_network_game_session *session = state->owner->session_b;
	long current = session->state;
	if (current != 0 && !network_session_has_begun_leaving(session))
	{
		if (current == 5 || current == 6 || current == 7 || current == 8)
		{
			if (session->type != 14 && !network_session_is_leaving(session))
				network_session_set_mode(session, 14);
			if (session->member_count <= 1 ||
				(session->type == 14 && network_session_get_mode_time(session) >= g_network_configuration.value1a8))
				session->leave(false);
		}
		else
		{
			volatile long unused = current;
			session->leave(false);
		}
	}
}
#pragma inline_depth(255)

struct s_entry_c;
struct s_game_variant_type_view;
struct s_session_data4db0;
struct s_network_session_membership;
struct s_session_summary;
bool game_variant_choose_map(long index, long *map_id, byte *settings);
s_entry_c *level_find_multiplayer_map(long key);
long game_variant_get_session_kind(const s_game_variant_type_view *settings);
bool __stdcall network_session_host(c_network_game_session *session, long mode, long local,
	const XNKID *kid, const XNKEY *key, long count, const dword *identities,
	const long *values, const s_session_id *id, long timeout);
s_network_session_membership *network_session_get_membership_block(c_network_game_session *session, long *current_member, long *member_index);
bool network_session_parameters_set_value49c8(c_network_game_session *session, long value);
long network_session_get_language(c_network_game_session *session);
bool network_session_parameters_set_language(c_network_game_session *session, long language);
bool network_session_host_set_summary(c_network_game_session *session, const s_session_summary *summary);
bool network_session_parameters_set_value4dac(c_network_game_session *session, long value);
bool network_session_parameters_set_data4db0(c_network_game_session *session, const s_session_data4db0 *data);

// Chooses a map and variant from the hopper and hosts a match session for the party with them.
// @retail 0x71480
bool matchmaking_update_hosting(c_session_state_matchmaking *state)
{
	bool result = false;
	s_session_owner *owner = state->owner;
	c_network_game_session *session = owner->session_a;
	c_network_game_session *other = owner->session_b;
	if (session->type == 10)
	{
		matchmaking_leave_match_session(state);
		if (session->is_session_host())
		{
			if (other->state == 0)
			{
				long map_id;
				byte settings[0x130];
				s_entry_c *map = NULL;
				if (!game_variant_choose_map(*(long *)((byte *)state + 0x18), &map_id, settings))
				{
					state->mode = 13;
					result = true;
				}
				if (state->mode == 3)
				{
					map = level_find_multiplayer_map(map_id);
					if (!map)
					{
						state->mode = 12;
						result = true;
					}
				}
				if (state->mode == 3)
				{
					long value = game_variant_get_session_kind((const s_game_variant_type_view *)settings);
					s_parameters_part part;
					memset(&part, 0, sizeof(part));
					part.unknown00 = 0;
					part.unknown40 = 2;
					const s_session_id *id = NULL;
					if (session->state && session->flag24)
						id = (const s_session_id *)&session->unknown1c;
					s_session_id original = *id;
					if (network_session_host(other, 2, 0, NULL, NULL,
						*(long *)((byte *)state + 0x7b4), (const dword *)((byte *)state + 0x7b8),
						(const long *)((byte *)state + 0x878), &original, NONE))
					{
						byte *manager = *(byte **)((byte *)owner + 0x3c);
						long current_member, member_index;
						byte *membership = (byte *)network_session_get_membership_block(other, &current_member, &member_index);
						if (other->state && other->flag24)
						{
							*(s_session_id *)part.unknown04 = *(s_session_id *)&other->unknown1c;
							memcpy(part.unknown0c, other->data25, 16);
						}
						memcpy(part.unknown1c, membership + 12 + member_index * 0x10c, 36);
						network_session_host_set_data5ddc(session, &part);
						network_session_parameters_set_value49c8(other, *(long *)((byte *)state + 0x18));
						network_session_parameters_set_language(other, network_session_get_language(session));
						other->set_value_4994(*(long *)((byte *)state + 0x938));
						network_session_parameters_set_value4d08(other, NONE, map_id, (const char *)map + 0xb4c);
						network_session_host_set_summary(other, (const s_session_summary *)((byte *)state + 0x630));
						network_session_parameters_set_value4dac(other, value);
						network_session_parameters_set_data4db0(other, (const s_session_data4db0 *)settings);
						s_session_id random_id;
						transport_get_random_bytes(8, (byte *)&random_id);
						other->set_values_4da0(random_id.a, random_id.b);
						if (*(long *)(manager + 8)) *(long *)(manager + 8) = 0;
						network_session_set_mode(session, 11);
						result = true;
					}
					else
					{
						state->mode = 10;
						result = true;
					}
				}
			}
		}
	}
	return result;
}

#pragma pack(push, 4)
struct s_matchmaking_identity
{
	unsigned __int64 user;
	dword flags;
};
struct s_matchmaking_summary
{
	long machine_count;
	s_session_id machine_ids[16];
	s_matchmaking_identity machine_users[16];
	long machine_times[16];
	long player_count;
	s_matchmaking_identity player_users[16];
	long first[16];
	long second[16];
	long third[16];
};
#pragma pack(pop)
bool network_session_parameters_set_summary(c_network_game_session *session, const s_session_summary *summary);
bool network_session_parameters_set_mode(c_network_game_session *session, long mode);

static __forceinline void matchmaking_summary_add_players(byte *arg_0, s_matchmaking_summary *arg_1)
{
	arg_1->player_count = 0;
	dword local_0 = *(dword *)(arg_0 + 0x10d0);
	for (long local_1 = 0; local_1 < 16; local_1++)
	{
		if (local_0 & (1 << local_1))
		{
			arg_1->player_users[arg_1->player_count] = *(s_matchmaking_identity *)(arg_0 + 0x10d4 + local_1 * 0x13c);
			arg_1->first[arg_1->player_count] = NONE;
			arg_1->second[arg_1->player_count] = NONE;
			arg_1->third[arg_1->player_count] = 0;
			arg_1->player_count++;
		}
	}
}

// Publishes the party's summary and puts its session into the first matchmaking mode.
// @retail 0x70280
void matchmaking_start(c_session_state_matchmaking *state)
{
	c_network_game_session *session = state->owner->session_a;
	byte *local_0 = (byte *)&session->value4c;
	s_matchmaking_summary summary;
	memset(&summary, 0, sizeof(summary));
	matchmaking_summary_add_players(local_0, &summary);
	summary.machine_count = 1;
	const s_session_id *id = NULL;
	if (session->state && session->flag24)
		id = (const s_session_id *)&session->unknown1c;
	summary.machine_ids[0] = *id;
	session_players_share_group((const s_message_identities *)&session->value4c,
		(s_message_identity *)&summary.machine_users[0], NULL, NULL);
	state->mode = 1;
	if (session->is_session_host())
	{
		network_session_host_set_summary(session, (const s_session_summary *)&summary);
		network_session_set_mode(session, 6);
		state->mode = 3;
	}
	else
	{
		if (network_session_parameters_set_summary(session, (const s_session_summary *)&summary) &&
			network_session_parameters_set_mode(session, 6))
			state->mode = 3;
	}
}

long g_matchmaking_strict_nat_search_count;
long online_get_nat_type(void);
long network_clock_elapsed(long time);

/* once the live session's search is done, picks hosting or joining and
   starts it: true when it made the choice */
// @retail 0x70d60
bool matchmaking_update_role_choice(c_session_state_matchmaking *state)
{
	c_network_game_session *session = state->owner->session_a;
	bool result = false;
	matchmaking_leave_match_session(state);
	if (session->is_session_host() && state->mode == 3)
	{
		if (!*(bool *)((byte *)state + 0x954))
		{
			long started = state->time;
			if (session_time_get() - started >= 5000)
				state->mode = 18;
		}
		if (state->mode == 3 && *(bool *)((byte *)state + 0x954))
		{
			bool host = false;
			if (!state->unknowna7c || network_clock_elapsed(state->unknowna7c) >= network_clock_elapsed(state->unknowna68))
				host = true;
			if (!host)
			{
				bool restricted = g_network_configuration.flag1ac;
				if (*(long *)((byte *)state + 0x938) == NONE)
					host = true;
				if (!host && restricted && online_get_nat_type() == 3)
				{
					if (g_matchmaking_strict_nat_search_count++ < g_network_configuration.value1b0)
						host = true;
					else
						g_matchmaking_strict_nat_search_count = 0;
				}
			}
			if (state->flaga78)
				state->flaga78 = false;
			if (state->flaga64)
				state->flaga64 = false;
			if (host)
				matchmaking_begin_search(state);
			else
				matchmaking_begin_hosting(state);
			result = true;
		}
	}
	return result;
}

struct s_match_player_list
{
	byte unknown00[12];
	long count;
	byte unknown10[4];
	byte identities[16][12];
	long valuesd4[16];
	long values114[16];
	long values154[16];
};
struct s_match_player_properties
{
	word name[32];
	long field40;
	byte field44[4];
	unsigned __int64 field48;
	unsigned __int64 field50;
	byte unknown58[0x7c - 0x58];
	byte field7c;
	byte unknown7d[7];
	long field84;
	short field88;
	short field8a;
	long field8c;
};
bool network_session_host_set_player_properties(c_network_game_session *session, long player_index, const byte *properties);

// Writes each player's team, hopper, level and rating to its properties in the match session.
// @retail 0x71ff0
void matchmaking_assign_teams(c_session_state_matchmaking *state, long value,
	const s_match_player_list *list, const long *indices)
{
	c_network_game_session *session = state->owner->session_b;
	for (long player = 0; player < 16; player++)
	{
		if (session->player_mask & (1 << player))
		{
			long first = NONE;
			long second = NONE;
			long third = NONE;
			long index = NONE;
			for (long i = 0; i < list->count; i++)
			{
				if (!memcmp(&session->players[player].user_id, list->identities[i], 12))
				{
					index = indices[i];
					first = list->values154[i];
					second = list->valuesd4[i];
					third = list->values114[i];
					break;
				}
			}
			s_match_player_properties properties = *(s_match_player_properties *)session->players[player].propertiesa8;
			properties.field7c = (byte)index;
			properties.field84 = value;
			properties.field8c = third;
			properties.field8a = (short)second;
			properties.field88 = (short)first;
			network_session_host_set_player_properties(session, player, (const byte *)&properties);
		}
	}
}

long network_clock_now(void);
long network_clock_elapsed(long time);

bool network_session_host_become_leader(c_network_game_session *session);

// @retail 0x72700
bool c_session_state_start_match::update()
{
    s_session_owner *o = owner;
    c_network_game_session *a = o->session_a;
    c_network_game_session *b = o->session_b;
    bool result = leave_ended_sessions();
    if (!result && !o->failed && SESSION_STATE_IS_LIVE(b->state))
    {
        if (b->type == 4)
        {
            session_owner_request_state(o, 8, 0, 0);
            mode = 2;
        }
        else if (b->type == 2 || b->type == 3)
        {
            bool ready = network_session_build_game_roster(b) && network_session_host_settle_hosting(b, &unknown14);
            if (ready)
            {
                if (!unknown18)
                    unknown18 = network_clock_now();
                long remaining_raw = 10000 - network_clock_elapsed(unknown18);
                long remaining = remaining_raw < 0 ? 0 : remaining_raw;
                network_session_host_become_leader(b);
                network_session_start_countdown(b, true, (remaining + 999) / 1000, 0, NULL);
                ready = remaining == 0;
            }
            else
                unknown18 = 0;
            if (mode == 3)
            {
                if (ready)
                {
                    network_session_set_mode(b, 4);
                    result = true;
                }
            }
            else
            {
                c_network_game_session *primary = o->session_a;
                b->leave(false);
                primary->leave(false);
            }
        }
        else if (b->type == 5)
        {
            session_owner_request_state(o, 9, 0, 0);
            mode = 2;
        }
        else
        {
            session_owner_request_state(o, 1, 0, 0);
            mode = 1;
        }
    }
    if (a->is_session_host())
        network_session_host_set_value49f8(a, mode);
    return result;
}

long network_session_check_hopper_eligibility(c_network_game_session *session, long variant_index);
bool network_session_members_ready(c_network_game_session *session, dword *unready_mask);

// Starts matchmaking or the game when the countdown is over and the members are ready.
// @retail 0x6e410
bool c_session_state_pre_game::start_when_countdown_ends()
{
 c_network_game_session *session = owner->session_a;
 long countdown = session_get_countdown(session);
 if (!countdown)
 {
  long remaining = NONE;
  if (SESSION_STATE_IS_LIVE(session->state))
   remaining = session->value49a4;
  if (remaining > 1)
  {
   network_session_stop_countdown(session);
   if (session->value18 == 2)
   {
    long variant = NONE;
    if (SESSION_STATE_IS_LIVE(session->state))
     variant = session->value49c8;
    if (!network_session_check_hopper_eligibility(session, variant))
     matchmaking_start(*(c_session_state_matchmaking **)((byte *)this + 0x10));
   }
  }
  else
  {
   if (network_session_members_ready(session, NULL))
    network_session_set_mode(session, 2);
   else
    network_session_start_countdown(session, true, 1, 2, 0);
  }
 }
 return false;
}
