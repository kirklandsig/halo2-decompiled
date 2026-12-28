// @flags /O2 /Ob1 /Gr
// Matchmaking moves the party's players into a match while keeping the party session alive.
// c_session_state_matchmaking::update calls one of the three update functions here, by the mode of the party.
// For a match that the party host found, matchmaking_update_party_transfer comes first. The party host tracks
// the transfer while the others follow. Then matchmaking_update_joined_wait waits for the start.
// In both steps the party host resumes the search if the match falls through.
// For a match that the party host opened, matchmaking_update_match_start requests the start.
// Each machine enters the game or the postgame screen according to the match's mode.

#include "base_definitions.h"
#include "session_states.h"
#include "network_configuration_records.h"
#include <xtl.h>
#include <string.h>
#include "matchmaking_join.h"
#include "network_session_host_and_peers.h"
#include "online_session_search.h"
#include "network_session_codecs.h"

long network_clock_elapsed(long start_time);

enum
{
	k_unused_reservation_timeout = 0
};

/* Tells whether the session is live and names a match for its members to join. */
PRIVATE inline bool network_session_has_join_target(c_network_game_session *session)
{
	bool has_target = false;
	if (SESSION_STATE_IS_LIVE(session->state) && session->has_join_destination)
	{
		has_target = true;
	}
	return has_target;
}

// Requests entry to the party host's chosen match for the players on this machine.
// The party must be live and have a destination. Any open match must have a session key
// so the machine can compare its ID with the destination. The machine closes any other match first.
// It skips the request if it is already in the chosen match or has no local players.
// The party must have a session key when the machine copies its ID into the request.
// The party host arranges places for the whole party, so followers leave their levels and ratings at NONE.
// @retail 0x71e00
void matchmaking_follow_party_host(c_session_state *context)
{
	c_network_game_session *party = context->owner->party_session;
	c_network_game_session *match = context->owner->match_session;
	s_session_join_destination destination;

	// The party state is tested twice to match the original's code.
	if (session_state_is_live(party) && network_session_has_join_target(party))
	{
		long match_state = match->state;
		memcpy(&destination, &party->join_destination, sizeof(party->join_destination));

		// The machine leaves any other match and skips joining if already in the target match.
		if (match_state != _network_session_state_none)
		{
			const s_session_id *match_id = NULL;
			if (match->has_session_key)
				match_id = (const s_session_id *)&match->session_id_low;
			if (memcmp(match_id, destination.session_id, sizeof(s_session_id)) != 0)
				network_session_close(match);
			if (match->state != _network_session_state_none)
				goto skip_join;
		}

		// Only players on this machine travel in the join request.
		{
			long local_count = 0;
			s_message_identity identities[MAXIMUM_PLAYERS_PER_MACHINE];
			long ratings[MAXIMUM_PLAYERS_PER_MACHINE];
			long levels[MAXIMUM_PLAYERS_PER_MACHINE];
			long player_index = 0;
			do
			{
				if (party->player_mask & (1 << player_index))
				{
					// The local member index is read for each occupied slot to match the original's code.
					long local_member = *(const volatile long *)&party->local_member_index;
					if (party->players[player_index].member_index == local_member)
					{
						identities[local_count] = *(const s_message_identity *)&party->players[player_index].user_id;
						levels[local_count] = NONE;
						ratings[local_count] = NONE;
						local_count++;
					}
				}
				player_index++;
			} while (player_index < MAXIMUM_PLAYERS_PER_SESSION);

			// The host finds the party's reserved places by player ID.
			if (local_count > 0)
			{
				const s_session_id *party_id = NULL;
				if (party->state != _network_session_state_none && party->has_session_key)
					party_id = (const s_session_id *)&party->session_id_low;
				s_session_id party_id_copy = *party_id;
				network_session_join(match, _network_session_type_online, destination.uses_local_addresses,
					(const XNKID *)destination.session_id, (const XNKEY *)destination.session_key,
					(const s_session_member_identity *)destination.host_address, local_count,
					(const XUID *)identities, levels, ratings, false, k_unused_reservation_timeout,
					&party_id_copy, NULL);
			}
		}
	skip_join:
		;
	}
}

