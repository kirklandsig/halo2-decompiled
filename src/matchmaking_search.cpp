// @flags /O2 /Ob1 /Gr
// The party host searches for a match using the party's levels and bandwidth.
// It shares the search progress and the chosen destination with the rest of the party.

#include "session_property_value.h"
#include "base_definitions.h"
#include "session_states.h"
#include "party_and_match_sessions.h"
#include "network_configuration_records.h"
#include "globals.h"
#include <xtl.h>
#include <string.h>
#include <time.h>
#include "matchmaking_search.h"
#include "network_session_host_and_peers.h"
#include "online_session_search.h"

/* The session a search has chosen, with the median round-trip time to its host in milliseconds. */
struct s_search_session
{
	long uses_local_key;
	XNKID id;
	XNKEY key;
	XNADDR address;
	long median_round_trip_time;
};

// Progress includes the current and last search steps, the number of sessions found and the total
// number of public players in them.
void session_search_get_progress(s_session_search *search, long *step, long *last_step, long *session_count, long *player_count);

// Once the previous match closes, the host asks the first qualifying session to reserve places.
// A timeout or a finished search with no selection sends the party back to the choice of hosting or
// searching.
// @retail 0x70ea0
bool matchmaking_update_search(c_session_state_matchmaking *state)
{
	c_network_game_session *party = state->owner->party_session;
	c_network_game_session *match = state->owner->match_session;
	bool update_again = false;
	matchmaking_leave_match_session(state);
	if (party->is_session_host())
	{
		if (party->session_mode != _network_session_mode_matchmaking_search)
			goto done;
		s_matchmaking_setup const *setup = (s_matchmaking_setup const *)state;
		// is_search_active is the first byte of the search record embedded in the matchmaking state.
		s_session_search *search = (s_session_search *)&state->is_search_active;
		if (!state->is_search_active)
		{
			const s_search_team_identity *group_id;
			if (setup->has_common_group)
				group_id = (const s_search_team_identity *)setup->common_group_id;
			else
				group_id = NULL;
			session_search_start(search, setup->hopper_index,
				setup->player_count, setup->average_level,
				setup->maximum_level, setup->minimum_level,
				setup->host_downstream_bandwidth, setup->host_upstream_bandwidth,
				group_id, network_session_get_language(party));
		}
		if (state->is_search_active && !match->state)
		{
			s_search_session *selected = (s_search_session *)state->selected_session;
			if (session_search_select(search, selected))
			{
				s_session_join_destination destination;
				destination.uses_local_key = selected->uses_local_key;
				memcpy(destination.session_id, &((s_search_session *)state->selected_session)->id, sizeof(selected->id));
				memcpy(destination.session_key, &((s_search_session *)state->selected_session)->key, sizeof(selected->key));
				memcpy(destination.host_address, &((s_search_session *)state->selected_session)->address, sizeof(selected->address));
				destination.network_mode = _network_session_type_online;
				if (network_session_host_set_join_destination(party, (const s_session_join_destination *)&destination))
				{
					s_matchmaking_join_details details;
					memset(&details, 0, sizeof(details));
					details.average_level = setup->average_level;
					details.maximum_level = setup->maximum_level;
					details.minimum_level = setup->minimum_level;
					details.join_type = _join_type_matchmaking;
					details.host_downstream_bandwidth = setup->host_downstream_bandwidth;
					details.host_upstream_bandwidth = setup->host_upstream_bandwidth;
					details.median_round_trip_time = ((s_search_session *)state->selected_session)->median_round_trip_time;
					// The request uses seconds and the timeout uses milliseconds.
					details.search_time = (long)time(NULL) - state->search_epoch_time;
					memcpy(details.common_group_id, setup->common_group_id, sizeof(details.common_group_id));
					s_session_id party_id = *network_session_get_id(party);
					if (network_session_join(match, _network_session_type_online, destination.uses_local_key,
						(const XNKID *)destination.session_id, (const XNKEY *)destination.session_key,
						(const s_session_member_identity *)destination.host_address,
						setup->player_count, setup->player_identities,
						setup->hopper_levels, setup->hopper_ratings,
						true, NONE, &party_id, &details))
						network_session_set_mode(party, _network_session_mode_matchmaking_joining);
					else
						state->status = _matchmaking_status_join_failed;
				}
				else
					state->status = _matchmaking_status_no_destination;
				update_again = true;
			}
			// A search that has ended gives the party its choice again. A failed one ends matchmaking.
			else if (state->search_state != _session_search_state_running)
			{
				if (state->search_state == _session_search_state_ended)
					network_session_set_mode(party, _network_session_mode_matchmaking_role_choice);
				else
					state->status = _matchmaking_status_search_failed;
				update_again = true;
			}
		}
	}
	if (party->session_mode == _network_session_mode_matchmaking_search)
	{
		if (party->is_session_host())
		{
			long start = state->search_start_time;
			long now = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
			if (now - start > state->extra_search_time + g_network_configuration.base_search_time)
			{
				network_session_set_mode(party, _network_session_mode_matchmaking_role_choice);
				update_again = true;
			}
			// The step tracks how far the search has widened the range of player levels.
			// Progress counts all valid results, including sessions the party has already tried.
			long step, step_limit, matches, public_players;
			session_search_get_progress((s_session_search *)&state->is_search_active,
				&step, &step_limit, &matches, &public_players);
			s_session_property_value property;
			session_property_value_set_searching(&property, step, step_limit, matches, public_players);
			network_session_host_set_matchmaking_progress(party, (const dword *)&property);
		}
	}
done:
	return update_again;
}
