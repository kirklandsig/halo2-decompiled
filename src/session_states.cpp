// @flags /O2 /Gr
/* The session manager takes a party from the lobby through a game or a match and back.
   The owner (s_session_owner) runs it. session_owner_update in session_state_machine.cpp is the place to begin: it
   handles the queued requests to join the match, then runs the current state. It runs another update when a state
   returns true or requests a change of state.
   Each state (e_session_manager_state) follows the play modes of the party's session and of the match
   (e_network_session_mode), which their hosts set for all machines. c_session_state_pre_game::update shows how a mode
   selects the next state. The steps of matchmaking are called from session_state_matchmaking.cpp, and many of them
   stand here. c_session_client checks requests from other parties to join the match and queues them.
   game_variant_get_simulation_kind at the end selects how the machines share play for each game type.
   Only start-match, in-match and post-match have skip_cleanup set so they can keep the match open. */

#include "transport_and_bandwidth.h"
#include "base_definitions.h"
#include "globals.h"
#include "session_states.h"
#include "party_and_match_sessions.h"
#include "network_configuration_records.h"
#include <xtl.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>

#include "transport_random.h"
#include "network_session_host_and_peers.h"
#include "matchmaking_hopper.h"
#include "network_session_membership.h"
#include "network_session_leave_query.h"
#include "simulation_world_and_updates.h"
#include "game_loop_status.h"
#include "game_loop.h"
#include "game_variant_validation.h"
#include "online_session_and_ratings.h"
#include "network_session_codecs.h"
#include "matchmaking_hopper_list.h"
#include "online_session_search.h"
#include "level_catalog.h"
#include "network_session_leader_query.h"
#include "online_tasks.h"
#include "session_channel_observer.h"
#include "session_local_users.h"
#include "network_session_client.h"
#include "online_round_state.h"
#include "layout_checks.h"
#include "network_session_state_queries.h"

/* Times of the session manager, in milliseconds. */
enum
{
	k_milliseconds_per_second = 1000,
	k_ratings_wait_time = 5000,            /* for the players' ratings, before matchmaking gives up */
	k_match_countdown_time = 10000         /* from the settled roster to the start of the match */
};

// The ten functions below give the names of the states. Nothing in the game calls them.
// @retail 0x58dd0
const char *c_session_state_none::describe_session_state()
{
	return "none";
}

// @retail 0x58de0
const char *c_session_state_pre_game::describe_session_state()
{
	return "pre-game";
}

// @retail 0x58df0
const char *c_session_state_start_match::describe_session_state()
{
	return "start-match";
}

// @retail 0x58e00
const char *c_session_state_start_game::describe_session_state()
{
	return "start-game";
}

// @retail 0x58e10
const char *c_session_state_in_match::describe_session_state()
{
	return "in-match";
}

// @retail 0x58e20
const char *c_session_state_in_game::describe_session_state()
{
	return "in-game";
}

// @retail 0x58e30
const char *c_session_state_post_game::describe_session_state()
{
	return "post-game";
}

// @retail 0x58e40
const char *c_session_state_joining::describe_session_state()
{
	return "joining";
}

// @retail 0x58e50
const char *c_session_state_matchmaking::describe_session_state()
{
	return "matchmaking";
}

// @retail 0x58e60
const char *c_session_state_post_match::describe_session_state()
{
	return "post-match";
}

// Leaves any remaining match when the manager enters a state that does not keep it.
// The none, post-game and post-match states share this step, and only post-match keeps the match open.
// @retail 0x6e1b0
void c_session_state::enter(long previous_state, long data_size, long data)
{
	if (!skip_cleanup)
	{
		c_network_game_session *match = owner->match_session;
		if (match->state != _network_session_state_none && !network_session_has_begun_leaving(match))
		{
			network_session_leave(match, false);
		}
	}
}

// Requests pre-game when a party forms and always returns false.
// Without a party it leaves any remaining match. The pending request makes the owner enter
// pre-game in the same update even though this function returns false.
// @retail 0x6e130
bool c_session_state_none::update()
{
	s_session_owner *session_owner = owner;
	c_network_game_session *session = session_owner->party_session;
	if (session->state != _network_session_state_none && !network_session_has_begun_leaving(session))
	{
		session_owner->data_size = 0;
		session_owner->state_change_pending = true;
		session_owner->requested_state = _session_manager_state_pre_game;
		long *data = session_owner->transition_data;
		*data = 0;
		// Never true here. The original writes session_owner_request_state out with a size of zero.
		if (session_owner->data_size > 0)
		{
			memcpy(data, 0, session_owner->data_size);
		}
	}
	else
	{
		session = session_owner->match_session;
		if (session->state != _network_session_state_none && !network_session_has_begun_leaving(session))
		{
			network_session_leave(session, false);
			return false;
		}
	}
	return false;
}

// Follows the party's mode and returns true only when this machine starts leaving an unused match.
// In the lobby the party leader advances the countdown and the host acts when it expires.
// Other modes can make the manager leave pre-game. To follow a game that is starting,
// this machine needs the map ready or already running.
// @retail 0x6e1e0
bool c_session_state_pre_game::update()
{
	s_session_owner *session_owner = owner;
	c_network_game_session *party = session_owner->party_session;
	bool result = leave_ended_sessions();
	if (!result && !session_owner->state_change_pending)
	{
		switch (party->session_mode)
		{
		case _network_session_mode_none:
			// A joining machine waits for the party's mode.
			if (party->state != _network_session_state_joining)
			{
				session_owner_request_state(session_owner, _session_manager_state_none, 0, 0);
			}
			break;
		case _network_session_mode_post_game:
			session_owner_request_state(session_owner, _session_manager_state_post_game, 0, 0);
			break;
		case _network_session_mode_start_game:
		case _network_session_mode_start_game_alternate:
		case _network_session_mode_in_game:
			// Even late arrivals wait for their own map to load.
			if (network_session_is_established(party))
			{
				long member_index = party->local_member_index;
				if (party->members[member_index].properties.map_load_status == _map_load_status_ready ||
					party->members[member_index].properties.map_load_status == _map_load_status_in_game)
				{
					session_owner_request_state(session_owner, _session_manager_state_start_game, 0, 0);
				}
			}
			break;
		case _network_session_mode_lobby:
			// The leader and host can be different machines.
			if (network_session_local_is_leader(party))
			{
				result = tick_start_countdown();
			}
			if (party->is_session_host())
			{
				result = start_when_countdown_ends();
			}
			break;
		case _network_session_mode_party_join_reserve:
		case _network_session_mode_party_join_connect:
		case _network_session_mode_party_join_transfer:
		case _network_session_mode_party_join_departure:
			session_owner_request_state(session_owner, _session_manager_state_joining, 0, 0);
			break;
		case _network_session_mode_matchmaking_role_choice:
		case _network_session_mode_matchmaking_search:
		case _network_session_mode_matchmaking_joining:
		case _network_session_mode_matchmaking_party_transfer:
		case _network_session_mode_matchmaking_hosting:
		case _network_session_mode_matchmaking_gathering:
		case _network_session_mode_matchmaking_match_start:
		case _network_session_mode_matchmaking_joined_wait:
			session_owner_request_state(session_owner, _session_manager_state_matchmaking, 0, 0);
			break;
		default:
			__assume(0);
		}
	}
	return result;
}

// Clears the local countdown timer and leaves any remaining match on entry to the lobby.
// @retail 0x6e310
void c_session_state_pre_game::enter(long previous_state, long data_size, long data)
{
	if (!skip_cleanup)
	{
		c_network_game_session *match = owner->match_session;
		if (match->state != _network_session_state_none && !network_session_has_begun_leaving(match))
		{
			network_session_leave(match, false);
		}
	}
	last_countdown_seconds = NONE;
	countdown_tick_time = 0;
	unused_pre_game_value = 0;
}

