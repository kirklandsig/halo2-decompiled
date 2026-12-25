// @flags /O2 /Ob1 /Gr
/* While a match fills up, the host checks the roster against the selected hopper and publishes
   the time left to join or start. The other members of the party follow their leader. */

#include "session_property_value.h"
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

#define k_milliseconds_per_second 1000

enum
{
	_session_mode_matchmaking_choose_role = 6,
	_session_mode_matchmaking_gathering = 11,
	_session_mode_matchmaking_starting = 12,
	_matchmaking_mode_active = 3,
	_matchmaking_mode_gather_error = 7,
	_matchmaking_mode_lost_match_host = 14,
	_session_client_mode_rejecting = 1,
	_session_client_mode_admitting = 2,
	_matchmaking_progress_none = 0,
	_matchmaking_progress_waiting_for_members = 4,
	k_matchmaking_start_delay_disallowed = 0x7fffffff
};

struct s_match_player_list;

/* The host reports up to 1023 seconds left to gather players (kind 2) or start (kind 3).
   Kind 4 means the host is waiting for all members to have the map ready. */
/* The published roster can include players who have yet to join the match session. */
struct s_session_player_summary
{
	byte unknown000[0x184];
	long player_count;
	dword players[MAXIMUM_PLAYERS_PER_SESSION][3];
};

/* The network clock measures both waits in milliseconds. */
static inline long network_session_time_since(long time)
{
	return time_now() - time;
}

/* While gathering players, the host waits for the roster and round registration before assigning
   teams. A ready match advances to starting. A timeout or failed team assignment sends the party
   back to role choice to search or host again. */
