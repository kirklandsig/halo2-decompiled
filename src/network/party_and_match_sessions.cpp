// @flags /O2 /Ob1 /arch:SSE /Gr

/* The session manager (g_session_lifecycle_state) hosts, joins and leaves the party's session and the
   match session and tells the rest of the game which session it is in. It also reports matchmaking
   progress to the lobby. Start at network_session_manager_update, which runs the manager's current state
   and updates the two session listings. A listing advertises the party or the match to other machines. */

#include "matchmaking_progress.h"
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

/* The session parameters message has 4 bits per search step, 6 for the result count and 10 each
   for the public player count and remaining seconds. See network_session_messages.h. */
enum
{
	k_maximum_search_step = 15,
	k_maximum_valid_result_count = 63,
	k_maximum_public_player_count = 1023,
	k_maximum_progress_seconds = 1023
};

s_session_states g_session_lifecycle_state;

/* Returns the current matchmaking step during matchmaking and _matchmaking_step_starting in start-match.
   Other states give _matchmaking_step_none. Player count queries use this inline version
   of network_session_manager_matchmaking_step. */
static __forceinline long network_session_manager_get_step(void)
{
	long step = _matchmaking_step_none;
	switch (g_session_lifecycle_state.state)
	{
	case _session_manager_state_matchmaking:
		step = matchmaking_get_step(&g_session_lifecycle_state.state_matchmaking);
		break;
	case _session_manager_state_start_match:
		step = _matchmaking_step_starting;
		break;
	}
	return step;
}

// Gives the number of players in the match that matchmaking is filling and the playlist's limits on it.
// Returns true when matchmaking is running and the party can read these counts from a live match
// that it has not begun to leave. The party must be gathering players, preparing its match to start
// or waiting for the other host to start. Counts stop when the manager enters the start-match state.
// Opening a match also counts as the gathering step, but its player counts are not available yet.
// The match can already have the ID of its online round.
// The arguments are the addresses of three longs for the player count, maximum and minimum.
// Pass 0 for an unwanted count. The hopper, the matchmaking settings of a playlist, gives the two limits.
// Without a hopper, asking for the maximum writes the session capacity to both limits, so the caller must
// supply space for both. Asking for the minimum alone then leaves it unchanged.
// @retail 0x594a0
bool __stdcall network_session_manager_player_counts(long players, long maximum, long minimum)
{
	bool result = false;
	long status = g_session_lifecycle_state.state_matchmaking.status;
	if (status == _matchmaking_status_match_started)
		status = g_session_lifecycle_state.state_start_match.status;
	if (status == _matchmaking_status_running)
	{
		long step = network_session_manager_get_step();
		if (step == _matchmaking_step_gathering || step == _matchmaking_step_registering)
			result = matchmaking_get_player_counts(&g_session_lifecycle_state.state_matchmaking,
				(long *)players, (long *)maximum, (long *)minimum);
	}
	return result;
}

/* Leaving the online round's session prompts a request to end the round early. */
#include "online_round_state.h"
#include "value_limits.h"

/* Return true if the manager is initialized and the requested party or match session is in use.
   On success, store the session if the caller supplies an address. On failure, leave the output alone.
   The manager stores opaque pointers to c_network_game_session. A state of zero means unused.
   A session in use can still lack a roster. A live one has a roster and settings (SESSION_STATE_IS_LIVE).
   Other files call network_session_manager_get_party and network_session_manager_get_match instead. */
static inline bool session_manager_find_party(c_network_game_session **session)
{
	bool result = false;
	if (g_session_lifecycle_state.initialized)
	{
		c_network_game_session *party_session = (c_network_game_session *)g_session_lifecycle_state.party_session;
		if (party_session->state)
		{
			if (session)
			{
				*session = party_session;
			}
			result = true;
		}
	}
	return result;
}

static inline bool session_manager_find_match(c_network_game_session **session)
{
	bool result = false;
	if (g_session_lifecycle_state.initialized)
	{
		c_network_game_session *match_session = (c_network_game_session *)g_session_lifecycle_state.match_session;
		if (match_session->state)
		{
			if (session)
			{
				*session = match_session;
			}
			result = true;
		}
	}
	return result;
}