// The pragma keeps the calls in the next function out of line, as in the original.
#pragma inline_depth(0)
// Starts the match that the party host opened and takes this machine into it.
// Returns true when this machine requests entry to the game or its postgame screen, asks the match
// to start or reports that the party host has lost control of the match.
// A request to join the party host's match session alone leaves the result false.
// A match that is starting or in play leads to the game. A finished match leads to the postgame screen.
// If there is nothing to enter and no change of state is pending, the party host asks the match to start.
// This machine must host the match too, or matchmaking ends. Other party members keep following
// the party host while they wait.
// @retail 0x71d70
bool __stdcall matchmaking_update_match_start(c_session_state_matchmaking *state)
{
	// Taking the address keeps the state argument on the stack in the original compiler.
	c_session_state_matchmaking *const *state_reference = &state;
	s_session_owner *session_owner = (*state_reference)->owner;
	c_network_game_session *party = session_owner->party_session;
	c_network_game_session *match = session_owner->match_session;
	bool advanced = matchmaking_enter_started_match(state);
	if (!advanced && !session_owner->state_change_pending)
	{
		long party_state = party->state;
		if (SESSION_STATE_IS_HOSTING(party_state))
		{
			if (match->is_session_host())
				network_session_set_mode(match, _network_session_mode_start_game);
			else
				state->status = _matchmaking_status_match_host_lost;
			advanced = true;
		}
		else
		{
			// Never read. The original keeps this copy on its stack wherever a host test fails.
			volatile long unused_state = party_state;
			matchmaking_follow_party_host(state);
		}
	}
	return advanced;
}
#pragma inline_depth(255)

// Moves the rest of the party into the match that the party host has joined.
// Returns true when the party host switches to waiting for the match to start or resumes searching.
// The party host waits for every party player to appear in the match roster. The others follow the party host.
// If the match disappears or the transfer times out, the host resumes searching.
// If the active search still has a result for this match with a measured round trip time,
// the host marks it as seen so the search skips it.
// @retail 0x712d0
bool matchmaking_update_party_transfer(c_session_state_matchmaking *state)
{
	bool advanced = false;
	s_session_owner *session_owner = state->owner;
	c_network_game_session *party = session_owner->party_session;
	c_network_game_session *match = session_owner->match_session;
	if (party->session_mode == _network_session_mode_matchmaking_party_transfer)
	{
		if (party->is_session_host())
		{
			if (match->state == _network_session_state_none)
			{
				// The search record (s_session_search) starts at is_search_active in the matchmaking state, which
				// also holds the chosen session as bytes, hence the casts.
				if (state->is_search_active)
					session_search_mark_session((s_session_search *)&state->is_search_active,
						(const s_search_session *)state->selected_session);
				network_session_set_mode(party, _network_session_mode_matchmaking_search);
				advanced = true;
			}
			else if (network_session_all_players_in_other_session(party, match))
			{
				network_session_set_mode(party, _network_session_mode_matchmaking_joined_wait);
				advanced = true;
			}
			else if (network_clock_elapsed(state->transfer_start_time) > g_network_configuration.match_transfer_time)
			{
				if (state->is_search_active)
					session_search_mark_session((s_session_search *)&state->is_search_active,
						(const s_search_session *)state->selected_session);
				network_session_set_mode(party, _network_session_mode_matchmaking_search);
				advanced = true;
			}
		}
		else
			matchmaking_follow_party_host(state);
	}
	return advanced;
}

// Waits for another host to start the match and returns true on a request to enter the game or its
// postgame screen, or on a change of match or party mode.
// If this machine becomes the match host, it puts the match in departure mode, which asks the members
// to leave it, unless the match is already departing, disbanding or changing hosts.
// The party session survives, and the party host resumes the search on departure or loss of the match.
// @retail 0x71390
bool __stdcall matchmaking_update_joined_wait(c_session_state_matchmaking *state)
{
	s_session_owner *session_owner = state->owner;
	c_network_game_session *party = session_owner->party_session;
	// This is the match, except in the branch below that runs when the match is gone.
	c_network_game_session *session = session_owner->match_session;
	bool advanced = false;
	if (party->session_mode == _network_session_mode_matchmaking_joined_wait)
	{
		advanced = matchmaking_enter_started_match(state);
		if (!advanced && !session_owner->state_change_pending)
		{
			if (session->state == _network_session_state_none)
			{
				// With the match gone, only the party host can restart the search. The local stands for the party from here.
				session = party;
				if (session->is_session_host())
				{
					if (state->is_search_active)
						session_search_mark_session((s_session_search *)&state->is_search_active,
							(const s_search_session *)state->selected_session);
					network_session_set_mode(session, _network_session_mode_matchmaking_search);
					advanced = true;
				}
				else
					matchmaking_follow_party_host(state);
			}
			else
			{
				if (session->is_session_host() && session->session_mode != _network_session_mode_match_departure &&
					!network_session_is_ending_or_moving(session))
				{
					network_session_set_mode(session, _network_session_mode_match_departure);
					advanced = true;
				}
				if (party->is_session_host() && session->session_mode == _network_session_mode_match_departure)
				{
					network_session_set_mode(party, _network_session_mode_matchmaking_search);
					advanced = true;
				}
			}
		}
	}
	return advanced;
}
