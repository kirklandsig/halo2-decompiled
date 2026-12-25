// @flags /O2 /Ob1 /arch:SSE /Gr

/* The session manager (g_session_lifecycle_state): it hosts, joins and leaves the party's session (session_a)
   and the match session (session_b) and tells the rest of the game which session it is in. The states are
   listed at s_session_states (include/party_and_match_sessions.h). */

#include "session_property_value.h"
#include "base_definitions.h"
#include <xtl.h>
#include <string.h>
#include "globals.h"
#include "network_session_records.h"
#include "session_states.h"
#include "party_and_match_sessions.h"
#include "network_session_manager_state.h"
#include "matchmaking_hopper.h"
#include "matchmaking_hopper_list.h"
#include "network_session_host_and_peers.h"
#include "session_state_machine.h"
#include "online_session_and_ratings.h"
#include "session_message_dispatch.h"
#include "network_session_leave_query.h"
#include "session_local_users.h"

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

enum e_matchmaking_stage
{
	_matchmaking_stage_none = 0,
	_matchmaking_stage_searching = 1,
	_matchmaking_stage_gathering = 2,
	_matchmaking_stage_joining = 3,
	_matchmaking_stage_starting_match = 5
};

enum e_matchmaking_status
{
	_matchmaking_status_none = 0,
	_matchmaking_status_succeeded = 2,
	_matchmaking_status_in_progress = 3
};

/* Live session states run from 3 (established peer) through 8 (host transition). */
enum e_session_link_state
{
	_session_link_state_leaving_join = 2,
	_session_link_state_host_transition = 8
};

enum e_session_play_mode
{
	_session_play_mode_lobby = 1
};

enum e_session_network_type
{
	_session_network_type_offline = 0,
	_session_network_type_system_link = 1,
	_session_network_type_online = 2
};

enum e_matchmaking_progress_kind
{
	_matchmaking_progress_searching = 1,
	_matchmaking_progress_gathering = 2,
	_matchmaking_progress_waiting_to_start = 3,
	_matchmaking_progress_waiting_for_members = 4
};

enum
{
	k_maximum_search_step = 15,
	k_maximum_valid_result_count = 63,
	k_maximum_public_player_count = 1023,
	k_maximum_progress_seconds = 1023
};

enum e_session_client_mode
{
	_session_client_mode_rejecting = 1
};

enum e_session_join_refusal
{
	_session_join_refusal_host_unavailable = 3
};

s_session_states g_session_lifecycle_state;

/* Returns the matchmaking stage, starting-match while a match starts, or none outside matchmaking.
   network_session_manager_matchmaking_stage gives the same stage to the menus. */
static __forceinline long network_session_manager_get_state(void)
{
	long stage = _matchmaking_stage_none;
	switch (g_session_lifecycle_state.state)
	{
	case _session_manager_state_matchmaking:
		stage = matchmaking_get_stage(&g_session_lifecycle_state.state_matchmaking);
		break;
	case _session_manager_state_start_match:
		stage = _matchmaking_stage_starting_match;
		break;
	}
	return stage;
}

// Gets the current, maximum and minimum player counts in the match session through pointer addresses.
// Only active matchmaking while gathering players or at stage 4 (with a round ID) can report counts.
// Without a hopper, callers requesting the maximum must also supply space for the minimum.
// @retail 0x594a0
bool __stdcall network_session_manager_player_counts(long players_out, long maximum_out, long minimum_out)
{
	bool result = false;
	long mode = g_session_lifecycle_state.state_matchmaking.mode;
	if (mode == _matchmaking_status_succeeded)
		mode = g_session_lifecycle_state.state_start_match.mode;
	if (mode == _matchmaking_status_in_progress)
	{
		long stage = network_session_manager_get_state();
		if (stage == _matchmaking_stage_gathering || stage == 4)
			result = matchmaking_get_player_counts(&g_session_lifecycle_state.state_matchmaking, (long *)players_out, (long *)maximum_out, (long *)minimum_out);
	}
	return result;
}

