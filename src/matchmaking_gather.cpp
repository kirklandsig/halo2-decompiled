// @flags /O2 /Ob1 /Gr
/* While a match fills up, the host checks the roster against the selected hopper and publishes
   the time left to join or start. The other members of the party follow their leader. */

#include "base_definitions.h"
#include "session_states.h"
#include "network_configuration_records.h"
#include "globals.h"
#include "simulation_event_dispatch_and_controls.h"
#include <xtl.h>
#include <string.h>

struct s_surface_description;
struct s_match_player_list;

/* The host reports up to 1023 seconds left to gather players (kind 2) or start (kind 3).
   Kind 4 means the host is waiting for all members to have the map ready. */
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

/* matchmaking_session_rate_players groups the players by party. Each bit in group_mask
   represents a party size that could fill a missing team, starting with bit zero for one player. */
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

/* The published roster can include players who have yet to join the match session. */
struct s_session_player_summary
{
	byte unknown000[0x184];
	long player_count;
	dword players[16][3];
};

/* matchmaking_hopper_build_common stores the limit for gathering players in milliseconds. */
struct s_session_variant
{
	byte unknown000[0x59c];
	long maximum_wait;
};

void matchmaking_follow_leader(c_session_state *state);
s_surface_description *matchmaking_hopper_get(long index);
long matchmaking_hopper_get_maximum_imbalance(s_surface_description *hopper);
long matchmaking_hopper_get_start_delay(s_surface_description *hopper, long player_count);
bool matchmaking_hopper_has_teams(s_surface_description *hopper);
long matchmaking_hopper_maximum_party_team(s_surface_description *hopper);
long matchmaking_hopper_minimum_party_team(s_surface_description *hopper);
bool matchmaking_hopper_has_party_teams(s_surface_description *hopper);
long matchmaking_hopper_maximum_team_size(s_surface_description *hopper);
long matchmaking_hopper_get_team_count(s_surface_description *hopper);
bool matchmaking_hopper_is_party_limited(s_surface_description *hopper);
bool matchmaking_session_rate_players(c_network_game_session *session, s_matchmaking_ratings *ratings);
bool network_session_players_match(c_network_game_session *party, c_network_game_session *match);
long network_session_get_maximum_players(c_network_game_session *session);
long network_session_find_player(c_network_game_session *session, const dword *identity);
bool network_session_members_ready(c_network_game_session *session, dword *unready_mask);
bool online_round_create_id(unsigned __int64 *round_id);
bool network_session_host_set_id49f0(c_network_game_session *session, const s_session_id *round_id);
bool network_session_host_set_data49cc(c_network_game_session *session, const dword *progress);
void session_property_value_set_kind2(s_session_property_value *property, long seconds_left);
void session_property_value_set_kind3(s_session_property_value *property, long seconds_left);
bool matchmaking_is_round_registered(c_session_state_matchmaking *state);
bool balance_teams_by_count(long team_count, long team_limit, bool flag_parties, long flag_min, long flag_max,
	bool by_party, long player_count, long const *groups, long *imbalance);
bool balance_teams(long team_count, long team_limit, bool flag_parties, long flag_min, long flag_max,
	bool by_party, long player_count, long const *groups, long const *levels, bool optimize, long *teams);
void matchmaking_assign_teams(c_session_state_matchmaking *state, long hopper_index,
	const s_match_player_list *players, const long *team_indices);

/* The network clock measures both waits in milliseconds. */
static inline long network_session_time_since(long time)
{
	return time_now() - time;
}

/* In party mode 11 the host waits for players and round registration before assigning teams.
   A ready match advances to mode 12. A timeout or failed team assignment sends the party back
   to mode 6 to choose between hosting and searching again. */
// @retail 0x71730
bool __stdcall matchmaking_update_gathering(c_session_state_matchmaking *state)
{
	bool result = false;
	s_session_owner *owner = state->owner;
	c_network_game_session *session = owner->session_a;
	c_network_game_session *other = owner->session_b;

	if (session->type == 11)
	{
		if (!session->is_session_host())
			matchmaking_follow_leader(state);
		else if (!other->is_session_host())
		{
			state->mode = 14;
			result = true;
		}
		else
		{
			long variant_index = other->get_value_49c8();
			s_surface_description *variant = matchmaking_hopper_get(variant_index);
			s_session_player_summary const *summary = (s_session_player_summary const *)other->get_data_4a00();
			long elapsed = network_session_time_since(state->hosting_start_time);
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
			/* Only a new high in player count restarts the gather and start timers. */
			if (other->player_count > state->last_player_count)
			{
				state->last_player_count = other->player_count;
				state->last_player_time = time_now();
			}
			long waited = network_session_time_since(state->last_player_time);

			if (!variant)
			{
				state->mode = 7;
				result = true;
			}
			else if (!summary)
			{
				state->mode = 7;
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
				if (state->mode == 3)
					leave = true;
			}
			else
			{
				/* Client mode 2 lets the host consider queued join requests. Mode 1 rejects them. */
				if (!client->mode && (elapsed > g_network_configuration.admission_wait_time * 1000 ||
					client->request_count > g_network_configuration.pending_request_count))
					client->mode = 2;

				/* The match must include the whole party and every listed player. */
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

						/* A delay of 0x7fffffff rules out this player count. */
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
					/* If the match loses readiness after receiving a round ID, the host starts over. */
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
					ready = matchmaking_is_round_registered(state);
					if (ready)
					{
						long team_indices[16];
						bool balanced = false;

						if (matchmaking_hopper_has_teams(variant))
						{
							long imbalance;

							/* The first attempt keeps parties together.
							   Only unrestricted hoppers allow a second
							   attempt with individual players. */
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
							matchmaking_assign_teams(state, variant_index, (s_match_player_list const *)&ratings, team_indices);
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
				/* The timeout still reads the hopper if the lookup returned NULL. */
				if (((s_session_variant const *)variant)->maximum_wait + state->extra_wait <= waited)
					leave = true;
				else
				{
					if (!property.kind)
						session_property_value_set_kind2(&property,
							(((s_session_variant const *)variant)->maximum_wait + state->extra_wait - waited) / 1000);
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