// Returns true if the party has a session and stores it if the caller supplies an address.
// @retail 0x59670
bool network_session_manager_get_party(c_network_game_session **session)
{
	return session_manager_find_party(session);
}

// Returns true if a match session is in use and stores it if the caller supplies an address.
// The session counts even while matchmaking is still joining it.
// @retail 0x596a0
bool network_session_manager_get_match(c_network_game_session **session)
{
	return session_manager_find_match(session);
}

/* Returns the live party's selected playlist index, or NONE without a live party or selection. */
long network_session_interface_get_hopper_index(void);

/* Requests an early end without statistics for any active online round.
   A round is a match this console registers with the online service.
   The console acts on the request while connected and the round is registered. */
static inline void online_round_end_early_without_statistics(void)
{
	if (ONLINE_ROUND->state)
	{
		ONLINE_ROUND->should_end_early = true;
		ONLINE_ROUND->should_skip_statistics = true;
	}
}

/* Return the manager's party or match session pointer without checking whether the session is in use. */
static inline c_network_game_session *session_manager_party(void)
{
	return (c_network_game_session *)g_session_lifecycle_state.party_session;
}

static inline c_network_game_session *session_manager_match(void)
{
	return (c_network_game_session *)g_session_lifecycle_state.match_session;
}

// Returns true only in the manager's joining state.
// @retail 0x59260
bool network_session_manager_is_joining(void)
{
	bool result = false;
	if (g_session_lifecycle_state.initialized && g_session_lifecycle_state.state == _session_manager_state_joining)
		result = true;
	return result;
}

/* Finds out whether this machine can lead a join. Without a session it can, and in a live session only the leader
   can. In any other state of the session the flag stays as the caller set it. */
PRIVATE __forceinline void network_session_can_lead_join(const c_network_game_session *session, bool *can_lead)
{
	long session_state = session->state;
	if (!session_state)
		*can_lead = true;
	else if (SESSION_STATE_IS_LIVE(session_state))
		*can_lead = session->local_member_index == session->leader_index;
}