// Advances the party toward play and returns true when the host switches to in-game mode
// or this machine starts leaving an unused match.
// The host builds the roster and, with bandwidth estimates enabled, checks for a better host.
// The other machines wait for in-game mode before they launch the game.
// @retail 0x6e500
bool c_session_state_start_game::update()
{
	s_session_owner *session_owner = owner;
	c_network_game_session *party = session_owner->party_session;
	bool result = leave_ended_sessions();
	if (!result && !session_owner->state_change_pending && SESSION_STATE_IS_LIVE(party->state))
	{
		if (party->session_mode == _network_session_mode_in_game)
		{
			session_owner_request_state(session_owner, _session_manager_state_in_game, 0, 0);
		}
		else if (party->session_mode == _network_session_mode_start_game)
		{
			if (party->is_session_host() && network_session_build_game_roster(party) &&
				network_session_host_settle_hosting(party, &has_attempted_handoff))
			{
				network_session_stop_countdown(party);
				network_session_set_mode(party, _network_session_mode_in_game);
				result = true;
			}
		}
		else
		{
			session_owner_request_state(session_owner, _session_manager_state_pre_game, 0, 0);
		}
	}
	return result;
}

// Clears the record of the last host handoff attempt and leaves any remaining match.
// In start-game mode the host also prepares a fresh game ID and seed before it builds the roster.
// A machine joining a game already in progress keeps the existing ID and seed.
// @retail 0x6e5d0
void c_session_state_start_game::enter(long previous_state, long data_size, long data)
{
	c_network_game_session *party = owner->party_session;
	if (!skip_cleanup)
	{
		c_network_game_session *match = owner->match_session;
		if (match->state != _network_session_state_none && !network_session_has_begun_leaving(match))
		{
			network_session_leave(match, false);
		}
	}
	network_session_host_prepare_game(party);
	has_attempted_handoff = 0;
}

// Handles the end of the game and changes of map and returns true when this machine starts leaving
// an unused match, handles a halted simulation or switches the party to post-game mode.
// On a normal finish the host sets the party's mode to post-game.
// If the simulation halts, the host sets the party's mode to lobby and peers begin leaving the party.
// A change of campaign or map within the same game ID triggers an attempt to launch the new map.
// A failed launch can send the host back to the lobby or make a peer leave without changing the result.
// @retail 0x6ea20
bool c_session_state_in_game::update()
{
	s_session_owner *session_owner = owner;
	c_network_game_session *party = session_owner->party_session;
	bool result = leave_ended_sessions();
	if (!result && !session_owner->state_change_pending && SESSION_STATE_IS_LIVE(party->state))
	{
		if (party->session_mode == _network_session_mode_in_game)
		{
			// A halted simulation skips the finish countdown.
			if (simulation_is_halted())
			{
				if (party->is_session_host())
				{
					network_session_set_mode(party, _network_session_mode_lobby);
					result = true;
				}
				else
				{
					network_session_leave(party, false);
					result = true;
				}
				goto return_update_result;
			}
			// The host waits for the countdown before entering post-game.
			if (party->is_session_host())
			{
				if (game_finish_countdown_done())
				{
					network_session_set_mode(party, _network_session_mode_post_game);
					result = true;
				}
				else if (party->has_end_request())
				{
					game_finish();
				}
			}
			// Only the current game follows the party to another map.
			if (game_loop_running())
			{
				s_current_game *game = g_current_game;
				if (game->game_id_low == game_id_low && game->game_id_high == game_id_high)
				{
					long campaign_id = NONE;
					long map_id = NONE;
					byte *scenario_path;
					if (party->get_map_selection(&campaign_id, &map_id, &scenario_path))
					{
						if (game->campaign_id != campaign_id || game->map_id != map_id)
						{
							session_state_launch_game(party);
						}
					}
				}
			}
		}
		else
		{
			if (party->session_mode == _network_session_mode_post_game)
				session_owner_request_state(session_owner, _session_manager_state_post_game, 0, 0);
			else
				session_owner_request_state(session_owner, _session_manager_state_pre_game, 0, 0);
		}
	}
return_update_result:
	return result;
}

// Launches the party's game and saves its ID on success.
// If the launch fails on this machine, it returns the party to the lobby if it is the host.
// Otherwise it leaves the party.
// @retail 0x6eb90
void c_session_state_in_game::enter(long previous_state, long data_size, long data)
{
	c_network_game_session *party = owner->party_session;
	if (!skip_cleanup)
	{
		c_network_game_session *match = owner->match_session;
		if (match->state != _network_session_state_none && !network_session_has_begun_leaving(match))
		{
			network_session_leave(match, false);
		}
	}
	session_state_launch_game(party);
}

// Halts the simulation on exit only if the game is still running and has the saved game ID.
// @retail 0x6ebe0
void c_session_state_in_game::leave(long next_state)
{
	s_current_game *game = g_current_game;
	if (game && game->is_running && game->game_id_low == game_id_low && game->game_id_high == game_id_high)
	{
		simulation_halt();
	}
}

// Handles the end of the match and returns true if it sets post-game mode, requests post-match
// or leaves because the simulation halts or the match is in neither in-game nor post-game mode.
// A normal finish keeps the match together for post-match. If the simulation halts,
// this machine leaves the match. The party host returns to the lobby and the other machines leave the party.
// A disconnect can make leave_ended_sessions leave both sessions without a true result.
// @retail 0x729a0
bool c_session_state_in_match::update()
{
	s_session_owner *session_owner = owner;
	c_network_game_session *match = session_owner->match_session;
	c_network_game_session *party = session_owner->party_session;
	bool result = leave_ended_sessions();
	if (!result && !session_owner->state_change_pending && SESSION_STATE_IS_LIVE(match->state))
	{
		if (match->session_mode == _network_session_mode_in_game)
		{
			if (simulation_is_halted())
			{
				network_session_leave(match, false);
				if (party->is_session_host())
				{
					network_session_set_mode(party, _network_session_mode_lobby);
				}
				else
				{
					network_session_leave(party, false);
				}
				result = true;
				goto finish_update;
			}
			if (game_finish_countdown_done() && match->is_session_host())
			{
				network_session_set_mode(match, _network_session_mode_post_game);
				result = true;
				goto finish_update;
			}
		}
		else if (match->session_mode == _network_session_mode_post_game)
		{
			session_owner_request_state(session_owner, _session_manager_state_post_match, 0, 0);
			result = true;
			goto finish_update;
		}
		else
		{
			network_session_leave(match, false);
			result = true;
		}
	}
finish_update:
	return result;
}

// Starts the match's game, which needs a playlist, or leaves the match if it cannot start.
// The saved game ID identifies which simulation to halt on exit.
// @retail 0x72a90
void c_session_state_in_match::enter(long previous_state, long data_size, long data)
{
	c_network_game_session *match = owner->match_session;
	if (!skip_cleanup && match->state != _network_session_state_none && !network_session_has_begun_leaving(match))
	{
		network_session_leave(match, false);
	}
	game_id_low = NONE;
	game_id_high = NONE;
	if (network_session_start_game(match, true))
	{
		s_current_game *game = g_current_game;
		game_id_low = game->game_id_low;
		game_id_high = game->game_id_high;
	}
	else
	{
		network_session_leave(match, false);
	}
}

// Records the departure time in milliseconds, even if the game has already stopped.
// First it halts the simulation if the game is still running and has the saved game ID.
// @retail 0x72b00
void c_session_state_in_match::leave(long next_state)
{
	s_current_game *game = g_current_game;
	if (game && game->is_running && game->game_id_low == game_id_low && game->game_id_high == game_id_high)
	{
		simulation_halt();
	}
	if (g_network_time_is_fixed)
	{
		leave_time = g_network_time_fixed_value;
	}
	else
	{
		leave_time = GetTickCount();
	}
}

void network_session_host_renew_seed(c_network_game_session *session);

// Prepares the match countdown and clears the record of the last host handoff attempt.
// The host renews the random seed and clears any request to end the game.
// The match keeps the game ID assigned at creation.
// @retail 0x728b0
void c_session_state_start_match::enter(long previous_state, long data_size, long data)
{
	c_network_game_session *match = owner->match_session;
	if (!skip_cleanup && match->state != _network_session_state_none && !network_session_has_begun_leaving(match))
	{
		network_session_leave(match, false);
	}
	network_session_host_renew_seed(match);
	status = _matchmaking_status_running;
	has_attempted_handoff = 0;
	countdown_start_time = 0;
}

