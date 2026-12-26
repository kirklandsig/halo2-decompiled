// @flags /O2 /Ob1 /Gr
/* The match host checks incoming players against the published roster.
   While gathering players, it ranks parties that want to reserve places in the match. */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include <stdlib.h>
#include "globals.h"
#include "session_states.h"
#include "network_session_summary.h"
#include "party_and_match_sessions.h"
#include "network_configuration_records.h"
#include "online_tasks.h"
#include "window_channels.h"
#include "dialog_screens.h"
#include "session_client_requests.h"
#include "network_session_membership.h"
#include "network_session_host_and_peers.h"
#include "network_session_client.h"
#include "matchmaking_hopper.h"
#include "matchmaking_hopper_list.h"
#include "network_session_codecs.h"
#include "record_pool.h"
#include "network_session_leave_query.h"
#include <stddef.h>

/* The wait for a missing player uses the same network clock, in milliseconds, as the roster. */
static inline long network_session_time_since(long time)
{
	long now = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
	return now - time;
}

/* An unavailable host refuses the whole queue. Otherwise it handles requests without
   reservations first. The client mode determines whether to hold the remaining requests,
   refuse them all or admit the highest-scoring party and score the queue again. */
// @retail 0x6d4c0
void __stdcall session_client_update_requests(void *session_client)
{
	c_session_client *client = (c_session_client *)session_client;
	s_session_summary *summary = (s_session_summary *)session_get_roster_summary(client->session);
	if (!client->session->is_session_host())
	{
		session_client_answer_all_requests(client, _join_refusal_unavailable);
		return;
	}
	c_network_game_session *session = client->session;
	if (network_session_has_begun_leaving(session) || session->state == _network_session_state_host_handoff ||
		session->state == _network_session_state_disbanding || session->state == _network_session_state_host_transition ||
		!summary)
	{
		session_client_answer_all_requests(client, _join_refusal_unavailable);
		return;
	}
	/* The party host reserves places for the whole party. Each following machine must
	   name at least one player, and every player it names must be on the roster. */
	s_session_request *request = client->requests;
	while (request)
	{
		s_session_request *next = request->next;
		if (!*(bool *)((byte *)request + offsetof(s_session_request, remote.reserves_places)))
		{
			long count = request->remote.player_count;
			long reason = _join_refusal_none;
			if (count > 0)
			{
				for (long i = 0; i < count; i++)
				{
					if (session_summary_find_player(summary, (long)&request->remote.player_identities[i]) == NONE)
					{
						reason = _join_refusal_player_not_on_roster;
						break;
					}
				}
			}
			else
				reason = _join_refusal_no_players;
			if (!reason)
				reason = network_session_evaluate_join_request(client->session, (s_session_join_request *)&request->remote);
			network_session_reply_join_request(client->session, (long)request->sender_address,
				(s_session_join_request *)&request->remote, reason);
			session_client_remove_request(client, request);
		}
		request = next;
	}
	if (client->mode == _session_client_mode_refuse)
		session_client_answer_all_requests(client, _join_refusal_unavailable);
	if (client->mode == _session_client_mode_admit)
	{
		/* Each machine_ids entry identifies a whole party. If any player is still missing
		   after the wait, the host removes that party's machines and reservations.
		   The copy keeps the indices stable as the published roster changes. */
		s_session_summary current = *summary;
		session = client->session;
		long host = session->local_member_index;
		for (long party_index = 0; party_index < current.machine_count; party_index++)
		{
			if (memcmp(&session->members[host].id, &current.machine_ids[party_index], sizeof(s_session_id)))
			{
				if (network_session_time_since(current.machine_times[party_index]) >= g_network_configuration.missing_player_wait_time)
				{
					for (long player = 0; player < current.player_count; player++)
					{
						if (current.machine_indices[player] == party_index &&
							network_session_find_player(client->session, &current.player_users[player]) == NONE)
						{
							session_client_remove_machine(client, &current.machine_ids[party_index]);
							break;
						}
					}
				}
			}
		}
	}
	if (client->mode != _session_client_mode_admit)
		return;
	session = client->session;
	s_matchmaking_hopper *hopper = matchmaking_hopper_get(session->get_hopper_index());
	while (client->request_count > 0)
	{
		/* A reserved slot counts as occupied even before its player joins. */
		session = client->session;
		long pending = 0;
		s_network_session_reservation *reservations = session->reservations;
		for (s_network_session_reservation *reservation = reservations;
			reservation < reservations + MAXIMUM_PLAYERS_PER_SESSION; reservation++)
		{
			if (reservation->active && !reservation->joined)
				pending++;
		}
		if (session->max_player_count - session->player_count - pending <= 0)
			break;
		request = client->requests;
		s_session_request *best = NULL;
		summary = (s_session_summary *)session_get_roster_summary(session);
		/* Each admission can change which party sizes fit or can fill a missing team.
		   Both masks use bit zero for a party of one. */
		s_matchmaking_ratings ratings;
		bool valid = matchmaking_session_rate_players(session, &ratings);
		while (request)
		{
			s_session_request *next = request->next;
			long reason = _join_refusal_none;
			if (!valid)
				reason = _join_refusal_unavailable;
			else if (!summary)
				reason = _join_refusal_unavailable;
			else if (*(long *)((byte *)request + offsetof(s_session_request, remote.details.join_type)) != _join_type_matchmaking)
				reason = _join_refusal_not_from_search;
			else if (request->remote.player_count > matchmaking_hopper_maximum_party_size(hopper))
				reason = _join_refusal_unavailable;
			else if (!(ratings.add_mask & (1 << (request->remote.player_count - 1))))
				reason = _join_refusal_full;
			/* Where a party is a team, each party must supply a group ID of its own. */
			else if (hopper->type == _matchmaking_hopper_type_teams_party_of_team &&
				!memcmp(request->remote.details.common_group_id, g_network_empty_identifier, sizeof(request->remote.details.common_group_id)))
				reason = _join_refusal_no_common_group;
			else if (hopper->type == _matchmaking_hopper_type_teams_party_of_team &&
				session_summary_find_machine_group(summary, (XUID *)request->remote.details.common_group_id) != NONE)
				reason = _join_refusal_group_already_listed;
			else
				reason = network_session_evaluate_join_request(client->session, (s_session_join_request *)&request->remote);
			if (reason)
			{
				network_session_reply_join_request(client->session, (long)request->sender_address,
					(s_session_join_request *)&request->remote, reason);
				session_client_remove_request(client, request);
			}
			else
			{
				/* The capped wait bonus uses the party's search time in seconds. A party that fills
				   a missing team earns an extra bonus. The score falls as the party's average level
				   moves away from the match average. */
				request->score = 0;
				long wait_bonus = request->remote.details.search_time * g_network_configuration.request_wait_weight;
				if (wait_bonus < 0)
					wait_bonus = 0;
				else if (wait_bonus > g_network_configuration.maximum_wait_bonus)
					wait_bonus = g_network_configuration.maximum_wait_bonus;
				request->score = wait_bonus;
				if (ratings.group_mask & (1 << (request->remote.player_count - 1)))
					request->score += g_network_configuration.party_team_bonus;
				request->score -= abs(request->remote.details.average_level - ratings.average) * g_network_configuration.rating_gap_penalty;
			}
			request = next;
		}
		/* New requests enter at the head, so the newest wins a tie. */
		for (request = client->requests; request; request = request->next)
		{
			if (!best || request->score > best->score)
				best = request;
		}
		if (!best)
			break;
		s_session_summary current = *summary;
		if (session_summary_add_machine(&current, (s_session_id *)best->remote.party_session_id,
			(XUID *)best->remote.details.common_group_id,
			best->remote.player_count, best->remote.player_identities, best->remote.hopper_ratings, best->remote.hopper_levels))
		{
			/* The host tries to admit the machine even if publishing the updated roster fails. */
			network_session_host_set_summary(client->session, &current);
			network_session_reply_join_request(client->session, (long)best->sender_address,
				(s_session_join_request *)&best->remote, _join_refusal_none);
		}
		else
			network_session_reply_join_request(client->session, (long)best->sender_address,
				(s_session_join_request *)&best->remote, _join_refusal_unavailable);
		session_client_remove_request(client, best);
	}
}