// Asks the joining state to cancel a join under way, if this machine leads the party or has none.
// @retail 0x59280
void network_session_manager_request_join_cancellation(void)
{
	if (g_session_lifecycle_state.initialized &&
		g_session_lifecycle_state.state == _session_manager_state_joining &&
		!g_session_lifecycle_state.state_joining.join_result)
	{
		c_network_game_session *session = g_session_lifecycle_state.state_joining.owner->party_session;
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
	if (session_manager_find_party(&session))
	{
		if (!network_session_has_begun_leaving(session))
			result = true;
	}
	return result;
}

// Requests an early end without statistics for this session's online round.
// During a round the session must be in use and have a key. Otherwise network_session_get_id
// returns null, which the comparison does not check.
// @retail 0x598f0
void network_session_end_round_early(c_network_game_session *session)
{
	if (ONLINE_ROUND->state)
	{
		if (!memcmp(&ONLINE_ROUND->session_id, network_session_get_id(session), sizeof(s_session_id)))
			online_round_end_early_without_statistics();
	}
}

#include "session_listings.h"

// Updates the current state and the party and match listings. If the online round loses its session,
// the manager requests an early end and allows statistics.
// @retail 0x59940
void network_session_manager_update(void)
{
	if (g_session_lifecycle_state.initialized)
	{
		session_owner_update((s_session_owner_view *)&g_session_lifecycle_state.state);
		((c_session_listing *)&g_session_listings.match_listing)->c_session_listing::update();
		((c_session_listing *)&g_session_listings.party_listing)->c_session_listing::update();
		session_listing_store_id((c_session_listing *)&g_session_listings.party_listing);
		if (ONLINE_ROUND->state && !network_session_manager_find_session(
			(s_network_session_list *)g_session_lifecycle_state.session_list, &ONLINE_ROUND->session_id))
		{
			// The original tests the round's state a second time. Losing the session here still allows the round's
			// statistics.
			if (ONLINE_ROUND->state)
			{
				ONLINE_ROUND->should_end_early = true;
				ONLINE_ROUND->should_skip_statistics = false;
			}
		}
	}
}

// Closes the party session locally if close is true. Otherwise requests departure.
// @retail 0x59360
void network_session_manager_leave_party(bool close)
{
	c_network_game_session *session = session_manager_party();
	if (session->state)
	{
		network_session_end_round_early(session);
		if (close)
			network_session_close(session);
		else
			network_session_leave(session, false);
	}
}

// Closes the match session locally if close is true. Otherwise requests departure.
// @retail 0x593a0
void network_session_manager_leave_match(bool close)
{
	c_network_game_session *session = session_manager_match();
	if (session->state)
	{
		network_session_end_round_early(session);
		if (close)
			network_session_close(session);
		else
			network_session_leave(session, false);
	}
}

/* Closes both sessions and goes to the state without a session at once. A pending state change remains queued. */
// @retail 0x593e0
void network_session_manager_reset(void)
{
	c_network_game_session *match_session = session_manager_match();
	if (match_session->state)
	{
		network_session_end_round_early(match_session);
		network_session_close(match_session);
	}
	c_network_game_session *party_session = session_manager_party();
	if (party_session->state)
	{
		network_session_end_round_early(party_session);
		network_session_close(party_session);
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

// Returns whether the party's session is live and offline.
// @retail 0x59470
bool network_session_manager_party_is_offline(void)
{
	c_network_game_session *session = session_manager_party();
	if (session_state_is_live(session) && !session->network_type)
		return true;
	return false;
}

// Returns the current matchmaking status. Once matchmaking succeeds, it returns the start-match
// status even when the party goes straight to post-match.
// @retail 0x594f0
long network_session_manager_get_matchmaking_status(void)
{
	long status = g_session_lifecycle_state.state_matchmaking.status;
	if (status == _matchmaking_status_match_started)
		status = g_session_lifecycle_state.state_start_match.status;
	return status;
}

// Returns the session's lobby status or _matchmaking_status_none if the session is no longer live.
static inline long session_get_lobby_status_code(c_network_game_session *session)
{
	long result = _matchmaking_status_none;
	if (session_state_is_live(session))
		result = session->lobby_status_code;
	return result;
}

// Returns the live party's lobby status, or _matchmaking_status_inactive without a live party.
// The lobby status is the e_matchmaking_status that the party's host publishes to the members.
// network_session_manager_get_matchmaking_status gives this machine's own status instead.
// @retail 0x59500
long network_session_manager_get_lobby_status_code(void)
{
	long status_code = _matchmaking_status_inactive;
	c_network_game_session *session = session_manager_party();
	if (session_state_is_live(session))
		status_code = session_get_lobby_status_code(session);
	return status_code;
}

// Lets the party leader clear the lobby status or ask the host to clear it.
// @retail 0x59530
void network_session_manager_clear_lobby_status_code(long unused_value)
{
	c_network_game_session *session = session_manager_party();
	if (session_state_is_live(session) && network_session_local_is_leader(session))
		network_session_parameters_clear_lobby_status_code(session, 0);
}

// Returns the seconds left in a live session's countdown, or NONE when it has no active countdown.
static inline long session_get_countdown_seconds(c_network_game_session *session)
{
	long result = NONE;
	if (session_state_is_live(session) && session->is_countdown_active)
		result = session->countdown_time;
	return result;
}

// Returns the countdown of a live session or NONE. The repeated live test matches the original code.
static inline long session_get_established_countdown_seconds(c_network_game_session *session)
{
	long result = NONE;
	if (session_state_is_live(session))
		result = session_get_countdown_seconds(session);
	return result;
}

// Returns the seconds left in a live match's start-match countdown, or NONE otherwise.
// @retail 0x59590
long network_session_manager_get_countdown_seconds(void)
{
	long result = NONE;
	if (g_session_lifecycle_state.state == _session_manager_state_start_match)
		result = session_get_established_countdown_seconds(g_session_lifecycle_state.state_start_match.owner->match_session);
	return result;
}

// Asks the party to stop matchmaking. During matchmaking the manager first requests an early end
// to any online round without statistics, even if the party cannot accept the stop request.
// @retail 0x595e0
void network_session_manager_request_matchmaking_stop(void)
{
	if (g_session_lifecycle_state.state == _session_manager_state_matchmaking)
	{
		online_round_end_early_without_statistics();
		network_session_request_matchmaking_stop(g_session_lifecycle_state.state_matchmaking.owner->party_session);
	}
}

/* Requests lobby mode and sets the caller's flag if the caller leads a live session, even without a host channel.
   On failure, read and write back the unchanged flag to match the original's code. */
PRIVATE __forceinline void network_session_manager_request_lobby(c_network_game_session *session, bool *is_requested)
{
	if (network_session_parameters_set_mode(session, _network_session_mode_lobby))
		*is_requested = true;
	else
		*is_requested = *(volatile bool *)is_requested;
}

// Asks the party to go back to lobby mode if this machine leads the live party.
// Returns true if it asks, even without a channel to the host. In pre-game it asks for nothing and
// returns true. In the state without a session it asks for nothing and returns false.
// @retail 0x59610
bool network_session_manager_return_to_lobby(void)
{
	bool result = false;
	long manager_state = g_session_lifecycle_state.state;
	if (!manager_state)
		goto done;
	if (manager_state == _session_manager_state_pre_game)
		goto already_in_lobby;
	{
		c_network_game_session *session = session_manager_party();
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

// Returns true if the session the game currently uses exists and stores it if the caller supplies an address.
// The game uses the party's session through joining and the match session from start-match through post-match.
// During matchmaking it uses the party's session unless a match session exists and the selected hopper
// allows one party to fill the game.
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

// Returns true if either session is in use. Stores the match session if available, otherwise
// the party's session, if the caller supplies an address.
// @retail 0x59780
bool network_session_manager_get_any_session(c_network_game_session **session)
{
	bool result = session_manager_find_match(session);
	if (!result)
		result = session_manager_find_party(session);
	return result;
}

// Returns true if this machine hosts the party's session over System Link.
// On success, stores the session if the caller supplies an address.
// @retail 0x59840
bool network_session_manager_get_hosted_session(c_network_game_session **session)
{
	bool result = false;
	if (g_session_lifecycle_state.initialized)
	{
		c_network_game_session *current = session_manager_party();
		if (current->is_session_host() && current->network_type == _network_session_type_system_link)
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
void matchmaking_progress_set_gathering(s_matchmaking_progress *value, long remaining_gather_time)
{
	value->search_step = 0;
	value->maximum_search_step = 0;
	value->valid_result_count = 0;
	value->public_player_count = 0;
	value->remaining_gather_time = 0;
	value->remaining_start_time = 0;
	value->kind = _matchmaking_progress_gathering;
	value->remaining_gather_time = PIN(remaining_gather_time, 0, k_maximum_progress_seconds);
}

// Sets matchmaking progress to waiting to start with the remaining seconds clamped to its range.
// @retail 0x599f0
void matchmaking_progress_set_waiting_to_start(s_matchmaking_progress *value, long remaining_start_time)
{
	value->search_step = 0;
	value->maximum_search_step = 0;
	value->valid_result_count = 0;
	value->public_player_count = 0;
	value->remaining_gather_time = 0;
	value->remaining_start_time = 0;
	value->kind = _matchmaking_progress_waiting_to_start;
	value->remaining_start_time = PIN(remaining_start_time, 0, k_maximum_progress_seconds);
}

// Sets matchmaking progress to searching with clamped search steps, result count and player count.
// @retail 0x59a30
void matchmaking_progress_set_searching(s_matchmaking_progress *value, long search_step, long maximum_search_step,
	long valid_result_count, long public_player_count)
{
	value->search_step = 0;
	value->maximum_search_step = 0;
	value->valid_result_count = 0;
	value->public_player_count = 0;
	value->remaining_gather_time = 0;
	value->remaining_start_time = 0;
	value->kind = _matchmaking_progress_searching;
	value->search_step = PIN(search_step, 0, k_maximum_search_step);
	value->maximum_search_step = PIN(maximum_search_step, 0, k_maximum_search_step);
	value->valid_result_count = PIN(valid_result_count, 0, k_maximum_valid_result_count);
	value->public_player_count = PIN(public_player_count, 0, k_maximum_public_player_count);
}

// Sets matchmaking progress to waiting for members to be ready and clears all counts and timers.
// @retail 0x59ab0
void matchmaking_progress_set_waiting_for_members(s_matchmaking_progress *value)
{
	value->search_step = 0;
	value->maximum_search_step = 0;
	value->valid_result_count = 0;
	value->public_player_count = 0;
	value->remaining_gather_time = 0;
	value->remaining_start_time = 0;
	value->kind = _matchmaking_progress_waiting_for_members;
}

/* The owner begins at the manager's state field, just past the initialization flag and padding. */
#define SESSION_OWNER ((s_session_owner *)&g_session_lifecycle_state.state)
#define SESSION_STATE(state) ((s_session_state_view *)&(state))

// Sets up the session manager and always returns true.
// The client answers requests to join the match. The owner is the part of the manager its ten states use.
// The listings that advertise the party and match start inactive.
// Only the states of a match keep the match session open when they begin.
// @retail 0x58ee0
bool network_session_manager_initialize(long out_of_band_sender, long observer, void *session_list,
	c_network_game_session *party_session, c_network_game_session *joining_session, c_network_game_session *match_session)
{
	g_session_lifecycle_state.client.session = match_session;
	g_session_lifecycle_state.client.requests = NULL;
	g_session_lifecycle_state.client.request_count = 0;
	g_session_lifecycle_state.client.mode = _session_client_mode_refuse;
	match_session->listener = (c_network_session_listener *)&g_session_lifecycle_state.client;
	SESSION_OWNER->session_owner_initialize(out_of_band_sender, observer, session_list, party_session, joining_session,
		match_session, &g_session_lifecycle_state.client);
	s_session_owner_view *owner = (s_session_owner_view *)SESSION_OWNER;

	// The last two arguments say whether to exit on party loss and whether to keep the match session on entry.
	session_state_initialize(SESSION_STATE(g_session_lifecycle_state.state_none), owner,
		_session_manager_state_none, false, false);
	session_state_initialize(SESSION_STATE(g_session_lifecycle_state.state_pre_game), owner,
		_session_manager_state_pre_game, true, false);
	g_session_lifecycle_state.state_pre_game.matchmaking = &g_session_lifecycle_state.state_matchmaking;
	session_state_initialize(SESSION_STATE(g_session_lifecycle_state.state_start_game), owner,
		_session_manager_state_start_game, true, false);
	session_state_initialize(SESSION_STATE(g_session_lifecycle_state.state_in_game), owner,
		_session_manager_state_in_game, true, false);
	session_state_initialize(SESSION_STATE(g_session_lifecycle_state.state_post_game), owner,
		_session_manager_state_post_game, true, false);

	session_state_joining_initialize(&g_session_lifecycle_state.state_joining, SESSION_OWNER);
	g_session_lifecycle_state.state_matchmaking.session_state_matchmaking_initialize(SESSION_OWNER);

	session_state_initialize(SESSION_STATE(g_session_lifecycle_state.state_start_match), owner,
		_session_manager_state_start_match, true, true);
	g_session_lifecycle_state.state_start_match.status = _matchmaking_status_inactive;
	session_state_initialize(SESSION_STATE(g_session_lifecycle_state.state_in_match), owner,
		_session_manager_state_in_match, true, true);
	g_session_lifecycle_state.state_in_match.leave_time = 0;
	session_state_initialize(SESSION_STATE(g_session_lifecycle_state.state_post_match), owner,
		_session_manager_state_post_match, true, true);

	session_listings_initialize(SESSION_OWNER, &g_session_lifecycle_state.state_matchmaking);
	g_session_lifecycle_state.initialized = true;
	return true;
}

// Shuts down the session manager and refuses pending joins.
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
	session_client_answer_all_requests(&g_session_lifecycle_state.client, _join_refusal_unavailable);
	g_session_lifecycle_state.client.session->listener = NULL;
	g_session_lifecycle_state.client.session = NULL;
	g_session_lifecycle_state.initialized = false;
}

// Requests a join using the session ID in target, an XONLINE_FRIEND. users holds the account IDs (XUIDs)
// of user_count local players. can_join_private allows private slots in a private session.
// The manager first requests an early end without statistics for any online round, even if the join fails.
// @retail 0x59200
void network_session_manager_join(const void *target, long user_count, const void *users, bool can_join_private)
{
	online_round_end_early_without_statistics();
	g_session_lifecycle_state.state_joining.session_state_joining_begin_by_id(can_join_private, target, user_count, users);
}

// Requests a join using a search result's session description. The manager handles local users
// and any online round as in network_session_manager_join.
// @retail 0x59230
void network_session_manager_join_description(const s_session_description *description, long user_count, const void *users)
{
	online_round_end_early_without_statistics();
	g_session_lifecycle_state.state_joining.session_state_joining_begin_with_description(description, user_count, users);
}

// Returns true if this machine successfully hosts a new party session of the given e_network_session_type.
// An existing party session prevents the attempt. Networked sessions reuse the supplied ID and key
// when both are present and create new ones otherwise.
// @retail 0x59890 standard
bool __stdcall network_session_manager_host_session(long network_type, const XNKID *session_id, const XNKEY *key)
{
	long state = session_manager_party()->state;
	c_network_game_session *session = session_manager_party();
	bool result = false;
	if (!state)
	{
		// Host without requesting local addresses or reserving places for players.
		// The new party's first member has a zero matchmaking party ID, as in ordinary joins.
		s_session_id party_session_id;
		memset(&party_session_id, 0, sizeof(party_session_id));
		if (network_session_host(session_manager_party(), network_type, 0, session_id, key, 0, NULL, NULL,
			&party_session_id, 0))
		{
			result = true;
			network_session_interface_update_session(session);
		}
	}
	return result;
}

// Returns true if this console successfully hosts a new party session for itself alone.
// @retail 0x591e0
bool network_session_manager_host_offline(void)
{
	return network_session_manager_host_session(_network_session_type_offline, NULL, NULL);
}

// Returns true if this console successfully hosts a new party session over System Link, the local network.
// @retail 0x591f0
bool network_session_manager_host_system_link(void)
{
	return network_session_manager_host_session(_network_session_type_system_link, NULL, NULL);
}

// Returns true if the session selected by the manager's state is in use.
// On success, stores it in out unless out is null.
// The party's session applies through matchmaking and the match session from start-match through post-match.
// Unlike network_session_manager_get_session, this function never prefers the match during matchmaking.
// The output keeps the manager's opaque pointer type. Only the state test needs the game session record.
// @retail 0x597d0
bool network_session_manager_get_active(s_network_session_state_view **out)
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
	case _session_manager_state_matchmaking:
		result = false;
		if (g_session_lifecycle_state.initialized)
		{
			s_network_session_state_view *session = g_session_lifecycle_state.party_session;
			if (((c_network_game_session *)session)->state)
			{
				if (out)
					*out = session;
				result = true;
			}
		}
		break;
	case _session_manager_state_start_match:
	case _session_manager_state_in_match:
	case _session_manager_state_post_match:
		result = false;
		if (g_session_lifecycle_state.initialized)
		{
			s_network_session_state_view *session = g_session_lifecycle_state.match_session;
			if (((c_network_game_session *)session)->state)
			{
				if (out)
					*out = session;
				result = true;
			}
		}
		break;
	}
	return result;
}
