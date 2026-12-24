// @flags /O2 /Ob1 /arch:SSE /Gr
/* PARTY_AND_MATCH_SESSIONS.CPP: the session manager (0x527330): its state
   machine (the states at 0x52738c..0x527fd8, the owner at 0x527334), the
   game session (session_a) and the other session (session_b).
   Everything is one struct global, s_session_states (party_and_match_sessions.h). */

#include "base_definitions.h"
#include <xtl.h>
#include <string.h>
#include "globals.h"
#include "network_session_records.h"
#include "session_states.h"
#include "party_and_match_sessions.h"

s_session_states g_session_lifecycle_state;

long matchmaking_get_stage(c_session_state_matchmaking *state);
bool matchmaking_get_player_counts(c_session_state_matchmaking *state, long *players, long *maximum, long *minimum);

/* the manager state as the matchmaking queries read it (0x59570 is a separate stub:
   making it real changes how its callers in the menus compile) */
static __forceinline long network_session_manager_get_state(void)
{
	long result = 0;
	switch (g_session_lifecycle_state.state)
	{
	case 6: result = matchmaking_get_stage(&g_session_lifecycle_state.state_matchmaking); break;
	case 7: result = 5; break;
	}
	return result;
}

// Gets the match session's players, maximum and minimum, while matchmaking gathers players.
// @retail 0x594a0
bool __stdcall network_session_manager_player_counts(long a, long b, long c)
{
	bool result = false;
	long mode = g_session_lifecycle_state.state_matchmaking.mode;
	if (mode == 2)
		mode = g_session_lifecycle_state.state_start_match.mode;
	if (mode == 3)
	{
		long state = network_session_manager_get_state();
		if (state == 2 || state == 4)
			result = matchmaking_get_player_counts(&g_session_lifecycle_state.state_matchmaking, (long *)a, (long *)b, (long *)c);
	}
	return result;
}

/* the online round (0x510514..0x510547): the session being tracked is its session id; when that session changes,
   the flags are set */
#include "online_round_state.h"

/* src/online_mutelist.cpp, src/network_session_leader_query.cpp, src/network_session_manager_state.cpp */
/* the current and the other session, when they exist: retail inlines these
   here but calls them out of line from other files */
static inline bool session_manager_get_session_a(c_network_game_session **session)
{
	bool result = false;
	if (g_session_lifecycle_state.initialized)
	{
		c_network_game_session *current = (c_network_game_session *)g_session_lifecycle_state.session_a;
		if (current->state)
		{
			if (session)
			{
				*session = current;
			}
			result = true;
		}
	}
	return result;
}

static inline bool session_manager_get_session_b(c_network_game_session **session)
{
	bool result = false;
	if (g_session_lifecycle_state.initialized)
	{
		c_network_game_session *other = (c_network_game_session *)g_session_lifecycle_state.session_b;
		if (other->state)
		{
			if (session)
			{
				*session = other;
			}
			result = true;
		}
	}
	return result;
}

// Gets the party's session, if there is one.
// @retail 0x59670
bool network_session_manager_get_party(c_network_game_session **session)
{
	return session_manager_get_session_a(session);
}

// Gets the match session that matchmaking joined or hosts, if there is one.
// @retail 0x596a0
bool network_session_manager_get_match(c_network_game_session **session)
{
	return session_manager_get_session_b(session);
}
dword network_session_manager_current_state(void);

/* src/session_local_users.cpp, src/matchmaking_hopper_list.cpp */
long network_session_interface_get_value_49c8(void);
struct s_surface_description;
s_surface_description *matchmaking_hopper_get(long index);
bool matchmaking_hopper_is_party_limited(s_surface_description *variant);

/* src/network_session_host_and_peers.cpp */
void network_session_close(c_network_game_session *session);
s_session_id *network_session_get_id(c_network_game_session *session);
bool network_session_parameters_set_value49f8(c_network_game_session *session, long value);
bool network_session_parameters_set_mode(c_network_game_session *session, long mode);
bool network_session_request_mode_acknowledge(c_network_game_session *session);

#define PIN(value, lower, upper) ((value) < (lower) ? (lower) : ((value) > (upper) ? (upper) : (value)))