/* The online round belongs to one session. When that session is left, the round has to end early. */
#include "online_round_state.h"

/* The party's session and the match session, if they exist. Other files call
   network_session_manager_get_party and network_session_manager_get_match instead. */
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

long network_session_interface_get_hopper_index(void);

#define PIN(value, lower, upper) ((value) < (lower) ? (lower) : ((value) > (upper) ? (upper) : (value)))

/* makes the online round, if there is one, end early and without statistics */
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
	if (g_session_lifecycle_state.initialized && g_session_lifecycle_state.state == _session_manager_state_joining)
		result = true;
	return result;
}

/* With no session, this machine can lead the join. In a live session, only the leader can do so.
   Other states leave can_lead unchanged. */
PRIVATE __forceinline void network_session_can_lead_join(const c_network_game_session *session, bool *can_lead)
{
	long session_state = session->state;
	if (!session_state)
		*can_lead = true;
	else if (session_state > _session_link_state_leaving_join && session_state <= _session_link_state_host_transition)
		*can_lead = session->local_member_index == session->leader_index;
}

// Asks the joining state to cancel a join under way, if this machine leads the party or has none.
// @retail 0x59280
void network_session_manager_check_joining_leader(void)
{
	if (g_session_lifecycle_state.initialized && g_session_lifecycle_state.state == _session_manager_state_joining && !g_session_lifecycle_state.state_joining.join_result)
	{
		c_network_game_session *session = g_session_lifecycle_state.state_joining.owner->session_a;
		bool can_lead = false;
		network_session_can_lead_join(session, &can_lead);
		if (can_lead)
			g_session_lifecycle_state.state_joining.is_cancel_requested = true;
	}
}

// Returns whether there is a party session that this machine has not begun to leave.
// @retail 0x59330
bool network_session_manager_has_active_party(void)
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