// The inlining limits and volatile copies of session state match the original's code.
#pragma inline_depth(0)
// Publishes how matchmaking ended as the party's lobby status code, if this machine hosts the party.
// Leaving during the countdown leaves no reason for the end.
// @retail 0x72900
void c_session_state_start_match::leave(long next_state)
{
	c_network_game_session *party = owner->party_session;
	if (status == _matchmaking_status_running)
	{
		status = _matchmaking_status_inactive;
	}
	long state = party->state;
	if (state == _network_session_state_hosting || state == _network_session_state_disbanding ||
		state == _network_session_state_host_handoff || state == _network_session_state_host_transition)
	{
		network_session_host_set_lobby_status_code(party, status);
	}
	else
	{
		volatile long saved_state = state;
	}
}
#pragma inline_depth(255)

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)

// Starts matchmaking with cleared timers and an empty search setup.
// The entry time starts the five-second wait for player ratings. The state remembers whether this machine
// hosts the party, because matchmaking stops if it becomes the host during the search.
// @retail 0x70a20
void c_session_state_matchmaking::enter(long previous_state, long data_size, long data)
{
	c_network_game_session *party = owner->party_session;
	if (!skip_cleanup)
	{
		c_network_game_session *match = owner->match_session;
		if (match->state != _network_session_state_none && !network_session_has_begun_leaving(match))
		{
			network_session_leave(match, false);
		}
	}
	search_epoch_time = 0;
	search_start_time = 0;
	transfer_start_time = 0;
	hosting_start_time = 0;
	if (g_network_time_is_fixed)
	{
		enter_time = g_network_time_fixed_value;
	}
	else
	{
		enter_time = GetTickCount();
	}
	status = _matchmaking_status_running;
	long state = party->state;
	bool is_host = false;
	if (state == _network_session_state_hosting || state == _network_session_state_disbanding ||
		state == _network_session_state_host_handoff || state == _network_session_state_host_transition)
	{
		is_host = true;
	}
	else
	{
		volatile long saved_state = state;
	}
	was_host_on_enter = is_host;
	memset(setup_words, 0, sizeof(setup_words));
}

#pragma inline_depth(0)
// Stops the search and finishes timing any search or hosting attempt still in progress.
// Only attempts that lead to a match add to the success counts and elapsed time totals.
// The party host publishes the final status to the lobby.
// @retail 0x70ad0
void c_session_state_matchmaking::leave(long next_state)
{
	c_network_game_session *party = owner->party_session;
	if (status == _matchmaking_status_running)
	{
		status = _matchmaking_status_inactive;
	}
	if (is_search_active)
	{
		session_search_stop(&is_search_active);
	}
	if (is_timing_search)
	{
		finish_search_timing(status == _matchmaking_status_match_started);
	}
	if (is_timing_hosting)
	{
		finish_hosting_timing(status == _matchmaking_status_match_started);
	}
	long state = party->state;
	if (state == _network_session_state_hosting || state == _network_session_state_disbanding ||
		state == _network_session_state_host_handoff || state == _network_session_state_host_transition)
	{
		network_session_host_set_lobby_status_code(party, status);
	}
	else
	{
		volatile long saved_state = state;
	}
}
#pragma inline_depth(255)

// Keeps the party together after a match and returns true if a change of match or party mode
// makes this machine leave the match.
// While the match is in post-game mode and the party is waiting or starting the match,
// the party host keeps the match as the party's join destination.
// It updates the destination when the match host or session details change.
// A disconnect can make leave_ended_sessions leave both sessions without a true result.
// @retail 0x72b50
bool c_session_state_post_match::update()
{
	bool result;
	s_session_owner *session_owner = owner;
	c_network_game_session *party = session_owner->party_session;
	c_network_game_session *match = session_owner->match_session;
	result = leave_ended_sessions();
	volatile bool cleanup_result = result;
	if (!result && !session_owner->state_change_pending)
	{
		if (match->session_mode == _network_session_mode_post_game &&
			(party->session_mode == _network_session_mode_matchmaking_joined_wait ||
			party->session_mode == _network_session_mode_matchmaking_match_start))
		{
			if (!SESSION_STATE_IS_LIVE(match->state) || !party->is_session_host())
				goto finish_update;
			long host_index = match->host_member_index;
			s_session_join_destination destination;
			s_session_join_destination current;
			memset(&destination, 0, sizeof(destination));
			destination.network_mode = _network_session_type_online;
			// The join destination stores the session ID as bytes.
			network_session_get_key(match, (s_session_id *)destination.session_id, destination.session_key, NULL,
				&destination.uses_local_addresses);
			memcpy(destination.host_address, match->members[host_index].words, sizeof(destination.host_address));
			if (!network_session_get_join_destination(party, &current) ||
				memcmp(&current, &destination, sizeof(destination)) != 0)
				network_session_host_set_join_destination(party, &destination);
			result = cleanup_result;
		}
		else
		{
			network_session_leave(match, false);
			result = true;
		}
	}
finish_update:
	return result;
}

// Advances the attempt to move this machine or its whole party to another session (the target)
// and always returns false. On success the target becomes the party before the old session leaves.
// On failure the target leaves instead. Once the join has a result, both paths request pre-game.
// That pending request makes the owner continue with the state change.
// @retail 0x6fd10
bool c_session_state_joining::update()
{
	s_session_owner *session_owner = owner;
	c_network_game_session *joining = session_owner->joining_session;
	c_network_game_session *party = session_owner->party_session;
	if (join_result == _session_join_result_pending && needs_target_lookup)
	{
		session_state_joining_update_lookup(this);
	}
	if (join_result == _session_join_result_pending && !needs_target_lookup)
	{
		if (party->state != _network_session_state_none)
		{
			session_state_joining_update_with_party(this);
		}
		else
		{
			session_state_joining_update_alone(this);
		}
	}
	if (join_result != _session_join_result_pending)
	{
		if (party->is_session_host())
			network_session_set_mode(party, _network_session_mode_lobby);
	}
	if (is_target_ready)
	{
		c_network_game_session *old_party = session_owner->party_session;
		session_owner->party_session = session_owner->joining_session;
		session_owner->joining_session = old_party;
		joining = old_party;
		join_result = _session_join_result_joined;
	}
	if (join_result != _session_join_result_pending)
	{
		network_session_leave(joining, false);
		session_owner->state_change_pending = true;
		session_owner->requested_state = _session_manager_state_pre_game;
		session_owner->data_size = 0;
		// The zero size makes the original transition copy below unreachable.
		long *data = session_owner->transition_data;
		*data = 0;
		if (session_owner->data_size > 0)
		{
			memcpy(data, 0, session_owner->data_size);
		}
	}
	return false;
}

// Leaves any remaining match and clears the times and the result of the join.
// @retail 0x6fe20
void c_session_state_joining::enter(long previous_state, long data_size, long data)
{
	if (!skip_cleanup)
	{
		c_network_game_session *match = owner->match_session;
		if (match->state != _network_session_state_none && !network_session_has_begun_leaving(match))
		{
			network_session_leave(match, false);
		}
	}
	party_transfer_start_time = 0;
	party_ready_time = 0;
	join_result = _session_join_result_pending;
}

// Ends the lookup of the target and leaves the session that is no longer needed.
// @retail 0x6fe80
void c_session_state_joining::leave(long next_state)
{
	session_state_joining_clean_up();
}

#pragma inline_depth(0)
// Requests a return to the lobby when the party leaves post-game mode and returns true
// for that request or when this machine starts leaving an unused match.
// @retail 0x6f050
bool c_session_state_post_game::update()
{
	s_session_owner *session_owner = owner;
	c_network_game_session *party = session_owner->party_session;
	bool result = leave_ended_sessions();
	if (!result && !session_owner->state_change_pending && party->session_mode != _network_session_mode_post_game)
	{
		session_owner_request_state(session_owner, _session_manager_state_pre_game, 0, 0);
		result = true;
	}
	return result;
}
#pragma inline_depth(255)

// Returns true if the online user ID (XUID) at user_address appears on the live match's published roster.
// @retail 0x6daa0
bool c_session_client::session_client_player_may_join(long user_address)
{
	c_network_game_session *match = session;
	bool result = false;
	if (SESSION_STATE_IS_LIVE(match->state) && match->has_roster_summary)
	{
		s_session_summary *roster = (s_session_summary *)match->roster_summary;
		if (roster)
		{
			result = session_summary_find_player(roster, user_address) != NONE;
		}
	}
	return result;
}