static inline void session_tracking_changed(void)
{
	if (((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->state)
	{
		((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->should_end_early = true;
		((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->should_skip_statistics = true;
	}
}

static inline c_network_game_session *session_manager_session_a(void)
{
	return (c_network_game_session *)g_session_lifecycle_state.session_a;
}

static inline c_network_game_session *session_manager_session_b(void)
{
	return (c_network_game_session *)g_session_lifecycle_state.session_b;
}

// @retail 0x59260
bool network_session_manager_is_joining(void)
{
	bool result = false;
	if (g_session_lifecycle_state.initialized && g_session_lifecycle_state.state == 5)
		result = true;
	return result;
}

PRIVATE __forceinline void network_session_can_lead_join(const c_network_game_session *arg_0, bool *arg_1)
{
	long local_0 = arg_0->state;
	if (!local_0)
		*arg_1 = true;
	else if (local_0 > 2 && local_0 <= 8)
		*arg_1 = arg_0->current_member == arg_0->leader_index;
}

// @retail 0x59280
void network_session_manager_check_joining_leader(void)
{
	if (g_session_lifecycle_state.initialized && g_session_lifecycle_state.state == 5 && !g_session_lifecycle_state.state_joining.join_result)
	{
		c_network_game_session *session = g_session_lifecycle_state.state_joining.owner->session_a;
		bool local_0 = false;
		network_session_can_lead_join(session, &local_0);
		if (local_0)
			g_session_lifecycle_state.state_joining.is_cancel_requested = true;
	}
}

// @retail 0x59330
bool network_session_manager_session_unready(void)
{
	bool result = false;
	c_network_game_session *session;
	if (session_manager_get_session_a(&session))
	{
		if (!network_session_has_begun_leaving(session))
			result = true;
	}
	return result;
}

// @retail 0x598f0
void network_session_check_tracking(c_network_game_session *session)
{
	if (((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->state)
	{
		if (!memcmp(&((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->session_id, network_session_get_id(session), sizeof(s_session_id)))
			session_tracking_changed();
	}
}

#include "session_searches.h"

struct s_network_session_list;
void session_owner_update(s_session_owner_view *owner);
void session_listing_store_id(c_helper_a *helper);
c_network_game_session *network_session_manager_find_session(s_network_session_list *manager, s_session_id const *id);

/* Retail reads the round state again after the session lookup and before it sets the flags. The round state is one object
   (online_round_state.h) whose session id member's address the lookup (0x75800) receives, so the compiler cannot
   prove that the call leaves the object unchanged. */
// Roasted-Codes (#1527 comment, 2026-11-26; fast reduced-image scores): the tracking globals defined in
// src/online_session_and_ratings.cpp with externs here 20 (the reread stays folded); a `const bool &` on the first test 19.
// @retail 0x59940
void network_session_manager_update(void)
{
	if (g_session_lifecycle_state.initialized)
	{
		session_owner_update((s_session_owner_view *)&g_session_lifecycle_state.state);
		((c_helper_a *)&g_session_searches.search_a)->c_helper_a::v2();
		((c_helper_a *)&g_session_searches.search_b)->c_helper_a::v2();
		session_listing_store_id((c_helper_a *)&g_session_searches.search_b);
		if (((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->state && !network_session_manager_find_session(
			(s_network_session_list *)g_session_lifecycle_state.session_list, &((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->session_id))
		{
			if (((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->state)
			{
				((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->should_end_early = true;
				((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->should_skip_statistics = false;
			}
		}
	}
}

// @retail 0x59360
void network_session_manager_leave_session_a(bool close)
{
	c_network_game_session *session = session_manager_session_a();
	if (session->state)
	{
		network_session_check_tracking(session);
		if (close)
			network_session_close(session);
		else
			network_session_leave(session, false);
	}
}

// @retail 0x593a0
void network_session_manager_leave_session_b(bool close)
{
	c_network_game_session *session = session_manager_session_b();
	if (session->state)
	{
		network_session_check_tracking(session);
		if (close)
			network_session_close(session);
		else
			network_session_leave(session, false);
	}
}

/* called by game_state_module_callbacks.cpp under its old name */
// @retail 0x593e0
void network_session_manager_reset(void)
{
	c_network_game_session *session_b = session_manager_session_b();
	if (session_b->state)
	{
		network_session_check_tracking(session_b);
		network_session_close(session_b);
	}
	c_network_game_session *session_a = session_manager_session_a();
	if (session_a->state)
	{
		network_session_check_tracking(session_a);
		network_session_close(session_a);
	}
	long state = g_session_lifecycle_state.state;
	g_session_lifecycle_state.is_updating_state = false;
	g_session_lifecycle_state.is_changing_state = true;
	if (state)
	{
		c_session_state *previous = g_session_lifecycle_state.states[state];
		c_session_state *next = g_session_lifecycle_state.states[0];
		previous->leave((long)next);
		g_session_lifecycle_state.state = 0;
		next->enter((long)previous, 0, 0);
	}
	g_session_lifecycle_state.is_changing_state = false;
}

// @retail 0x59470
bool network_session_manager_session_a_established(void)
{
	c_network_game_session *session = session_manager_session_a();
	if (session_state_is_live(session) && !session->network_type)
		return true;
	return false;
}

// @retail 0x594f0
long network_session_manager_get_match_mode(void)
{
	long mode = g_session_lifecycle_state.state_matchmaking.mode;
	if (mode == 2)
		mode = g_session_lifecycle_state.state_start_match.mode;
	return mode;
}

static inline long session_get_value49f8(c_network_game_session *session)
{
	long result = 0;
	if (session_state_is_live(session))
		result = session->lobby_status_code;
	return result;
}

// @retail 0x59500
long network_session_manager_get_value49f8(void)
{
	long local_0 = 1;
    c_network_game_session *session = session_manager_session_a();
	if (session_state_is_live(session))
        local_0 = session_get_value49f8(session);
    return local_0;
}

// @retail 0x59530
void network_session_manager_set_value49f8(long value)
{
	c_network_game_session *session = session_manager_session_a();
	if (session_state_is_live(session) && network_session_local_is_leader(session))
		network_session_parameters_set_value49f8(session, 0);
}

static inline long session_get_value49ac(c_network_game_session *session)
{
	long result = NONE;
	if (session_state_is_live(session) && session->is_countdown_active)
		result = session->countdown_time;
	return result;
}

static inline long session_get_established_value49ac(c_network_game_session *session)
{
	long result = NONE;
	if (session_state_is_live(session))
		result = session_get_value49ac(session);
	return result;
}

// @retail 0x59590
long network_session_manager_get_value49ac(void)
{
	long result = NONE;
	if (g_session_lifecycle_state.state == 7)
		result = session_get_established_value49ac(g_session_lifecycle_state.state_start_match.owner->session_b);
	return result;
}

// @retail 0x595e0
void network_session_manager_request_mode_acknowledge(void)
{
	if (g_session_lifecycle_state.state == 6)
	{
		session_tracking_changed();
		network_session_request_mode_acknowledge(g_session_lifecycle_state.state_matchmaking.owner->session_a);
	}
}

PRIVATE __forceinline void network_session_manager_request_lobby(c_network_game_session *arg_0, bool *arg_1)
{
	if (network_session_parameters_set_mode(arg_0, 1))
		*arg_1 = true;
	else
		*arg_1 = *(volatile bool *)arg_1;
}

// @retail 0x59610
bool network_session_manager_set_mode(void)
{
	bool result = false;
	long local_0 = g_session_lifecycle_state.state;
	if (!local_0)
		goto local_1;
	if (local_0 == 1)
		goto local_2;
	{
		c_network_game_session *session = session_manager_session_a();
		if (!network_session_local_is_leader(session))
			goto local_1;
		network_session_manager_request_lobby(session, &result);
		goto local_1;
	}
local_2:
	result = true;
local_1:
	return result;
}

// @retail 0x596d0
bool network_session_manager_get_session(c_network_game_session **session)
{
	bool result = false;
	long state = 0;
	if (g_session_lifecycle_state.initialized)
		state = g_session_lifecycle_state.state;
	switch (state)
	{
	case 1:
	case 2:
	case 3:
	case 4:
	case 5:
		result = network_session_manager_get_party(session);
		break;
	case 6:
	{
		long index = network_session_interface_get_value_49c8();
		result = network_session_manager_get_party(session);
		if (index != NONE)
		{
			s_surface_description *variant = matchmaking_hopper_get(index);
			if (variant && !matchmaking_hopper_is_party_limited(variant))
			{
				c_network_game_session *other;
				if (network_session_manager_get_match(&other))
				{
					result = true;
					if (session)
						*session = other;
				}
			}
		}
		break;
	}
	case 7:
	case 8:
	case 9:
		result = network_session_manager_get_match(session);
		break;
	}
	return result;
}

// @retail 0x59780
bool network_session_manager_get_any_session(c_network_game_session **session)
{
	bool result = session_manager_get_session_b(session);
	if (!result)
		result = session_manager_get_session_a(session);
	return result;
}

// @retail 0x59840
bool network_session_manager_get_hosted_session(c_network_game_session **session)
{
	bool result = false;
	if (g_session_lifecycle_state.initialized)
	{
		c_network_game_session *current = session_manager_session_a();
		if (current->is_session_host() && current->network_type == 1)
		{
			if (session)
				*session = current;
			result = true;
		}
	}
	return result;
}

/* a value of the session's properties: a kind and the values it uses, each
   pinned to its range */
struct s_session_property_value
{
	long kind;
	long search_step;
	long maximum_search_step;
	long valid_result_count;
	long public_player_count;
	long remaining_gather_time;
	long remaining_start_time;
};

// @retail 0x599b0
void session_property_value_set_kind2(s_session_property_value *value, long value14)
{
	value->search_step = 0;
	value->maximum_search_step = 0;
	value->valid_result_count = 0;
	value->public_player_count = 0;
	value->remaining_gather_time = 0;
	value->remaining_start_time = 0;
	value->kind = 2;
	value->remaining_gather_time = PIN(value14, 0, 1023);
}

// @retail 0x599f0
void session_property_value_set_kind3(s_session_property_value *value, long value18)
{
	value->search_step = 0;
	value->maximum_search_step = 0;
	value->valid_result_count = 0;
	value->public_player_count = 0;
	value->remaining_gather_time = 0;
	value->remaining_start_time = 0;
	value->kind = 3;
	value->remaining_start_time = PIN(value18, 0, 1023);
}

// @retail 0x59a30
void session_property_value_set_kind1(s_session_property_value *value, long value04, long value08, long value0c, long value10)
{
	value->search_step = 0;
	value->maximum_search_step = 0;
	value->valid_result_count = 0;
	value->public_player_count = 0;
	value->remaining_gather_time = 0;
	value->remaining_start_time = 0;
	value->kind = 1;
	value->search_step = PIN(value04, 0, 15);
	value->maximum_search_step = PIN(value08, 0, 15);
	value->valid_result_count = PIN(value0c, 0, 63);
	value->public_player_count = PIN(value10, 0, 1023);
}

// @retail 0x59ab0
void session_property_value_set_kind4(s_session_property_value *value)
{
	value->search_step = 0;
	value->maximum_search_step = 0;
	value->valid_result_count = 0;
	value->public_player_count = 0;
	value->remaining_gather_time = 0;
	value->remaining_start_time = 0;
	value->kind = 4;
}

/* src/session_searches.cpp */
void session_searches_initialize(s_session_owner *owner, c_session_state_matchmaking *matchmaking);
void session_searches_dispose(void);

#define SESSION_OWNER ((s_session_owner *)&g_session_lifecycle_state.state)
#define SESSION_STATE(state) ((s_session_state_view *)&(state))

// @retail 0x58ee0
bool network_session_manager_initialize(long unknown40, long unknown44, void *unknown2c, c_network_game_session *session_a, c_network_game_session *session_c, c_network_game_session *session_b)
{
	g_session_lifecycle_state.client.session = session_b;
	g_session_lifecycle_state.client.requests = NULL;
	g_session_lifecycle_state.client.request_count = 0;
	g_session_lifecycle_state.client.mode = 1;
	session_b->listener = (c_network_session_listener *)&g_session_lifecycle_state.client;
	SESSION_OWNER->session_owner_initialize(unknown40, unknown44, unknown2c, session_a, session_c, session_b, &g_session_lifecycle_state.client);
	s_session_owner_view *owner = (s_session_owner_view *)SESSION_OWNER;
	session_state_initialize(SESSION_STATE(g_session_lifecycle_state.state_none), owner, 0, false, false);
	session_state_initialize(SESSION_STATE(g_session_lifecycle_state.state_pre_game), owner, 1, true, false);
	SESSION_STATE(g_session_lifecycle_state.state_pre_game)->match_search_controller = &g_session_lifecycle_state.state_matchmaking;
	session_state_initialize(SESSION_STATE(g_session_lifecycle_state.state_start_game), owner, 2, true, false);
	session_state_initialize(SESSION_STATE(g_session_lifecycle_state.state_in_game), owner, 3, true, false);
	session_state_initialize(SESSION_STATE(g_session_lifecycle_state.state_post_game), owner, 4, true, false);
	session_state_joining_initialize(&g_session_lifecycle_state.state_joining, SESSION_OWNER);
	g_session_lifecycle_state.state_matchmaking.session_state_matchmaking_initialize(SESSION_OWNER);
	session_state_initialize(SESSION_STATE(g_session_lifecycle_state.state_start_match), owner, 7, true, true);
	g_session_lifecycle_state.state_start_match.mode = 1;
	session_state_initialize(SESSION_STATE(g_session_lifecycle_state.state_in_match), owner, 8, true, true);
	g_session_lifecycle_state.state_in_match.time = 0;
	session_state_initialize(SESSION_STATE(g_session_lifecycle_state.state_post_match), owner, 9, true, true);
	session_searches_initialize(SESSION_OWNER, &g_session_lifecycle_state.state_matchmaking);
	g_session_lifecycle_state.initialized = true;
	return true;
}

// @retail 0x590b0
void network_session_manager_dispose(void)
{
	session_searches_dispose();
	session_state_dispose(SESSION_STATE(g_session_lifecycle_state.state_none));
	session_state_dispose(SESSION_STATE(g_session_lifecycle_state.state_pre_game));
	session_state_dispose(SESSION_STATE(g_session_lifecycle_state.state_start_game));
	session_state_dispose(SESSION_STATE(g_session_lifecycle_state.state_in_game));
	session_state_dispose(SESSION_STATE(g_session_lifecycle_state.state_post_game));
	g_session_lifecycle_state.state_joining.session_state_joining_clean_up();
	session_state_dispose(SESSION_STATE(g_session_lifecycle_state.state_joining));
	if (g_session_lifecycle_state.state_matchmaking.is_search_active)
		session_search_stop(&g_session_lifecycle_state.state_matchmaking.is_search_active);
	session_state_dispose(SESSION_STATE(g_session_lifecycle_state.state_matchmaking));
	session_state_dispose(SESSION_STATE(g_session_lifecycle_state.state_start_match));
	session_state_dispose(SESSION_STATE(g_session_lifecycle_state.state_in_match));
	session_state_dispose(SESSION_STATE(g_session_lifecycle_state.state_post_match));
	session_client_answer_all_requests(&g_session_lifecycle_state.client, 3);
	g_session_lifecycle_state.client.session->listener = NULL;
	g_session_lifecycle_state.client.session = NULL;
	g_session_lifecycle_state.initialized = false;
}

// @retail 0x59200
void network_session_manager_join(const void *target, long count, const void *entries, bool flag)
{
	session_tracking_changed();
	g_session_lifecycle_state.state_joining.session_state_joining_begin_by_id(flag, target, count, entries);
}

// @retail 0x59230
void network_session_manager_join_description(const s_session_description *description, long count, const void *entries)
{
	session_tracking_changed();
	g_session_lifecycle_state.state_joining.session_state_joining_begin_with_description(description, count, entries);
}

/* src/network_session_host_and_peers.cpp */
bool __stdcall network_session_host(c_network_game_session *session, long mode, long local, const XNKID *kid, const XNKEY *key, long count, const dword *identities, const long *values, const s_session_id *id, long timeout);

/* not decompiled yet */
void network_session_interface_update_session(c_network_game_session *session);

// @retail 0x59890 standard
bool __stdcall network_session_manager_host_session(long mode, const XNKID *kid, const XNKEY *key)
{
	long state = session_manager_session_a()->state;
	c_network_game_session *session = session_manager_session_a();
	bool result = false;
	if (!state)
	{
		s_session_id id;
		memset(&id, 0, sizeof(id));
		if (network_session_host(session_manager_session_a(), mode, 0, kid, key, 0, NULL, NULL, &id, 0))
		{
			result = true;
			network_session_interface_update_session(session);
		}
	}
	return result;
}

// @retail 0x591e0
bool network_session_manager_host_offline(void)
{
	return network_session_manager_host_session(0, NULL, NULL);
}

// @retail 0x591f0
bool network_session_manager_host_online(void)
{
	return network_session_manager_host_session(1, NULL, NULL);
}