// Makes the online round end early if it belongs to this session, which is about to be left.
// @retail 0x598f0
void network_session_check_tracking(c_network_game_session *session)
{
	if (((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->state)
	{
		if (!memcmp(&((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->session_id, network_session_get_id(session), sizeof(s_session_id)))
			session_tracking_changed();
	}
}

#include "session_listings.h"

// Updates the current state and the two listings. Makes the online round end early, but with statistics, once
// its session is gone. The round's state is tested twice to match the original's code.
// @retail 0x59940
void network_session_manager_update(void)
{
	if (g_session_lifecycle_state.initialized)
	{
		session_owner_update((s_session_owner_view *)&g_session_lifecycle_state.state);
		((c_session_listing *)&g_session_listings.match_listing)->c_session_listing::update();
		((c_session_listing *)&g_session_listings.party_listing)->c_session_listing::update();
		session_listing_store_id((c_session_listing *)&g_session_listings.party_listing);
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

// Leaves the party's session. With close it ends at once, without it the session is left in the regular way.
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

// Leaves the match session. With close it ends at once, without it the session is left in the regular way.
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

/* Closes both sessions and goes to the state without a session at once, not with the next update. */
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
		c_session_state *next = g_session_lifecycle_state.states[_session_manager_state_none];
		previous->leave((long)next);
		g_session_lifecycle_state.state = _session_manager_state_none;
		next->enter((long)previous, 0, 0);
	}
	g_session_lifecycle_state.is_changing_state = false;
}

// Returns whether the party's session is live and offline (network type 0).
// @retail 0x59470
bool network_session_manager_party_is_offline(void)
{
	c_network_game_session *session = session_manager_session_a();
	if (session_state_is_live(session) && !session->network_type)
		return true;
	return false;
}

// After matchmaking requests start-match or post-match, mode 2 redirects the lookup to start-match.
// @retail 0x594f0
long network_session_manager_get_match_mode(void)
{
	long mode = g_session_lifecycle_state.state_matchmaking.mode;
	if (mode == _matchmaking_status_succeeded)
		mode = g_session_lifecycle_state.state_start_match.mode;
	return mode;
}

static inline long session_get_lobby_status_code(c_network_game_session *session)
{
	long result = _matchmaking_status_none;
	if (session_state_is_live(session))
		result = session->lobby_status_code;
	return result;
}

// Returns the status that the party's session reports to the lobby, or 1 when there is no live session.
// @retail 0x59500
long network_session_manager_get_lobby_status_code(void)
{
	long status_code = 1;
	c_network_game_session *session = session_manager_session_a();
	if (session_state_is_live(session))
		status_code = session_get_lobby_status_code(session);
	return status_code;
}

// Clears the status that the party's session reports, if this machine leads the party. The parameter is not used.
// @retail 0x59530
void network_session_manager_clear_lobby_status_code(long unused)
{
	c_network_game_session *session = session_manager_session_a();
	if (session_state_is_live(session) && network_session_local_is_leader(session))
		network_session_parameters_clear_lobby_status_code(session, 0);
}

static inline long session_get_countdown_seconds(c_network_game_session *session)
{
	long result = NONE;
	if (session_state_is_live(session) && session->is_countdown_active)
		result = session->countdown_time;
	return result;
}

static inline long session_get_established_countdown_seconds(c_network_game_session *session)
{
	long result = NONE;
	if (session_state_is_live(session))
		result = session_get_countdown_seconds(session);
	return result;
}

// Returns the seconds left before the match starts, or NONE when no countdown runs.
// @retail 0x59590
long network_session_manager_get_countdown_seconds(void)
{
	long result = NONE;
	if (g_session_lifecycle_state.state == _session_manager_state_start_match)
		result = session_get_established_countdown_seconds(g_session_lifecycle_state.state_start_match.owner->session_b);
	return result;
}

// Asks the party's session to stop matchmaking, which also ends the online round early.
// @retail 0x595e0
void network_session_manager_request_matchmaking_stop(void)
{
	if (g_session_lifecycle_state.state == _session_manager_state_matchmaking)
	{
		session_tracking_changed();
		network_session_request_matchmaking_stop(g_session_lifecycle_state.state_matchmaking.owner->session_a);
	}
}

/* the volatile read matches the original's code */
PRIVATE __forceinline void network_session_manager_request_lobby(c_network_game_session *session, bool *is_requested)
{
	if (network_session_parameters_set_mode(session, _session_play_mode_lobby))
		*is_requested = true;
	else
		*is_requested = *(volatile bool *)is_requested;
}

// Returns true for anyone already in the pre-game lobby. Otherwise only the leader of a live party
// can request lobby mode, and the request can succeed before the host applies it.
// @retail 0x59610
bool network_session_manager_set_mode(void)
{
	bool result = false;
	long manager_state = g_session_lifecycle_state.state;
	if (!manager_state)
		goto done;
	if (manager_state == _session_manager_state_pre_game)
		goto already_in_lobby;
	{
		c_network_game_session *session = session_manager_session_a();
		if (!network_session_local_is_leader(session))
			goto done;
		network_session_manager_request_lobby(session, &result);
		goto done;
	}
already_in_lobby:
	result = true;
done:
	return result;
}

// Uses the party through joining and the match from start-match through post-match. During matchmaking
// the match takes precedence only if it exists and the selected hopper is valid and does not limit
// the party.
// @retail 0x596d0
bool network_session_manager_get_session(c_network_game_session **session)
{
	bool result = false;
	long state = _session_manager_state_none;
	if (g_session_lifecycle_state.initialized)
		state = g_session_lifecycle_state.state;
	switch (state)
	{
	case _session_manager_state_pre_game:
	case _session_manager_state_start_game:
	case _session_manager_state_in_game:
	case _session_manager_state_post_game:
	case _session_manager_state_joining:
		result = network_session_manager_get_party(session);
		break;
	case _session_manager_state_matchmaking:
	{
		long hopper_index = network_session_interface_get_hopper_index();
		result = network_session_manager_get_party(session);
		if (hopper_index != NONE)
		{
			s_matchmaking_hopper *hopper = matchmaking_hopper_get(hopper_index);
			if (hopper && !matchmaking_hopper_is_party_limited(hopper))
			{
				c_network_game_session *match_session;
				if (network_session_manager_get_match(&match_session))
				{
					result = true;
					if (session)
						*session = match_session;
				}
			}
		}
		break;
	}
	case _session_manager_state_start_match:
	case _session_manager_state_in_match:
	case _session_manager_state_post_match:
		result = network_session_manager_get_match(session);
		break;
	}
	return result;
}

// Gets the match session or, if there is none, the party's.
// @retail 0x59780
bool network_session_manager_get_any_session(c_network_game_session **session)
{
	bool result = session_manager_get_session_b(session);
	if (!result)
		result = session_manager_get_session_a(session);
	return result;
}

// Gets the party's session if this machine hosts it over System Link.
// @retail 0x59840
bool network_session_manager_get_hosted_session(c_network_game_session **session)
{
	bool result = false;
	if (g_session_lifecycle_state.initialized)
	{
		c_network_game_session *current = session_manager_session_a();
		if (current->is_session_host() && current->network_type == _session_network_type_system_link)
		{
			if (session)
				*session = current;
			result = true;
		}
	}
	return result;
}

// Sets matchmaking progress to gathering players with the remaining seconds clamped to its range.
// @retail 0x599b0
void session_property_value_set_kind2(s_session_property_value *value, long value14)
{
	value->search_step = 0;
	value->maximum_search_step = 0;
	value->valid_result_count = 0;
	value->public_player_count = 0;
	value->remaining_gather_time = 0;
	value->remaining_start_time = 0;
	value->kind = _matchmaking_progress_gathering;
	value->remaining_gather_time = PIN(value14, 0, k_maximum_progress_seconds);
}

// Sets matchmaking progress to waiting to start with the remaining seconds clamped to its range.
// @retail 0x599f0
void session_property_value_set_kind3(s_session_property_value *value, long value18)
{
	value->search_step = 0;
	value->maximum_search_step = 0;
	value->valid_result_count = 0;
	value->public_player_count = 0;
	value->remaining_gather_time = 0;
	value->remaining_start_time = 0;
	value->kind = _matchmaking_progress_waiting_to_start;
	value->remaining_start_time = PIN(value18, 0, k_maximum_progress_seconds);
}

// Sets matchmaking progress to searching with clamped search steps, result count and player count.
// @retail 0x59a30
void session_property_value_set_kind1(s_session_property_value *value, long value04, long value08, long value0c, long value10)
{
	value->search_step = 0;
	value->maximum_search_step = 0;
	value->valid_result_count = 0;
	value->public_player_count = 0;
	value->remaining_gather_time = 0;
	value->remaining_start_time = 0;
	value->kind = _matchmaking_progress_searching;
	value->search_step = PIN(value04, 0, k_maximum_search_step);
	value->maximum_search_step = PIN(value08, 0, k_maximum_search_step);
	value->valid_result_count = PIN(value0c, 0, k_maximum_valid_result_count);
	value->public_player_count = PIN(value10, 0, k_maximum_public_player_count);
}

// Sets matchmaking progress to waiting for members to be ready and clears all counts and timers.
// @retail 0x59ab0
void session_property_value_set_kind4(s_session_property_value *value)
{
	value->search_step = 0;
	value->maximum_search_step = 0;
	value->valid_result_count = 0;
	value->public_player_count = 0;
	value->remaining_gather_time = 0;
	value->remaining_start_time = 0;
	value->kind = _matchmaking_progress_waiting_for_members;
}

#define SESSION_OWNER ((s_session_owner *)&g_session_lifecycle_state.state)
#define SESSION_STATE(state) ((s_session_state_view *)&(state))

// Sets up the client, the owner, the ten states and the session listings.
// @retail 0x58ee0
bool network_session_manager_initialize(long out_of_band_sender, long channel_monitor, void *session_list, c_network_game_session *session_a, c_network_game_session *session_c, c_network_game_session *session_b)
{
	g_session_lifecycle_state.client.session = session_b;
	g_session_lifecycle_state.client.requests = NULL;
	g_session_lifecycle_state.client.request_count = 0;
	g_session_lifecycle_state.client.mode = _session_client_mode_rejecting;
	session_b->listener = (c_network_session_listener *)&g_session_lifecycle_state.client;
	SESSION_OWNER->session_owner_initialize(out_of_band_sender, channel_monitor, session_list, session_a, session_c, session_b, &g_session_lifecycle_state.client);
	s_session_owner_view *owner = (s_session_owner_view *)SESSION_OWNER;
	session_state_initialize(SESSION_STATE(g_session_lifecycle_state.state_none), owner, _session_manager_state_none, false, false);
	session_state_initialize(SESSION_STATE(g_session_lifecycle_state.state_pre_game), owner, _session_manager_state_pre_game, true, false);
	SESSION_STATE(g_session_lifecycle_state.state_pre_game)->match_search_controller = &g_session_lifecycle_state.state_matchmaking;
	session_state_initialize(SESSION_STATE(g_session_lifecycle_state.state_start_game), owner, _session_manager_state_start_game, true, false);
	session_state_initialize(SESSION_STATE(g_session_lifecycle_state.state_in_game), owner, _session_manager_state_in_game, true, false);
	session_state_initialize(SESSION_STATE(g_session_lifecycle_state.state_post_game), owner, _session_manager_state_post_game, true, false);
	session_state_joining_initialize(&g_session_lifecycle_state.state_joining, SESSION_OWNER);
	g_session_lifecycle_state.state_matchmaking.session_state_matchmaking_initialize(SESSION_OWNER);
	session_state_initialize(SESSION_STATE(g_session_lifecycle_state.state_start_match), owner, _session_manager_state_start_match, true, true);
	g_session_lifecycle_state.state_start_match.mode = 1;
	session_state_initialize(SESSION_STATE(g_session_lifecycle_state.state_in_match), owner, _session_manager_state_in_match, true, true);
	g_session_lifecycle_state.state_in_match.time = 0;
	session_state_initialize(SESSION_STATE(g_session_lifecycle_state.state_post_match), owner, _session_manager_state_post_match, true, true);
	session_listings_initialize(SESSION_OWNER, &g_session_lifecycle_state.state_matchmaking);
	g_session_lifecycle_state.initialized = true;
	return true;
}

// Takes down all that network_session_manager_initialize set up and answers the join requests that still
// wait.
// @retail 0x590b0
void network_session_manager_dispose(void)
{
	session_listings_dispose();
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
	session_client_answer_all_requests(&g_session_lifecycle_state.client, _session_join_refusal_host_unavailable);
	g_session_lifecycle_state.client.session->listener = NULL;
	g_session_lifecycle_state.client.session = NULL;
	g_session_lifecycle_state.initialized = false;
}

// Starts to join a session by its target, with the given users. An online round ends early.
// @retail 0x59200
void network_session_manager_join(const void *target, long user_count, const void *users, bool can_join_private)
{
	session_tracking_changed();
	g_session_lifecycle_state.state_joining.session_state_joining_begin_by_id(can_join_private, target, user_count, users);
}

// Starts to join a session that a search found, with the given users. An online round ends early.
// @retail 0x59230
void network_session_manager_join_description(const s_session_description *description, long user_count, const void *users)
{
	session_tracking_changed();
	g_session_lifecycle_state.state_joining.session_state_joining_begin_with_description(description, user_count, users);
}

/* src/network_session_host_and_peers.cpp */
bool __stdcall network_session_host(c_network_game_session *session, long mode, long local, const XNKID *kid, const XNKEY *key, long count, const dword *identities, const long *values, const s_session_id *id, long timeout);

// Hosts a new party session if there is none. Mode 0 is offline, 1 is System Link and 2 is online.
// Networked sessions reuse the supplied ID and key when both are present and create new ones otherwise.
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
	return network_session_manager_host_session(_session_network_type_offline, NULL, NULL);
}

// @retail 0x591f0
bool network_session_manager_host_system_link(void)
{
	return network_session_manager_host_session(_session_network_type_system_link, NULL, NULL);
}