// Checks requests to join the match and tries to queue valid ones unless the machine is already in the queue.
// For reservations, the client also ignores parties already on the roster and refuses new parties with
// any listed player. The client queues a refusal for invalid requests and requests it cannot queue.
// @retail 0x6dae0
void c_session_client::session_client_receive_join_request(long address, s_session_join_request *request)
{
	c_network_game_session *match = session;
	if (SESSION_STATE_IS_LIVE(match->state) && match->has_roster_summary)
	{
		s_session_summary *roster = (s_session_summary *)match->roster_summary;
		if (roster && session_client_request_is_valid(request))
		{
			if (session_client_has_request_from(request))
			{
				return;
			}
			if (request->reserves_places && session_summary_find_party(roster,
				(const s_session_id *)request->party_session_id) != NONE)
			{
				return;
			}
			if (request->reserves_places && session_summary_has_any_player(roster, request->player_identities,
				request->player_count))
			{
				goto refuse;
			}
			if (session_client_add_request(address, request))
			{
				return;
			}
		}
	}
refuse:
	network_session_reply_join_request(session, address, request, _join_refusal_unavailable);
}

// Refuses every queued join request when the match closes.
// @retail 0x6dbc0
void c_session_client::session_client_session_closed()
{
	session_client_answer_all_requests(this, _join_refusal_unavailable);
}

// Removes a departing machine's party from the match while the host admits parties in the lobby. id is the party's ID,
// which finds its other machines, its reservations and its roster entry. The host spares its own party.
// The separate handoff cases and index reference match the original's code.
// @retail 0x6dbd0
void c_session_client::session_client_member_left(const s_session_id *id)
{
	c_network_game_session *match = session;
	switch (match->state)
	{
	case _network_session_state_leaving_join:
		return;
	case _network_session_state_established:
		break;
	case _network_session_state_leaving:
		return;
	case _network_session_state_hosting:
		break;
	case _network_session_state_disbanding:
		return;
	case _network_session_state_host_handoff:
		if (match->is_leaving_after_handoff)
		{
			return;
		}
		break;
	case _network_session_state_host_transition:
		if (match->is_leaving_after_handoff)
		{
			return;
		}
		break;
	}
	if (mode == _session_client_mode_admit && match->session_mode == _network_session_mode_lobby)
	{
		long member_index = match->local_member_index;
		long &index = member_index;
		if (memcmp(&match->members[index].party_session_id, id, sizeof(*id)) != 0)
		{
			session_client_remove_party(this, id);
		}
	}
}

// Gives the time for the session timers in milliseconds. The network clock can hold one time during a network update.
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

// Asks the manager to return to the lobby. The separate helper and the inlining limit match the original's code.
#pragma inline_depth(0)
PRIVATE __forceinline void session_owner_request_pre_game(s_session_owner *owner)
{
	session_owner_request_state(owner, _session_manager_state_pre_game, 0, 0);
}
#pragma inline_depth(255)

// Leaves ended sessions and returns true only when starting to leave an unused match.
// True asks the manager for another update. A state change can be pending even when the result is false.
// A disconnect in either session ends both, and the lobby shows whether the player was booted.
// The manager can return to the lobby on losing the match or to the none state on losing the party.
// @retail 0x6dfa0 standard
bool c_session_state::leave_ended_sessions()
{
	s_session_owner *session_owner = owner;
	c_network_game_session *party = session_owner->party_session;
	c_network_game_session *match = session_owner->match_session;
	bool result = false;
	if (match->state == _network_session_state_disconnected)
	{
		if (match->disconnect_reason == _network_session_disconnect_reason_booted)
		{
			g_session_lobby_state.session_booted = true;
		}
		network_session_leave(match, false);
		network_session_leave(party, false);
	}
	if (party->state == _network_session_state_disconnected)
	{
		if (party->disconnect_reason == _network_session_disconnect_reason_booted)
		{
			g_session_lobby_state.session_booted = true;
		}
		network_session_leave(match, false);
		network_session_leave(party, false);
	}
	// A party that loses its match returns to the lobby.
	if (skip_cleanup)
	{
		if (match->state == _network_session_state_none)
		{
			session_owner_request_state(owner, _session_manager_state_pre_game, 0, 0);
		}
		else if (network_session_has_begun_leaving(match))
		{
			session_owner_request_pre_game(owner);
		}
	}
	else
	{
		// This cleanup excludes the joining state.
		if (match->state != _network_session_state_none && !network_session_has_begun_leaving(match) &&
			index != _session_manager_state_joining)
		{
			network_session_leave(match, false);
			result = true;
		}
	}
	// Losing the party takes precedence over returning to the lobby.
	if (exits_on_party_loss)
	{
		if (party->state == _network_session_state_none || network_session_has_begun_leaving(party))
		{
			session_owner_request_state(owner, _session_manager_state_none, 0, 0);
		}
	}
	return result;
}

// Gives the seconds left in the lobby countdown. NONE means there is no countdown. Zero means it has expired.
static inline long session_get_countdown(c_network_game_session *session)
{
	long result = NONE;
	if (session_state_is_live(session) && session->is_countdown_active)
	{
		result = session->countdown_time;
	}
	return result;
}

// Requests the next countdown value on the party leader's machine and always returns false.
// The leader waits a full second after each change and takes at most one second off per update.
// @retail 0x6e360
bool c_session_state_pre_game::tick_start_countdown()
{
	c_network_game_session *session = owner->party_session;
	long countdown = session_get_countdown(session);
	if (countdown != last_countdown_seconds)
	{
		countdown_tick_time = session_time_get();
		last_countdown_seconds = countdown;
	}
	if (countdown >= 0)
	{
		long last_tick = countdown_tick_time;
		if (session_time_get() - last_tick >= k_milliseconds_per_second && countdown > 0)
		{
			countdown_tick_time = session_time_get();
			last_countdown_seconds = --countdown;
			network_session_request_countdown_change(session, true, countdown, _countdown_delay_none, NULL);
		}
	}
	return false;
}

// Prepares a new game on the host in start-game mode.
// Gives it a new ID and random seed and clears the previous roster and finish request.
// A machine joining a game already in progress leaves these alone.
// @retail 0x6e620
void network_session_host_prepare_game(c_network_game_session *session)
{
	if (session->is_session_host() && session->session_mode == _network_session_mode_start_game)
	{
		long now = time(NULL);
		long seed = rand() ^ GetTickCount() ^ now;
		long id[2];
		transport_get_random_bytes(sizeof(id), (byte *)id);
		session->set_game_id(id[0], id[1]);
		session->write_initial_random_seed(seed);
		session->clear_end_requested();
		session->set_game_roster(NULL, NULL);
	}
}

// Tells whether this host can start the game. With bandwidth estimates enabled, it checks once for a better peer first.
// The flag records that attempt. A machine that is not the host clears it and gets false.
// @retail 0x6e6b0
bool network_session_host_settle_hosting(c_network_game_session *session, byte *has_attempted_handoff)
{
	if (!session->is_session_host())
	{
		*has_attempted_handoff = false;
		return false;
	}
	if (!g_transport_and_bandwidth_globals.is_estimation_enabled)
		goto host_ready;
	{
		if (session->state == _network_session_state_host_handoff && !session->is_leaving_after_handoff)
		{
			return false;
		}
		if (session->state != _network_session_state_hosting)
		{
			return false;
		}
		if (*has_attempted_handoff)
		{
			goto host_ready;
		}
		*has_attempted_handoff = true;
		return network_session_host_seek_successor(session, NONE) ? false : true;
	}
host_ready:
	return true;
}

// Tells whether the match can consider a request to join. The session needs a valid hopper (an online playlist with
// its rules for matching players) and the party's minimum level must not exceed its maximum.
// @retail 0x6dcc0
bool c_session_client::session_client_request_is_valid(s_session_join_request *request)
{
	bool result = true;
	c_network_game_session *match = session;
	long hopper_index = NONE;
	if (match->state > _network_session_state_leaving_join && match->state <= _network_session_state_host_transition)
		hopper_index = match->matchmaking_list_index;
	if (!matchmaking_hopper_get(hopper_index) || request->details.minimum_level > request->details.maximum_level)
	{
		result = false;
	}
	return result;
}

// Gives the time since the session's last change of mode, in milliseconds.
// @retail 0x70160
long network_session_get_mode_time(c_network_game_session *session)
{
	long started = session->mode_start_time;
	return session_time_get() - started;
}

