// @flags /O2 /Ob1 /Gr
#include "base_definitions.h"
#include "session_states.h"
#include "network_configuration_records.h"
#include "globals.h"
#include "simulation_event_dispatch_and_controls.h"
#include <xtl.h>
#include <string.h>

struct s_surface_description;
struct s_match_player_list;

/* a value of the session's properties (src/party_and_match_sessions.cpp) */
struct s_session_property_value
{
	long kind;
	long search_step;
	long maximum_search_step;
	long valid_result_count;
	long public_player_count;
	long remaining_gather_time;
	long remaining_start_time;
};

/* the ratings of a session's players (matchmaking_session_rate_players, src/network_session_codecs.cpp) */
struct s_matchmaking_ratings
{
	long average;
	long maximum;
	long minimum;
	long player_count;
	long rated_count;
	dword identities[16][3];
	long first[16];
	long second[16];
	long adjusted[16];
	long groups[16];
	long group_count;
	long rated_counts[16];
	long total_counts[16];
	long averages[16];
	dword group_identities[16][3];
	long imbalance;
	dword add_mask;
	dword group_mask;
};

/* the players of the session's published summary (src/session_client_requests.cpp) */
struct s_session_player_summary
{
	byte unknown000[0x184];
	long player_count;
	dword players[16][3];
};

/* the longest wait for more players, in milliseconds (matchmaking_hopper_build_common stores it) */
struct s_session_variant
{
	byte unknown000[0x59c];
	long maximum_wait;
};

void matchmaking_follow_leader(c_session_state *arg_0);
s_surface_description *matchmaking_hopper_get(long arg_0);
long matchmaking_hopper_get_maximum_imbalance(s_surface_description *arg_0);
long matchmaking_hopper_get_start_delay(s_surface_description *arg_0, long arg_1);
bool matchmaking_hopper_has_teams(s_surface_description *arg_0);
long matchmaking_hopper_maximum_party_team(s_surface_description *arg_0);
long matchmaking_hopper_minimum_party_team(s_surface_description *arg_0);
bool matchmaking_hopper_has_party_teams(s_surface_description *arg_0);
long matchmaking_hopper_maximum_team_size(s_surface_description *arg_0);
long matchmaking_hopper_get_team_count(s_surface_description *arg_0);
bool matchmaking_hopper_is_party_limited(s_surface_description *arg_0);
bool matchmaking_session_rate_players(c_network_game_session *arg_0, s_matchmaking_ratings *arg_1);
bool network_session_players_match(c_network_game_session *arg_0, c_network_game_session *arg_1);
long network_session_get_maximum_players(c_network_game_session *arg_0);
long network_session_find_player(c_network_game_session *arg_0, const dword *arg_1);
bool network_session_members_ready(c_network_game_session *arg_0, dword *arg_1);
bool online_round_create_id(unsigned __int64 *arg_0);
bool network_session_host_set_id49f0(c_network_game_session *arg_0, const s_session_id *arg_1);
bool network_session_host_set_data49cc(c_network_game_session *arg_0, const dword *arg_1);
void session_property_value_set_kind2(s_session_property_value *arg_0, long arg_1);
void session_property_value_set_kind3(s_session_property_value *arg_0, long arg_1);
bool matchmaking_is_round_registered(c_session_state_matchmaking *arg_0);
bool balance_teams_by_count(long arg_0, long arg_1, bool arg_2, long arg_3, long arg_4,
	bool arg_5, long arg_6, long const *arg_7, long *arg_8);
bool balance_teams(long arg_0, long arg_1, bool arg_2, long arg_3, long arg_4,
	bool arg_5, long arg_6, long const *arg_7, long const *arg_8, bool arg_9, long *arg_10);
void matchmaking_assign_teams(c_session_state_matchmaking *arg_0, long arg_1,
	const s_match_player_list *arg_2, const long *arg_3);

/* the milliseconds since a machine time, as in network_session_host_and_peers.cpp and
   session_client_requests.cpp; retail expands network_clock_elapsed */
static inline long network_session_time_since(long time)
{
	return time_now() - time;
}

/* a matchmaking session's host update while it waits for players: rates the players it has, waits for more until
   the variant's limit, forms the teams and starts the match, or gives up when the time is over */
