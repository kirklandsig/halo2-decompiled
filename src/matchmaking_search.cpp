// @flags /O2 /Ob1 /Gr
#include "base_definitions.h"
#include "session_states.h"
#include "party_and_match_sessions.h"
#include "network_configuration_records.h"
#include "globals.h"
#include <xtl.h>
#include <string.h>
#include <time.h>

struct s_session_search;
struct s_search_team_identity;
struct s_session_property_value
{
	long kind;
	long value04;
	long value08;
	long value0c;
	long value10;
	long value14;
	long value18;
};
struct s_search_session
{
	long kind;
	XNKID id;
	XNKEY key;
	XNADDR address;
	long value;
};

struct s_matchmaking_join_details
{
	long join_type;
	long host_downstream_bandwidth;
	long host_upstream_bandwidth;
	long search_time;
	long median_round_trip_time;
	long average_level;
	long maximum_level;
	long minimum_level;
	dword common_group_id[3];
};

void matchmaking_leave_match_session(c_session_state_matchmaking *arg_0);
long network_session_get_language(c_network_game_session *arg_0);
s_session_id *network_session_get_id(c_network_game_session *arg_0);
bool network_session_host_set_data49cc(c_network_game_session *arg_0, const dword *arg_1);
bool session_search_start(s_session_search *arg_0, long arg_1, long arg_2, long arg_3,
	long arg_4, long arg_5, long arg_6, long arg_7, const s_search_team_identity *arg_8, long arg_9);
bool session_search_select(s_session_search *arg_0, s_search_session *arg_1);
void session_search_get_progress(s_session_search *arg_0, long *arg_1, long *arg_2, long *arg_3, long *arg_4);
void session_property_value_set_kind1(s_session_property_value *arg_0, long arg_1, long arg_2, long arg_3, long arg_4);
bool __stdcall network_session_join(c_network_game_session *arg_0, long arg_1, long arg_2,
	const XNKID *arg_3, const XNKEY *arg_4, const s_session_member_identity *arg_5,
	long arg_6, const dword *arg_7, const long *arg_8, const long *arg_9,
	bool arg_10, long arg_11, const s_session_id *arg_12, const void *arg_13);

// Runs the search, asks the best session found to admit the party, or goes back when time is up.
// @retail 0x70ea0
bool matchmaking_update_search(c_session_state_matchmaking *state)
{
	c_network_game_session *session = state->owner->session_a;
	c_network_game_session *other = state->owner->session_b;
	bool result = false;
	matchmaking_leave_match_session(state);
	if (session->is_session_host())
	{
		if (session->type != 7)
			goto done;
		s_matchmaking_player_values const *players = (s_matchmaking_player_values const *)state;
		s_session_search *search = (s_session_search *)&state->is_search_active;
		if (!state->is_search_active)
		{
			const s_search_team_identity *common;
			if (players->common_found)
				common = (const s_search_team_identity *)players->common;
			else
				common = NULL;
			session_search_start(search, players->selected,
				players->player_count, players->average,
				players->maximum, players->minimum,
				players->first, players->second,
				common, network_session_get_language(session));
		}
		if (state->is_search_active && !other->state)
		{
			s_search_session *selected = (s_search_session *)((byte *)state + 0xa20);
			if (session_search_select(search, selected))
			{
				s_session_snapshot snapshot;
				snapshot.uses_lan_transport = selected->kind;
				memcpy(snapshot.session_id, (byte *)state + 0xa24, sizeof(selected->id));
				memcpy(snapshot.session_key, (byte *)state + 0xa2c, sizeof(selected->key));
				memcpy(snapshot.words, (byte *)state + 0xa3c, sizeof(selected->address));
				snapshot.network_mode = 2;
				if (network_session_host_set_data5ddc(session, (const s_parameters_part *)&snapshot))
				{
					s_matchmaking_join_details data;
					memset(&data, 0, sizeof(data));
					data.average_level = players->average;
					data.maximum_level = players->maximum;
					data.minimum_level = players->minimum;
					data.join_type = 2;
					data.host_downstream_bandwidth = players->first;
					data.host_upstream_bandwidth = players->second;
					data.median_round_trip_time = *(long *)((byte *)state + 0xa60);
					data.search_time = (long)time(NULL) - state->search_epoch_time;
					memcpy(data.common_group_id, players->common, sizeof(data.common_group_id));
					s_session_id id = *network_session_get_id(session);
					if (network_session_join(other, 2, snapshot.uses_lan_transport,
						(const XNKID *)snapshot.session_id, (const XNKEY *)snapshot.session_key,
						(const s_session_member_identity *)snapshot.words,
						players->player_count, (const dword *)players->player_identities,
						players->ranks, players->values,
						true, NONE, &id, &data))
						network_session_set_mode(session, 8);
					else
						state->mode = 9;
				}
				else
					state->mode = 8;
				result = true;
			}
			else if (*(long *)((byte *)state + 0x984) != 1)
			{
				if (*(long *)((byte *)state + 0x984) == 0)
					network_session_set_mode(session, 6);
				else
					state->mode = 15;
				result = true;
			}
		}
	}
	if (session->type == 7)
	{
		if (session->is_session_host())
		{
			long start = state->search_start_time;
			long now = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
			if (now - start > ((s_session_state_matchmaking_view *)state)->extra_search_time + g_network_configuration.base_search_time)
			{
				network_session_set_mode(session, 6);
				result = true;
			}
			long local_12, local_13, local_14, local_15;
			session_search_get_progress((s_session_search *)&state->is_search_active,
				&local_12, &local_13, &local_14, &local_15);
			s_session_property_value property;
			session_property_value_set_kind1(&property, local_12, local_13, local_14, local_15);
			network_session_host_set_data49cc(session, (const dword *)&property);
		}
	}
done:
	return result;
}