// Stops timing the search. Only a successful one adds to the count and the elapsed time in milliseconds.
// @retail 0x70c50
void c_session_state_matchmaking::finish_search_timing(bool succeeded)
{
	if (succeeded)
	{
		long started = search_start_time;
		long elapsed = session_time_get() - started;
		c_session_state_matchmaking *state = this;
		state->search_success_count++;
		state->successful_search_time += elapsed;
	}
	is_timing_search = false;
}

// Stops timing the attempt to host. Only a successful one adds to the count and the elapsed time in milliseconds.
// @retail 0x70d20
void c_session_state_matchmaking::finish_hosting_timing(bool succeeded)
{
	if (succeeded)
	{
		long started = hosting_start_time;
		long elapsed = session_time_get() - started;
		c_session_state_matchmaking *state = this;
		state->hosting_success_count++;
		state->successful_hosting_time += elapsed;
	}
	is_timing_hosting = false;
}

// Puts the party in search mode and starts timing the search.
// The start is kept in seconds since the epoch. The duration is measured in milliseconds on the network clock.
// @retail 0x70c00
void matchmaking_begin_search(c_session_state_matchmaking *state)
{
	network_session_set_mode(state->owner->party_session, _network_session_mode_matchmaking_search);
	state->search_epoch_time = time(NULL);
	state->search_start_time = session_time_get();
	state->search_attempt_count++;
	state->is_timing_search = true;
}

// Starts the wait for more players at the time now. The function of the same name below begins the hosting itself.
// Named offsets keep the original's stores in order around the clock read. Direct field stores also change
// the code in matchmaking_update_role_choice, which inlines this work.
PRIVATE __forceinline void matchmaking_begin_hosting(c_session_state_matchmaking *state, long now)
{
	*(long *)((byte *)state + offsetof(c_session_state_matchmaking, peak_player_time)) = now;
	*(long *)((byte *)state + offsetof(c_session_state_matchmaking, unused_hosting_value)) = 0;
}

// Switches the party to hosting mode and starts timing the attempt.
// matchmaking_update_hosting creates the match. The wait for more players starts here
// and restarts whenever the player count reaches a new high.
// @retail 0x70c90
void matchmaking_begin_hosting(c_session_state_matchmaking *state)
{
	c_session_state_matchmaking *const *state_reference = &state;
	network_session_set_mode((*state_reference)->owner->party_session, _network_session_mode_matchmaking_hosting);
	long now = session_time_get();
	long attempt_count = state->hosting_attempt_count;
	state->hosting_start_time = now;
	state->hosting_attempt_count = attempt_count + 1;
	state->is_timing_hosting = true;
	*(long *)((byte *)state + offsetof(c_session_state_matchmaking, peak_player_count)) = 0;
	matchmaking_begin_hosting(state, session_time_get());
}

// Tells whether every machine in the match has registered for the online round. The match host waits for this.
// @retail 0x72140
bool matchmaking_is_round_registered(c_session_state_matchmaking *state)
{
	c_network_game_session *match = state->owner->match_session;
	bool result = true;
	for (long index = 0; index < match->member_count && result; index++)
	{
		if (match->members[index].properties.online_round_status != _online_round_status_registered)
			result = false;
	}
	return result;
}

// Returns true if the two online round registration keys differ as whole 64-bit numbers.
PRIVATE __forceinline bool matchmaking_round_keys_differ(s_session_id old_key, s_session_id new_key)
{
	return *(__int64 *)&old_key != *(__int64 *)&new_key;
}

// Starts registration on this machine for the round the match host announces.
// If the host clears the round ID, this function asks to end any active round early
// and skip its statistics.
// @retail 0x72170
void matchmaking_update_round_registration(c_session_state_matchmaking *state)
{
	c_network_game_session *match = state->owner->match_session;
	if (session_state_is_live(match))
	{
		// The repeated test matches the original's code.
		if (session_state_is_live(match) && match->has_round_id)
		{
			s_session_id round_key;
			round_key.low = match->round_id_low;
			round_key.high = match->round_id_high;
			// The match's round ID is the registration key. The game ID identifies the results.
			if (matchmaking_round_keys_differ(ONLINE_ROUND->round_key, round_key) ||
				!online_round_get_status(ONLINE_ROUND->results_round_id.low, ONLINE_ROUND->results_round_id.high))
			{
				byte *rules = NULL;
				if (session_state_is_live(match))
					rules = match->multiplayer_rules;
				// teams_enabled is a bit field in a dword. Indexing the rule bytes limits the read
				// to the first byte of s_game_variant::rule_flags.
				bool teams_enabled = (rules[k_game_variant_rule_flags_offset] & k_variant_teams_flag) != 0;
				// The session stores the two halves of its ID in consecutive words.
				const s_session_id *session_id = NULL;
				if (match->state && match->has_session_key)
					session_id = (const s_session_id *)&match->session_id_low;
				online_round_begin(session_id, &round_key, match->get_game_id(), teams_enabled);
			}
		}
		else if (ONLINE_ROUND->state)
		{
			ONLINE_ROUND->should_end_early = true;
			ONLINE_ROUND->should_skip_statistics = true;
		}
	}
}

// The next two helpers clear the party's request to stop matchmaking and get the playlist's minimum player count.
// These wrappers and the barrier in matchmaking_setup_search match the original's code.
#pragma inline_depth(0)
static __forceinline void matchmaking_clear_stop_request(c_network_game_session *session)
{
	network_session_host_clear_matchmaking_stop_request(session);
}

static __forceinline long matchmaking_get_minimum_players(s_matchmaking_hopper *hopper)
{
	return matchmaking_hopper_get_minimum_players(hopper);
}
#pragma inline_depth(255)

// Copies the party's roster and the hopper's settings for the search, on the party host. The best host's upload
// rate limits the player count. Team hoppers round that limit down to equal teams, and a limit
// of NONE means the party cannot host a match large enough for the hopper.
// @retail 0x72330
void matchmaking_setup_search(c_session_state_matchmaking *state)
{
	s_session_owner *owner = state->owner;
	c_network_game_session *party = owner->party_session;
	long host_index = party->host_member_index;
	// The live roster begins at membership_version.
	s_network_session_membership *members = (s_network_session_membership *)&party->membership_version;
	s_matchmaking_setup *setup = (s_matchmaking_setup *)state;
	matchmaking_clear_stop_request(party);

	// Who searches.
	if (state->status == _matchmaking_status_running)
	{
		const byte *summary = session_state_is_live(party) && party->has_roster_summary ? party->roster_summary : NULL;
		if (summary)
		{
			// The copy spans the party list in summary and the player fields through party_indices.
			memcpy(setup->party_list, summary, sizeof(party->roster_summary));
			if (!setup->player_count)
				state->status = _matchmaking_status_inactive;
		}
		else
			state->status = _matchmaking_status_inactive;
	}

	// The hopper.
	if (state->status == _matchmaking_status_running)
	{
		long hopper_index = session_state_is_live(party) ? party->matchmaking_list_index : NONE;
		if (hopper_index != NONE)
			setup->hopper_index = hopper_index;
		else
			state->status = _matchmaking_status_inactive;
		if (state->status == _matchmaking_status_running)
		{
			s_matchmaking_hopper *hopper = matchmaking_hopper_get(setup->hopper_index);
			if (hopper)
				memcpy(setup->hopper_definition, hopper, sizeof(*hopper));
			else
				state->status = _matchmaking_status_inactive;
		}
	}

	// How many players the party can host.
	if (state->status == _matchmaking_status_running)
	{
		long host_player_limit;
		network_session_choose_best_host(host_index, members, NULL, NULL, NULL, &host_player_limit);
		setup->player_limit = NONE;
		s_matchmaking_hopper *hopper = (s_matchmaking_hopper *)setup->hopper_definition;
		long type = hopper->type;
		bool has_teams = type == _matchmaking_hopper_type_teams_party_of_team || type == _matchmaking_hopper_type_teams ||
			type == _matchmaking_hopper_type_teams_party_limits;
		if (has_teams)
		{
			_ReadWriteBarrier();
			if (matchmaking_hopper_get_team_count(hopper) > 0 && matchmaking_hopper_minimum_team_size(hopper) > 0)
			{
				long team_size = host_player_limit / matchmaking_hopper_get_team_count(hopper);
				if (team_size >= matchmaking_hopper_minimum_team_size(hopper))
				{
					if (team_size > matchmaking_hopper_maximum_team_size(hopper))
						team_size = matchmaking_hopper_maximum_team_size(hopper);
					setup->player_limit = matchmaking_hopper_get_team_count(hopper) * team_size;
				}
			}
		}
		else
		{
			if (host_player_limit >= matchmaking_get_minimum_players(hopper))
			{
				if (host_player_limit > matchmaking_hopper_get_player_capacity(hopper))
					host_player_limit = matchmaking_hopper_get_player_capacity(hopper);
				setup->player_limit = host_player_limit;
			}
		}
	}

	// The group that all of its players share, and the bandwidth of the best host.
	if (state->status == _matchmaking_status_running)
	{
		setup->has_common_group = session_players_share_group(members,
			(s_message_identity *)setup->common_group_id, NULL, NULL);
		network_session_choose_best_host(host_index, members, NULL, &setup->host_downstream_bandwidth,
			&setup->host_upstream_bandwidth, NULL);
		if (state->status == _matchmaking_status_running)
			state->is_setup_done = true;
	}
}
#pragma function(_ReadWriteBarrier)

