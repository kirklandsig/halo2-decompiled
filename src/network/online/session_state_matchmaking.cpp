// @flags /O2 /Ob1 /Gr
/* Matchmaking uses the party session to choose between joining another match and hosting one.
   The party host checks eligibility and reports the matchmaking status to the other machines. */

#include "base_definitions.h"
#include "session_states.h"
#include <string.h>
#include "matchmaking_player_levels.h"
#include "online_session_search.h"
#include "session_local_users.h"
#include "network_session_host_and_peers.h"
#include "matchmaking_search.h"
#include "matchmaking_join.h"
#include "matchmaking_gather.h"
#include "network_session_leave_query.h"

/* Runs the matchmaking step that the party's mode selects. Losing the party takes the manager to
   the no-session state. A failed or stopped search takes it back to pre-game.
   A true result asks the manager for another update. Pending state changes take priority. */
// @retail 0x706f0
bool c_session_state_matchmaking::update()
{
	bool update_again = false;
	s_session_owner *session_owner = owner;
	c_network_game_session *party = session_owner->party_session;
	c_network_game_session *match = session_owner->match_session;
	long party_state_or_mode = party->state;
	if (!party_state_or_mode || network_session_has_begun_leaving(party))
	{
		session_owner_request_state(session_owner, _session_manager_state_none, 0, 0);
		status = _matchmaking_status_inactive;
		goto local_done;
	}

	/* The host of the party sets up the search and watches for what ends it. */
	if (party->is_session_host())
	{
		// Each check can end matchmaking. Keep the first status that stops the search.
		if (status == _matchmaking_status_running && !was_host_on_enter)
			status = _matchmaking_status_party_host_changed;
		if (status == _matchmaking_status_running && !is_setup_done)
			matchmaking_setup_search(this);
		if (status == _matchmaking_status_running)
			matchmaking_update_player_levels(this);
		if (status == _matchmaking_status_running && SESSION_STATE_IS_LIVE(match->state))
		{
			/* A failed map copy in the match ends the search only if that machine belongs to this party. */
			for (long member_index = 0; member_index < match->member_count; member_index++)
			{
				if (match->members[member_index].properties.map_load_status == _map_load_status_failed &&
					network_session_find_member(party,
						&match->members[member_index].identity) != NONE)
					status = _matchmaking_status_map_copy_failed;
			}
		}
		if (status == _matchmaking_status_running)
		{
			/* A hopper is a matchmaking playlist. The eligibility check returns zero if the party
			   qualifies and a nonzero refusal code otherwise. */
			long hopper_index = NONE;
			if (SESSION_STATE_IS_LIVE(party->state))
				hopper_index = party->hopper_index;
			if (network_session_check_hopper_eligibility(party, hopper_index))
				status = _matchmaking_status_not_eligible;
		}
		if (status == _matchmaking_status_running)
			matchmaking_check_stop_request(this);
	}

	/* A search under way goes on even if one of the checks above has just ended matchmaking. So does this machine's
	   registration for the online round, the match registered with the online service.
	   Only the step of the party's mode below needs a status of running. */

	// is_search_active is the first byte of the embedded s_session_search.
	if (is_search_active)
		session_search_update((s_session_search *)&is_search_active);
	matchmaking_update_round_registration(this);

	if (status == _matchmaking_status_running)
	{
		switch (party->session_mode)
		{
		case _network_session_mode_matchmaking_role_choice:
			update_again = matchmaking_update_role_choice(this);
			break;
		case _network_session_mode_matchmaking_search:
			update_again = matchmaking_update_search(this);
			break;
		case _network_session_mode_matchmaking_joining:
			update_again = matchmaking_update_joining(this);
			break;
		case _network_session_mode_matchmaking_party_transfer:
			update_again = matchmaking_update_party_transfer(this);
			break;
		case _network_session_mode_matchmaking_joined_wait:
			update_again = matchmaking_update_joined_wait(this);
			break;
		case _network_session_mode_matchmaking_hosting:
			update_again = matchmaking_update_hosting(this);
			break;
		case _network_session_mode_matchmaking_gathering:
			update_again = matchmaking_update_gathering(this);
			break;
		case _network_session_mode_matchmaking_match_start:
			update_again = matchmaking_update_match_start(this);
			break;
		default:
			status = _matchmaking_status_inactive;
			break;
		}
	}


	/* Read the mode again after the step. Joining, transferring and waiting can all send the
	   party back to the same search if the match falls through. */
	party_state_or_mode = party->session_mode;
	if (party_state_or_mode != _network_session_mode_matchmaking_search && party_state_or_mode != _network_session_mode_matchmaking_joining &&
		party_state_or_mode != _network_session_mode_matchmaking_party_transfer &&
		party_state_or_mode != _network_session_mode_matchmaking_joined_wait && is_search_active)
		session_search_stop(&is_search_active);

	/* Only the party host sets lobby mode when matchmaking ends without a match. */

	// On success, matchmaking_enter_started_match has already requested the next manager state.
	if (status != _matchmaking_status_running && status != _matchmaking_status_match_started)
	{
		if (party->is_session_host())
			network_session_set_mode(party, _network_session_mode_lobby);
		session_owner_request_state(session_owner, _session_manager_state_pre_game, 0, 0);
		update_again = true;
	}
	if (party->is_session_host())
		network_session_host_set_lobby_status_code(party, status);
local_done:
	return update_again;
}