// @retail 0x71730
bool __stdcall matchmaking_update_gathering(c_session_state_matchmaking *state)
{
	bool result = false;
	s_session_owner *owner = state->owner;
	c_network_game_session *party_session = owner->session_a;
	c_network_game_session *match_session = owner->session_b;

	if (party_session->session_mode == _session_mode_matchmaking_gathering)
	{
		/* Non-hosts follow the party leader. Losing host status on the match aborts matchmaking. */
		if (!party_session->is_session_host())
			matchmaking_follow_leader(state);
		else if (!match_session->is_session_host())
		{
			state->mode = _matchmaking_mode_lost_match_host;
			result = true;
		}
		else
		{
			long hopper_index = match_session->get_hopper_index();
			s_matchmaking_hopper *variant = matchmaking_hopper_get(hopper_index);
			s_session_player_summary const *summary = (s_session_player_summary const *)match_session->get_roster_summary();
			long elapsed = network_session_time_since(state->hosting_start_time);
			c_session_client *client = owner->client;
			bool leave = false;
			bool ready = false;
			bool valid = false;
			s_session_property_value property;
			s_matchmaking_ratings ratings;

			property.kind = _matchmaking_progress_none;
			property.search_step = 0;
			property.maximum_search_step = 0;
			property.valid_result_count = 0;
			property.public_player_count = 0;
			property.remaining_gather_time = 0;
			property.remaining_start_time = 0;
			/* Only a new high in player count restarts the gather and start timers. */
			if (match_session->player_count > state->last_player_count)
			{
				state->last_player_count = match_session->player_count;
				state->last_player_time = time_now();
			}
			long waited = network_session_time_since(state->last_player_time);

			if (!variant)
			{
				state->mode = _matchmaking_mode_gather_error;
				result = true;
			}
			else if (!summary)
			{
				state->mode = _matchmaking_mode_gather_error;
				result = true;
			}
			else if (matchmaking_session_rate_players(match_session, &ratings) &&
				(ratings.imbalance <= matchmaking_hopper_get_maximum_imbalance(variant) ||
				summary->player_count != network_session_get_maximum_players(match_session)))
			{
				valid = true;
			}

			if (!valid)
			{
				if (state->mode == _matchmaking_mode_active)
					leave = true;
			}
			else
			{
				/* Start admitting queued join requests after the initial delay or pending request limit. */
				if (!client->mode && (elapsed > g_network_configuration.admission_wait_time * k_milliseconds_per_second ||
					client->request_count > g_network_configuration.pending_request_count))
					client->mode = _session_client_mode_admitting;

				/* The match must include the whole party and every listed player. */
				ready = true;
				if (!network_session_players_match(party_session, match_session))
					ready = false;
				else if (ratings.group_mask)
					ready = false;
				else if (match_session->player_count != summary->player_count)
					ready = false;
				else
				{
					long found = 0;

					for (long i = 0; i < summary->player_count; i++)
					{
						if (network_session_find_player(match_session, summary->players[i]) != NONE)
							found++;
					}
					if (found != summary->player_count)
						ready = false;
					else
					{
						/* Check the player-count start delay, team balance and member map readiness. */
						long start_delay = matchmaking_hopper_get_start_delay(variant, match_session->player_count);

						if (start_delay == k_matchmaking_start_delay_disallowed || start_delay > waited)
						{
							ready = false;
							session_property_value_set_kind3(&property, (start_delay - waited) / k_milliseconds_per_second);
						}
						if (ready && matchmaking_hopper_has_teams(variant) && ratings.imbalance > matchmaking_hopper_get_maximum_imbalance(variant))
							ready = false;
						if (ready)
						{
							dword unready_member_mask;

							if (!network_session_members_ready(match_session, &unready_member_mask))
							{
								ready = false;
								property.search_step = 0;
								property.maximum_search_step = 0;
								property.valid_result_count = 0;
								property.public_player_count = 0;
								property.remaining_gather_time = 0;
								property.remaining_start_time = 0;
								property.kind = _matchmaking_progress_waiting_for_members;
							}
						}
					}
				}

				/* Once ready, create a round ID, close admission and assign teams after registration. */
				if (!ready)
				{
					/* If the match loses readiness after receiving a round ID, the host starts over. */
					if (session_state_is_live(match_session) && match_session->has_round_id)
						leave = true;
				}
				else
				{
					if (!(session_state_is_live(match_session) && match_session->has_round_id))
					{
						unsigned __int64 round_id;

						online_round_create_id(&round_id);
						network_session_host_set_round_id(match_session, (s_session_id const *)&round_id);
					}
					if (client->mode != _session_client_mode_rejecting)
						client->mode = _session_client_mode_rejecting;
					ready = matchmaking_is_round_registered(state);
					if (ready)
					{
						long team_indices[MAXIMUM_PLAYERS_PER_SESSION];
						bool balanced = false;

						if (matchmaking_hopper_has_teams(variant))
						{
							long imbalance;

							/* The first attempt keeps parties together.
							   Only unrestricted hoppers allow a second
							   attempt with individual players. */
							if (balance_teams_by_count(matchmaking_hopper_get_team_count(variant),
									matchmaking_hopper_maximum_team_size(variant), matchmaking_hopper_has_party_teams(variant), matchmaking_hopper_minimum_party_team(variant),
									matchmaking_hopper_maximum_party_team(variant), true, ratings.player_count, ratings.machine_indices, &imbalance) &&
								imbalance <= matchmaking_hopper_get_maximum_imbalance(variant) &&
								balance_teams(matchmaking_hopper_get_team_count(variant), matchmaking_hopper_maximum_team_size(variant), matchmaking_hopper_has_party_teams(variant),
									matchmaking_hopper_minimum_party_team(variant), matchmaking_hopper_maximum_party_team(variant), true, ratings.player_count,
									ratings.machine_indices, ratings.hopper_levels, true, team_indices))
								balanced = true;
							else if (!matchmaking_hopper_is_party_limited(variant) &&
								balance_teams_by_count(matchmaking_hopper_get_team_count(variant),
									matchmaking_hopper_maximum_team_size(variant), matchmaking_hopper_has_party_teams(variant), matchmaking_hopper_minimum_party_team(variant),
									matchmaking_hopper_maximum_party_team(variant), false, ratings.player_count, ratings.machine_indices, &imbalance) &&
								imbalance <= matchmaking_hopper_get_maximum_imbalance(variant) &&
								balance_teams(matchmaking_hopper_get_team_count(variant), matchmaking_hopper_maximum_team_size(variant), matchmaking_hopper_has_party_teams(variant),
									matchmaking_hopper_minimum_party_team(variant), matchmaking_hopper_maximum_party_team(variant), false, ratings.player_count,
									ratings.machine_indices, ratings.hopper_levels, true, team_indices))
								balanced = true;
						}
						else
						{
							for (long i = 0; i < ratings.player_count; i++)
								team_indices[i] = i;
							balanced = true;
						}
						if (balanced)
							matchmaking_assign_teams(state, hopper_index, (s_match_player_list const *)&ratings, team_indices);
						else
						{
							ready = false;
							leave = true;
						}
					}
				}
			}

			/* Publish remaining gather time or leave on timeout, then apply any mode change. */
			if (!ready)
			{
				/* The timeout still reads the hopper if the lookup returned NULL. */
				if (variant->gather_time_limit_milliseconds + state->extra_wait <= waited)
					leave = true;
				else
				{
					if (!property.kind)
						session_property_value_set_kind2(&property,
							(variant->gather_time_limit_milliseconds + state->extra_wait - waited) / k_milliseconds_per_second);
					network_session_host_set_matchmaking_progress(match_session, (dword const *)&property);
				}
			}
			if (ready)
			{
				network_session_set_mode(party_session, _session_mode_matchmaking_starting);
				result = true;
			}
			if (leave)
			{
				if (client->mode != _session_client_mode_rejecting)
					client->mode = _session_client_mode_rejecting;
				network_session_set_mode(party_session, _session_mode_matchmaking_choose_role);
				result = true;
			}
		}
	}
	return result;
}