// Reports whether the party is searching, gathering players, joining a match or registering for the round.
// From gathering on, a round ID in a live match signals registration.
// session_matchmaking_get_stage maps these steps to the stages of the menu.
// @retail 0x70570
long matchmaking_get_step(c_session_state_matchmaking *state)
{
	long result = _matchmaking_step_none;
	c_network_game_session *match = state->owner->match_session;
	switch (state->owner->party_session->session_mode)
	{
	case _network_session_mode_matchmaking_role_choice:
		result = _matchmaking_step_searching;
		break;
	case _network_session_mode_matchmaking_search:
		result = _matchmaking_step_searching;
		break;
	case _network_session_mode_matchmaking_joining:
		result = _matchmaking_step_joining;
		break;
	case _network_session_mode_matchmaking_party_transfer:
		result = _matchmaking_step_joining;
		break;
	case _network_session_mode_matchmaking_hosting:
		result = _matchmaking_step_gathering;
		break;
	case _network_session_mode_matchmaking_gathering:
	case _network_session_mode_matchmaking_match_start:
	case _network_session_mode_matchmaking_joined_wait:
		result = session_state_is_live(match) &&
			match->has_round_id ? _matchmaking_step_registering : _matchmaking_step_gathering;
		break;
	}
	return result;
}

// Returns true when it requests start-match for a match that is starting or in play,
// or post-match for one that is over. Either request counts as successful matchmaking.
// @retail 0x71f80
bool matchmaking_enter_started_match(c_session_state_matchmaking *state)
{
	bool state_requested = false;
	s_session_owner *owner = state->owner;
	c_network_game_session *match = owner->match_session;
	long match_state = match->state;
	if (match_state != _network_session_state_none)
	{
		if (!network_session_has_begun_leaving(match) && SESSION_STATE_IS_LIVE(match_state))
		{
			switch (match->session_mode)
			{
			case _network_session_mode_start_game:
			case _network_session_mode_start_game_alternate:
			case _network_session_mode_in_game:
				session_owner_request_state(owner, _session_manager_state_start_match, 0, 0);
				state->status = _matchmaking_status_match_started;
				state_requested = true;
				break;
			case _network_session_mode_post_game:
				session_owner_request_state(owner, _session_manager_state_post_match, 0, 0);
				state->status = _matchmaking_status_match_started;
				state_requested = true;
				break;
			}
		}
	}
	return state_requested;
}

struct s_session_search;

// Follows the party host's attempt to join the chosen match and returns true when the host
// switches to transferring the party or resumes searching.
// Once the match session is live, the party host starts timing the transfer of the other players.
// If the join fails, the host marks that match in the active search and resumes searching.
// @retail 0x71210
bool matchmaking_update_joining(c_session_state_matchmaking *state)
{
	bool result = false;
	s_session_owner *owner = state->owner;
	c_network_game_session *party = owner->party_session;
	c_network_game_session *match = owner->match_session;
	if (party->is_session_host() && party->session_mode == _network_session_mode_matchmaking_joining)
	{
		if (match->state == _network_session_state_none)
		{
			if (state->is_search_active)
				session_search_mark_session((s_session_search *)&state->is_search_active,
					(const s_search_session *)state->selected_session);
			network_session_set_mode(party, _network_session_mode_matchmaking_search);
			result = true;
		}
		else if (session_state_is_live(match))
		{
			network_session_set_mode(party, _network_session_mode_matchmaking_party_transfer);
			state->transfer_start_time = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
			result = true;
		}
	}
	return result;
}

// Returns true when the menus can read player counts from a live match that is not leaving,
// from gathering through the wait after joining. Matchmaking must still be running.
// False leaves all outputs untouched. With a hopper, the caller can request any of the counts.
// Without a hopper, requesting the maximum sets both limits to the session capacity.
// The caller must provide space for both. Requesting the minimum alone leaves it untouched.
// @retail 0x705f0
bool matchmaking_get_player_counts(c_session_state_matchmaking *state, long *players, long *maximum, long *minimum)
{
	bool result = false;
	if (state->status == _matchmaking_status_running)
	{
		long party_mode = state->owner->party_session->session_mode;
		if (party_mode >= _network_session_mode_matchmaking_gathering &&
			party_mode <= _network_session_mode_matchmaking_joined_wait)
		{
			c_network_game_session *match = state->owner->match_session;
			if (match && session_state_is_live(match) && !network_session_has_begun_leaving(match))
			{
				// membership->player_count is match->player_count. The membership record starts
				// at membership_version. The original goes through this pointer and tests it,
				// though it is never null.
				const s_network_session_membership *membership = (const s_network_session_membership *)
					((byte *)match + offsetof(c_network_game_session, membership_version));
				s_matchmaking_hopper *hopper = matchmaking_hopper_get(match->get_hopper_index());
				if (hopper)
				{
					if (membership)
					{
						if (minimum)
							*minimum = matchmaking_hopper_get_minimum_players(hopper);
						if (maximum)
							*maximum = matchmaking_hopper_get_player_capacity(hopper);
						if (players)
							*players = membership->player_count;
					}
				}
				else if (membership)
				{
					long player_limit = network_session_get_maximum_players(match);
					if (players)
						*players = membership->player_count;
					if (maximum)
					{
						*maximum = player_limit;
						// The screen passes a null minimum. Without a hopper this writes through it, as in the
						// original.
						*minimum = player_limit;
					}
				}
				result = true;
			}
		}
	}
	return result;
}

// Ends matchmaking on a registration failure or honors a stop request if no machine in both
// sessions is registering or already registered for the online round.
// Only machines in both sessions count toward the registration check.
// A status of none has no effect. Any status other than none, registering or registered
// counts as a failure. A failure takes priority over a stop request.
// @retail 0x72260
void matchmaking_check_stop_request(c_session_state_matchmaking *state)
{
	c_network_game_session *match = state->owner->match_session;
	c_network_game_session *party = state->owner->party_session;
	bool waiting = false;
	bool failed = false;
	if (session_state_is_live(match))
	{
		for (long i = 0; i < match->member_count; i++)
		{
			if (network_session_find_member(party, &match->members[i].identity) != NONE)
			{
				long status = match->members[i].properties.online_round_status;
				if (status != _online_round_status_none)
				{
					if (status > _online_round_status_none && status <= _online_round_status_registered)
						waiting = true;
					else
						failed = true;
				}
			}
		}
	}
	if (failed)
		state->status = _matchmaking_status_registration_failed;
	else if (!waiting && session_state_is_live(party) && party->is_matchmaking_stop_requested)
		state->status = _matchmaking_status_stopped;
}

#pragma inline_depth(0)
// Gives the session a new random seed and clears any request to end the game. Only the host does this.
// @retail 0x72950
void network_session_host_renew_seed(c_network_game_session *session)
{
	long seed = 0;
	long state = session->state;
	if (state == _network_session_state_hosting || state == _network_session_state_disbanding ||
		state == _network_session_state_host_handoff || state == _network_session_state_host_transition)
	{
		time_t now = time(NULL);
		seed = rand();
		long &value = seed;
		value ^= GetTickCount();
		value ^= (long)now;
		session->write_initial_random_seed(seed);
		session->clear_end_requested();
	}
	else
	{
		volatile long unused = state;
	}
}
#pragma inline_depth(255)

