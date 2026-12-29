// @flags /O2 /Ob1 /Gr
/* The host decides whether to keep gathering players, start the match or choose between hosting and searching again.
   Start at matchmaking_update_gathering. It checks the roster against the selected hopper (a matchmaking playlist)
   and publishes the time left to join or start. The other members of the party follow the party host. */

#include "matchmaking_progress.h"
#include "base_definitions.h"
#include "session_states.h"
#include "network_configuration_records.h"
#include "globals.h"
#include "simulation_event_dispatch_and_controls.h"
#include <xtl.h>
#include <string.h>
#include "matchmaking_gather.h"
#include "matchmaking_join.h"
#include "matchmaking_hopper.h"
#include "matchmaking_hopper_list.h"
#include "network_session_codecs.h"
#include "network_session_host_and_peers.h"
#include "network_session_client.h"
#include "online_session_and_ratings.h"
#include "party_and_match_sessions.h"
#include "team_balancing.h"
#include "network_session_summary.h"

#define k_milliseconds_per_second 1000

/* Returns the milliseconds since a time on the network clock. */
static inline long network_session_time_since(long time)
{
	return time_now() - time;
}

/* Advances matchmaking while players gather and returns true to request another update, even on failure.
   The host waits for a complete roster, the start delay and every machine's map. It then waits for
   every machine to register for the online round before assigning teams and starting the match.
   A timeout or failed team assignment sends the party back to the choice between hosting and searching. */