// @retail 0x71730
bool __stdcall matchmaking_update_gathering(c_session_state_matchmaking *arg_0)
{
	bool result = false;
	s_session_owner *owner = arg_0->owner;
	c_network_game_session *session = owner->session_a;
	c_network_game_session *other = owner->session_b;

	if (session->type == 11)
	{
		if (!session->is_session_host())
			matchmaking_follow_leader(arg_0);
		else if (!other->is_session_host())
		{
			arg_0->mode = 14;
			result = true;
		}
		else
		{
			long variant_index = other->get_value_49c8();
			s_surface_description *variant = matchmaking_hopper_get(variant_index);
			s_session_player_summary const *summary = (s_session_player_summary const *)other->get_data_4a00();
			long elapsed = network_session_time_since(arg_0->hosting_start_time);
			c_session_client *client = owner->client;
			bool leave = false;
			bool ready = false;
			bool valid = false;
			s_session_property_value property;
			s_matchmaking_ratings ratings;

			property.kind = 0;
			property.search_step = 0;
			property.maximum_search_step = 0;
			property.valid_result_count = 0;
			property.public_player_count = 0;
			property.remaining_gather_time = 0;
			property.remaining_start_time = 0;
			if (other->player_count > arg_0->last_player_count)
			{
				arg_0->last_player_count = other->player_count;
				arg_0->last_player_time = time_now();
			}
			long waited = network_session_time_since(arg_0->last_player_time);

			if (!variant)
			{
				arg_0->mode = 7;
				result = true;
			}
			else if (!summary)
			{
				arg_0->mode = 7;
				result = true;
			}
			else if (matchmaking_session_rate_players(other, &ratings) &&
				(ratings.imbalance <= matchmaking_hopper_get_maximum_imbalance(variant) ||
				summary->player_count != network_session_get_maximum_players(other)))
			{
				valid = true;
			}

			if (!valid)
			{
				if (arg_0->mode == 3)
					leave = true;
			}
			else
			{
				if (!client->mode && (elapsed > g_network_configuration.admission_wait_time * 1000 ||
					client->request_count > g_network_configuration.pending_request_count))
					client->mode = 2;

				ready = true;
				if (!network_session_players_match(session, other))
					ready = false;
				else if (ratings.group_mask)
					ready = false;
				else if (other->player_count != summary->player_count)
					ready = false;
				else
				{
					long found = 0;

					for (long i = 0; i < summary->player_count; i++)
					{
						if (network_session_find_player(other, summary->players[i]) != NONE)
							found++;
					}
					if (found != summary->player_count)
						ready = false;
					else
					{
						long wait = matchmaking_hopper_get_start_delay(variant, other->player_count);

						if (wait == 0x7fffffff || wait > waited)
						{
							ready = false;
							session_property_value_set_kind3(&property, (wait - waited) / 1000);
						}
						if (ready && matchmaking_hopper_has_teams(variant) && ratings.imbalance > matchmaking_hopper_get_maximum_imbalance(variant))
							ready = false;
						if (ready)
						{
							dword unready;

							if (!network_session_members_ready(other, &unready))
							{
								ready = false;
								property.search_step = 0;
								property.maximum_search_step = 0;
								property.valid_result_count = 0;
								property.public_player_count = 0;
								property.remaining_gather_time = 0;
								property.remaining_start_time = 0;
								property.kind = 4;
							}
						}
					}
				}

				if (!ready)
				{
					if (session_state_is_live(other) && other->has_round_id)
						leave = true;
				}
				else
				{
					if (!(session_state_is_live(other) && other->has_round_id))
					{
						unsigned __int64 id;

						online_round_create_id(&id);
						network_session_host_set_id49f0(other, (s_session_id const *)&id);
					}
					if (client->mode != 1)
						client->mode = 1;
					ready = matchmaking_is_round_registered(arg_0);
					if (ready)
					{
						long team_indices[16];
						bool balanced = false;

						if (matchmaking_hopper_has_teams(variant))
						{
							long imbalance;

							if (balance_teams_by_count(matchmaking_hopper_get_team_count(variant),
									matchmaking_hopper_maximum_team_size(variant), matchmaking_hopper_has_party_teams(variant), matchmaking_hopper_minimum_party_team(variant),
									matchmaking_hopper_maximum_party_team(variant), true, ratings.player_count, ratings.groups, &imbalance) &&
								imbalance <= matchmaking_hopper_get_maximum_imbalance(variant) &&
								balance_teams(matchmaking_hopper_get_team_count(variant), matchmaking_hopper_maximum_team_size(variant), matchmaking_hopper_has_party_teams(variant),
									matchmaking_hopper_minimum_party_team(variant), matchmaking_hopper_maximum_party_team(variant), true, ratings.player_count,
									ratings.groups, ratings.first, true, team_indices))
								balanced = true;
							else if (!matchmaking_hopper_is_party_limited(variant) &&
								balance_teams_by_count(matchmaking_hopper_get_team_count(variant),
									matchmaking_hopper_maximum_team_size(variant), matchmaking_hopper_has_party_teams(variant), matchmaking_hopper_minimum_party_team(variant),
									matchmaking_hopper_maximum_party_team(variant), false, ratings.player_count, ratings.groups, &imbalance) &&
								imbalance <= matchmaking_hopper_get_maximum_imbalance(variant) &&
								balance_teams(matchmaking_hopper_get_team_count(variant), matchmaking_hopper_maximum_team_size(variant), matchmaking_hopper_has_party_teams(variant),
									matchmaking_hopper_minimum_party_team(variant), matchmaking_hopper_maximum_party_team(variant), false, ratings.player_count,
									ratings.groups, ratings.first, true, team_indices))
								balanced = true;
						}
						else
						{
							for (long i = 0; i < ratings.player_count; i++)
								team_indices[i] = i;
							balanced = true;
						}
						if (balanced)
							matchmaking_assign_teams(arg_0, variant_index, (s_match_player_list const *)&ratings, team_indices);
						else
						{
							ready = false;
							leave = true;
						}
					}
				}
			}

			if (!ready)
			{
				if (((s_session_variant const *)variant)->maximum_wait + arg_0->extra_wait <= waited)
					leave = true;
				else
				{
					if (!property.kind)
						session_property_value_set_kind2(&property,
							(((s_session_variant const *)variant)->maximum_wait + arg_0->extra_wait - waited) / 1000);
					network_session_host_set_data49cc(other, (dword const *)&property);
				}
			}
			if (ready)
			{
				network_session_set_mode(session, 12);
				result = true;
			}
			if (leave)
			{
				if (client->mode != 1)
					client->mode = 1;
				network_session_set_mode(session, 6);
				result = true;
			}
		}
	}
	return result;
}