#pragma inline_depth(0)
// Leaves the match session, if there is one.
// Peers start leaving immediately. The host sets the departure mode and waits for the others to leave
// or for the configured timeout, which defaults to ten seconds.
// @retail 0x70b70
void matchmaking_leave_match_session(c_session_state_matchmaking *state)
{
	c_network_game_session *match = state->owner->match_session;
	long match_state = match->state;
	if (match_state != _network_session_state_none && !network_session_has_begun_leaving(match))
	{
		if (match_state == _network_session_state_hosting || match_state == _network_session_state_disbanding ||
			match_state == _network_session_state_host_handoff || match_state == _network_session_state_host_transition)
		{
			if (match->session_mode != _network_session_mode_match_departure && !network_session_is_ending_or_moving(match))
				network_session_set_mode(match, _network_session_mode_match_departure);
			if (match->member_count <= 1 ||
				(match->session_mode == _network_session_mode_match_departure &&
				network_session_get_mode_time(match) >= g_network_configuration.match_departure_time))
				match->leave(false);
		}
		else
		{
			volatile long unused = match_state;
			match->leave(false);
		}
	}
}
#pragma inline_depth(255)

struct s_session_game_variant;
// Tries to create a match for the party and returns true to request another update
// when hosting succeeds or fails.
// The party host chooses a map and variant from the hopper and creates a separate match session.
// It publishes the join destination to the party before it starts gathering players.
// @retail 0x71480
bool matchmaking_update_hosting(c_session_state_matchmaking *state)
{
	bool result = false;
	s_session_owner *owner = state->owner;
	c_network_game_session *party = owner->party_session;
	c_network_game_session *match = owner->match_session;
	if (party->session_mode == _network_session_mode_matchmaking_hosting)
	{
		matchmaking_leave_match_session(state);
		if (party->is_session_host())
		{
			if (match->state == _network_session_state_none)
			{
				// The map and the rules.
				long map_id;
				byte game_variant[k_game_variant_size];
				s_multiplayer_level_entry *map = NULL;
				if (!matchmaking_hopper_choose_map(((s_matchmaking_setup *)state)->hopper_index, &map_id, game_variant))
				{
					state->status = _matchmaking_status_no_map_choice;
					result = true;
				}
				if (state->status == _matchmaking_status_running)
				{
					map = level_find_multiplayer_map(map_id);
					if (!map)
					{
						state->status = _matchmaking_status_map_not_found;
						result = true;
					}
				}

				// The session of the match, with places reserved for the party's players.
				if (state->status == _matchmaking_status_running)
				{
					// The playlist writes a complete variant into the byte buffer.
					long simulation_kind = game_variant_get_simulation_kind((const s_game_variant *)game_variant);
					s_session_join_destination destination;
					memset(&destination, 0, sizeof(destination));
					destination.uses_local_addresses = 0;
					destination.network_mode = _network_session_type_online;
					const s_session_id *party_id = NULL;
					if (party->state && party->has_session_key)
						party_id = (const s_session_id *)&party->session_id_low;
					s_session_id party_id_copy = *party_id;
					if (network_session_host(match, _network_session_type_online, 0, NULL, NULL,
						((s_matchmaking_setup *)state)->player_count,
						((s_matchmaking_setup *)state)->player_users,
						((s_matchmaking_setup *)state)->hopper_levels, &party_id_copy, NONE))
					{
						// Where the party has to go.
						c_session_client *client = owner->client;
						long local_index, host_index;
						s_network_session_membership *membership = network_session_get_membership_block(match,
							&local_index, &host_index);
						if (match->state && match->has_session_key)
						{
							// The low and high words together form the destination's session ID.
							*(s_session_id *)destination.session_id = *(s_session_id *)&match->session_id_low;
							memcpy(destination.session_key, match->session_key, sizeof(destination.session_key));
						}
						memcpy(destination.host_address, membership->members[host_index].words, sizeof(destination.host_address));

						// Publish the destination to the party and set up the match. Reservation requests
						// wait in the queue until matchmaking_update_gathering opens admission.
						network_session_host_set_join_destination(party, &destination);
						network_session_parameters_set_hopper_index(match, ((s_matchmaking_setup *)state)->hopper_index);
						network_session_parameters_set_language(match, network_session_get_language(party));
						match->set_max_player_count(((s_matchmaking_setup *)state)->player_limit);
						network_session_parameters_set_map_selection(match, NONE, map_id, map->map_path);
						network_session_host_set_summary(match,
							(const s_session_summary *)((s_matchmaking_setup *)state)->party_list);
						network_session_parameters_set_simulation_kind(match, simulation_kind);
						network_session_parameters_set_game_variant(match, (const s_session_game_variant *)game_variant);
						s_session_id random_id;
						transport_get_random_bytes((long)sizeof(random_id), (byte *)&random_id);
						match->set_game_id(random_id.low, random_id.high);

						// Go on with gathering players.
						if (client->mode != _session_client_mode_hold)
							client->mode = _session_client_mode_hold;
						network_session_set_mode(party, _network_session_mode_matchmaking_gathering);
						result = true;
					}
					else
					{
						state->status = _matchmaking_status_hosting_failed;
						result = true;
					}
				}
			}
		}
	}
	return result;
}

// Lists the session's players in a summary. It packs occupied slots together.
// Every player starts at party index 0 with no level or rating.
static __forceinline void matchmaking_summary_add_players(const s_network_session_membership *membership,
	s_session_summary *roster)
{
	roster->player_count = 0;
	dword player_mask = membership->player_mask;
	for (long slot = 0; slot < MAXIMUM_PLAYERS_PER_SESSION; slot++)
	{
		if (player_mask & (1 << slot))
		{
			// The XUID spans user_id and the user_flags immediately after it.
			// Byte addressing keeps the stack layout of matchmaking_start.
			roster->player_users[roster->player_count] = *(const XUID *)((const byte *)(membership->players + slot)
				+ (long)offsetof(s_network_session_player, user_id));
			roster->hopper_levels[roster->player_count] = NONE;
			roster->hopper_ratings[roster->player_count] = NONE;
			roster->party_indices[roster->player_count] = 0;
			roster->player_count++;
		}
	}
}

// Begins matchmaking for the party. The first summary groups the whole party under one session ID and includes
// its clan ID if all players share one. Next the party host chooses whether to search or host.
// @retail 0x70280
void matchmaking_start(c_session_state_matchmaking *state)
{
	c_network_game_session *party = state->owner->party_session;
	const s_network_session_membership *membership = (const s_network_session_membership *)&party->membership_version;
	s_session_summary summary;
	memset(&summary, 0, sizeof(summary));
	matchmaking_summary_add_players(membership, &summary);
	summary.party_count = 1;
	const s_session_id *party_id = NULL;
	if (party->state && party->has_session_key)
		party_id = (const s_session_id *)&party->session_id_low;
	summary.party_session_ids[0] = *party_id;
	// The message writes the clan's XUID as three words.
	session_players_share_group(membership, (s_message_identity *)&summary.party_clan_ids[0], NULL, NULL);
	state->status = _matchmaking_status_inactive;
	if (party->is_session_host())
	{
		network_session_host_set_summary(party, &summary);
		network_session_set_mode(party, _network_session_mode_matchmaking_role_choice);
		state->status = _matchmaking_status_running;
	}
	else
	{
		if (network_session_parameters_set_summary(party, &summary) &&
			network_session_parameters_set_mode(party, _network_session_mode_matchmaking_role_choice))
			state->status = _matchmaking_status_running;
	}
}

/* Count the hosting turns that a machine skips because of a strict NAT. Each skipped turn starts another search.
   The counter resets when the configured limit allows a hosting turn.
   A NAT is a router that hides the machines behind it. A strict one lets few others reach them. */
long g_matchmaking_strict_nat_search_count;

/* Chooses whether to search for a match or host one and returns true when it starts either attempt.
   The party host has five seconds to collect player ratings. Once they are ready, it alternates
   between searching and hosting when possible. */