// @retail 0x71730
bool __stdcall matchmaking_update_gathering(c_session_state_matchmaking *state)
{
	bool update_again = false;
	s_session_owner *owner = state->owner;
	c_network_game_session *party = owner->party_session;
	c_network_game_session *match = owner->match_session;

	if (party->session_mode == _network_session_mode_matchmaking_gathering)
	{
		/* Non-hosts follow the party host. Losing host status on the match aborts matchmaking. */
		if (!party->is_session_host())
			matchmaking_follow_party_host(state);
		else if (!match->is_session_host())
		{
			state->status = _matchmaking_status_match_host_lost;
			update_again = true;
		}
		else
		{
			long hopper_index = match->get_hopper_index();
			s_matchmaking_hopper *hopper = matchmaking_hopper_get(hopper_index);
			s_session_summary const *summary = (s_session_summary const *)match->get_roster_summary();
			long hosting_ms = network_session_time_since(state->hosting_start_time);
			c_session_client *client = owner->client;
			bool start_over = false;
			bool ready_to_start = false;
			bool can_keep_gathering = false;
			s_matchmaking_progress progress;
			s_matchmaking_ratings ratings;

			progress.kind = _matchmaking_progress_none;
			progress.search_step = 0;
			progress.maximum_search_step = 0;
			progress.valid_result_count = 0;
			progress.public_player_count = 0;
			progress.remaining_gather_time = 0;
			progress.remaining_start_time = 0;
			/* Only a new high in player count restarts the gather and start timers. */
			if (match->player_count > state->peak_player_count)
			{
				state->peak_player_count = match->player_count;
				state->peak_player_time = time_now();
			}
			long since_peak_ms = network_session_time_since(state->peak_player_time);

			/* Gathering can go on if the roster fits the hopper. Uneven teams rule it out only in a full match. */
			if (!hopper)
			{
				state->status = _matchmaking_status_not_eligible;
				update_again = true;
			}
			else if (!summary)
			{
				state->status = _matchmaking_status_not_eligible;
				update_again = true;
			}
			else if (matchmaking_session_rate_players(match, &ratings) &&
				(ratings.imbalance <= matchmaking_hopper_get_maximum_imbalance(hopper) ||
				summary->player_count != network_session_get_maximum_players(match)))
			{
				can_keep_gathering = true;
			}

			if (!can_keep_gathering)
			{
				if (state->status == _matchmaking_status_running)
					start_over = true;
			}
			else
			{
				/* Requests from other parties collect for a while, so the host can choose among them. Until then the
				   client holds them (_session_client_mode_hold, zero). */
				if (!client->mode && (hosting_ms > g_network_configuration.admission_wait_time * k_milliseconds_per_second ||
					client->request_count > g_network_configuration.pending_request_count))
					client->mode = _session_client_mode_admit;

				/* Start by checking the roster. Later checks can still rule out a start.
				   The whole party must be in the match. The roster summary can list players who have yet
				   to join, so the host checks both the player count and the identity of every listed player. */
				ready_to_start = true;
				if (!network_session_all_players_in_other_session(party, match))
					ready_to_start = false;
				// A nonzero mask lists the party sizes that can fill a missing team.
				else if (ratings.group_mask)
					ready_to_start = false;
				else if (match->player_count != summary->player_count)
					ready_to_start = false;
				else
				{
					long joined = 0;

					for (long i = 0; i < summary->player_count; i++)
					{
						if (network_session_find_player(match, &summary->player_users[i]) != NONE)
							joined++;
					}
					if (joined != summary->player_count)
						ready_to_start = false;
					else
					{
						long start_delay_ms = matchmaking_hopper_get_start_delay(hopper, match->player_count);

						// A player count outside the hopper's limits has no start time.
						// matchmaking_progress_set_waiting_to_start clamps the remaining time to 0 through 1023 seconds.
						if (start_delay_ms == k_matchmaking_hopper_no_start || start_delay_ms > since_peak_ms)
						{
							ready_to_start = false;
							matchmaking_progress_set_waiting_to_start(&progress, (start_delay_ms - since_peak_ms) / k_milliseconds_per_second);
						}
						if (ready_to_start && matchmaking_hopper_has_teams(hopper) &&
							ratings.imbalance > matchmaking_hopper_get_maximum_imbalance(hopper))
							ready_to_start = false;
						if (ready_to_start)
						{
							dword unready;

							if (!network_session_members_ready(match, &unready))
							{
								ready_to_start = false;
								progress.search_step = 0;
								progress.maximum_search_step = 0;
								progress.valid_result_count = 0;
								progress.public_player_count = 0;
								progress.remaining_gather_time = 0;
								progress.remaining_start_time = 0;
								progress.kind = _matchmaking_progress_waiting_for_members;
							}
						}
					}
				}

				/* Once the roster, the start delay and the maps are ready, the host issues a round ID, stops admitting
				   players and waits for every machine to register for the online round. If the match loses readiness
				   after receiving the ID, the host starts over. */
				if (!ready_to_start)
				{
					if (session_state_is_live(match) && match->has_round_id)
						start_over = true;
				}
				else
				{
					if (!(session_state_is_live(match) && match->has_round_id))
					{
						unsigned __int64 id;

						online_round_create_id(&id);
						network_session_host_set_round_id(match, (s_session_id const *)&id);
					}
					if (client->mode != _session_client_mode_refuse)
						client->mode = _session_client_mode_refuse;
					ready_to_start = matchmaking_is_round_registered(state);
					if (ready_to_start)
					{
						long team_indices[MAXIMUM_PLAYERS_PER_SESSION];
						bool balanced = false;

						if (matchmaking_hopper_has_teams(hopper))
						{
							long imbalance;

							/* The first attempt keeps parties together.
							   Only unrestricted hoppers allow a second
							   attempt with individual players.
							   The final true lets balance_teams try swaps to balance
							   team sizes first, then player levels. */
							if (balance_teams_by_count(matchmaking_hopper_get_team_count(hopper),
									matchmaking_hopper_maximum_team_size(hopper), matchmaking_hopper_has_party_teams(hopper),
									matchmaking_hopper_minimum_party_team(hopper), matchmaking_hopper_maximum_party_team(hopper),
									true, ratings.player_count, ratings.party_indices, &imbalance) &&
								imbalance <= matchmaking_hopper_get_maximum_imbalance(hopper) &&
								balance_teams(matchmaking_hopper_get_team_count(hopper),
									matchmaking_hopper_maximum_team_size(hopper), matchmaking_hopper_has_party_teams(hopper),
									matchmaking_hopper_minimum_party_team(hopper), matchmaking_hopper_maximum_party_team(hopper),
									true, ratings.player_count, ratings.party_indices, ratings.hopper_levels, true, team_indices))
								balanced = true;
							else if (!matchmaking_hopper_is_party_limited(hopper) &&
								balance_teams_by_count(matchmaking_hopper_get_team_count(hopper),
									matchmaking_hopper_maximum_team_size(hopper), matchmaking_hopper_has_party_teams(hopper),
									matchmaking_hopper_minimum_party_team(hopper), matchmaking_hopper_maximum_party_team(hopper),
									false, ratings.player_count, ratings.party_indices, &imbalance) &&
								imbalance <= matchmaking_hopper_get_maximum_imbalance(hopper) &&
								balance_teams(matchmaking_hopper_get_team_count(hopper),
									matchmaking_hopper_maximum_team_size(hopper), matchmaking_hopper_has_party_teams(hopper),
									matchmaking_hopper_minimum_party_team(hopper), matchmaking_hopper_maximum_party_team(hopper),
									false, ratings.player_count, ratings.party_indices, ratings.hopper_levels, true, team_indices))
								balanced = true;
						}
						else
						{
							/* Without teams, each player gets an index of their own. */
							for (long i = 0; i < ratings.player_count; i++)
								team_indices[i] = i;
							balanced = true;
						}
						if (balanced)
							matchmaking_assign_teams(state, hopper_index, &ratings, team_indices);
						else
						{
							ready_to_start = false;
							start_over = true;
						}
					}
				}
			}

			if (!ready_to_start)
			{
				/* The timeout still reads the hopper if the lookup returned NULL. */
				if (hopper->gather_time_limit_milliseconds + state->extra_gather_time <= since_peak_ms)
					start_over = true;
				else
				{
					/* The start delay and the wait for the maps take precedence over the time left to gather. */
					if (!progress.kind)
						matchmaking_progress_set_gathering(&progress,
							(hopper->gather_time_limit_milliseconds + state->extra_gather_time - since_peak_ms) / k_milliseconds_per_second);
					network_session_host_set_matchmaking_progress(match, &progress);
				}
			}
			if (ready_to_start)
			{
				network_session_set_mode(party, _network_session_mode_matchmaking_match_start);
				update_again = true;
			}
			if (start_over)
			{
				if (client->mode != _session_client_mode_refuse)
					client->mode = _session_client_mode_refuse;
				network_session_set_mode(party, _network_session_mode_matchmaking_role_choice);
				update_again = true;
			}
		}
	}
	return update_again;
}