// @retail 0x70d60
bool matchmaking_update_role_choice(c_session_state_matchmaking *state)
{
	c_network_game_session *party = state->owner->party_session;
	bool result = false;
	matchmaking_leave_match_session(state);
	if (party->is_session_host() && state->status == _matchmaking_status_running)
	{
		if (!((s_matchmaking_setup *)state)->has_all_levels)
		{
			long started = state->enter_time;
			if (session_time_get() - started >= k_ratings_wait_time)
				state->status = _matchmaking_status_no_ratings;
		}
		if (state->status == _matchmaking_status_running && ((s_matchmaking_setup *)state)->has_all_levels)
		{
			bool should_search = false;
			// The one that began longer ago has its turn. The first turn is a search.
			if (!state->search_start_time ||
				network_clock_elapsed(state->search_start_time) >= network_clock_elapsed(state->hosting_start_time))
				should_search = true;
			if (!should_search)
			{
				bool is_strict_nat_restricted = g_network_configuration.is_strict_nat_restricted;
				if (((s_matchmaking_setup *)state)->player_limit == NONE)
					should_search = true;
				// Behind a strict NAT few machines can reach this one, so it searches several times in a row.
				if (!should_search && is_strict_nat_restricted && online_get_nat_type() == _online_nat_type_strict)
				{
					if (g_matchmaking_strict_nat_search_count++ < g_network_configuration.strict_nat_search_count)
						should_search = true;
					else
						g_matchmaking_strict_nat_search_count = 0;
				}
			}
			if (state->is_timing_search)
				state->is_timing_search = false;
			if (state->is_timing_hosting)
				state->is_timing_hosting = false;
			if (should_search)
				matchmaking_begin_search(state);
			else
				matchmaking_begin_hosting(state);
			result = true;
		}
	}
	return result;
}

/* This view of s_player_properties uses two 64-bit fields and an unsigned team byte.
   The field widths match the original's copy of the assigned properties, so they cut through the appearance
   and the clan name. Only the fields from team on are written here. */
struct s_match_player_properties
{
	word name[k_session_player_name_length];
	long appearance_colors;         /* the four colors of s_player_appearance */
	byte appearance_model_and_emblem[4];
	unsigned __int64 appearance_rest;
	unsigned __int64 clan_name_start; /* the first four characters */
	byte clan_name_rest_and_id[0x7c - 0x58];
	byte team;
	byte handicap_to_access_level[7]; /* handicap, levels, betrayal limit and access level, then two unused bytes */
	long matchmaking_list_index;
	short adjusted_level;
	short hopper_level;
	long hopper_rating;
};

// Gives the players of the match their teams, levels and ratings.
// The host matches players by identity because the team list and the session can use different slots.
// Each player gets the hopper index. Players absent from the list get NONE for the team, levels and rating.
// @retail 0x71ff0
void matchmaking_assign_teams(c_session_state_matchmaking *state, long hopper_index,
	const s_matchmaking_ratings *list, const long *team_indices)
{
	c_network_game_session *match = state->owner->match_session;
	for (long player = 0; player < MAXIMUM_PLAYERS_PER_SESSION; player++)
	{
		if (match->player_mask & (1 << player))
		{
			long adjusted_level = NONE;
			long hopper_level = NONE;
			long hopper_rating = NONE;
			long team_index = NONE;
			for (long i = 0; i < list->player_count; i++)
			{
				if (!memcmp(&match->players[player].user_id, &list->identities[i].words, sizeof(XUID)))
				{
					team_index = team_indices[i];
					adjusted_level = list->adjusted_levels[i];
					hopper_level = list->hopper_levels[i];
					hopper_rating = list->hopper_ratings[i];
					break;
				}
			}
			s_match_player_properties properties = *(s_match_player_properties *)match->players[player].assigned_properties;
			properties.team = (byte)team_index;
			properties.matchmaking_list_index = hopper_index;
			properties.hopper_rating = hopper_rating;
			properties.hopper_level = (short)hopper_level;
			properties.adjusted_level = (short)adjusted_level;
			network_session_host_set_player_properties(match, player, (const byte *)&properties);
		}
	}
}

// Counts down to the start of the match and returns true when the host switches the match to in-game mode.
// The countdown begins once the roster and host are ready and restarts if either stops being ready.
// The host rounds the displayed seconds up.
// At zero the host sets the match's mode to in-game if matchmaking is still running.
// @retail 0x72700
bool c_session_state_start_match::update()
{
	s_session_owner *session_owner = owner;
	c_network_game_session *party = session_owner->party_session;
	c_network_game_session *match = session_owner->match_session;
	bool result = leave_ended_sessions();
	if (!result && !session_owner->state_change_pending && SESSION_STATE_IS_LIVE(match->state))
	{
		if (match->session_mode == _network_session_mode_in_game)
		{
			session_owner_request_state(session_owner, _session_manager_state_in_match, 0, 0);
			status = _matchmaking_status_match_started;
		}
		else if (match->session_mode == _network_session_mode_start_game ||
			match->session_mode == _network_session_mode_start_game_alternate)
		{
			// Only the match host can start the countdown.
			bool ready = network_session_build_game_roster(match) && network_session_host_settle_hosting(match,
				&has_attempted_handoff);
			if (ready)
			{
				if (!countdown_start_time)
					countdown_start_time = network_clock_now();
				long remaining_raw = k_match_countdown_time - network_clock_elapsed(countdown_start_time);
				long remaining = remaining_raw < 0 ? 0 : remaining_raw;
				// The host takes the lead before announcing the remaining seconds.
				network_session_host_become_leader(match);
				network_session_request_countdown_change(match, true,
					(remaining + k_milliseconds_per_second - 1) / k_milliseconds_per_second, _countdown_delay_none, NULL);
				ready = remaining == 0;
			}
			else
				countdown_start_time = 0;
			// If matchmaking stops before play, this machine leaves both sessions.
			if (status == _matchmaking_status_running)
			{
				if (ready)
				{
					network_session_set_mode(match, _network_session_mode_in_game);
					result = true;
				}
			}
			else
			{
				c_network_game_session *current_party = session_owner->party_session;
				match->leave(false);
				current_party->leave(false);
			}
		}
		else if (match->session_mode == _network_session_mode_post_game)
		{
			session_owner_request_state(session_owner, _session_manager_state_post_match, 0, 0);
			status = _matchmaking_status_match_started;
		}
		else
		{
			session_owner_request_state(session_owner, _session_manager_state_pre_game, 0, 0);
			status = _matchmaking_status_inactive;
		}
	}
	// The party host reports match progress to the lobby.
	if (party->is_session_host())
		network_session_host_set_lobby_status_code(party, status);
	return result;
}

// Tries to start the party's own game or begin matchmaking at zero and always returns false.
// The host makes this decision. For its own game the party waits at one second until every machine
// has the map ready. Matchmaking starts only if the party is online and eligible for the hopper.
// @retail 0x6e410
bool c_session_state_pre_game::start_when_countdown_ends()
{
	c_network_game_session *party = owner->party_session;
	long countdown = session_get_countdown(party);
	if (!countdown)
	{
		long lobby_mode = NONE;
		if (SESSION_STATE_IS_LIVE(party->state))
			lobby_mode = party->lobby_mode;
		if (lobby_mode > _party_purpose_own_game)
		{
			network_session_stop_countdown(party);
			if (party->network_type == _network_session_type_online)
			{
				long hopper_index = NONE;
				if (SESSION_STATE_IS_LIVE(party->state))
					hopper_index = party->matchmaking_list_index;
				if (!network_session_check_hopper_eligibility(party, hopper_index))
					matchmaking_start(matchmaking);
			}
		}
		else
		{
			if (network_session_members_ready(party, NULL))
				network_session_set_mode(party, _network_session_mode_start_game);
			else
				network_session_request_countdown_change(party, true, 1, _countdown_delay_by_machines, 0);
		}
	}
	return false;
}

// Gives how the machines share the simulation of a game type (e_session_simulation_kind). The multiplayer game types
// named here are distributed: the host decides and the others predict. In all others every machine runs the whole
// game in step. Matchmaking asks for each match, and the lobby unless it plays offline.
// @retail 0x161c90
long game_variant_get_simulation_kind(s_game_variant const *variant)
{
	long result = _session_simulation_synchronous;

	switch (variant->engine_type)
	{
	case _match_engine_capture_the_flag:
	case _match_engine_slayer:
	case _match_engine_oddball:
	case _match_engine_king_of_the_hill:
	case _match_engine_juggernaut:
	case _match_engine_territories:
	case _match_engine_assault:
		result = _session_simulation_distributed;
		break;
	default:
		break;
	}
	return result;
}
