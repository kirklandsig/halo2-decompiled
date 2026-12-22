// @flags /O2 /Ob1 /Gr
#include "unknown_11c920.h"
#include "unknown_058dd0.h"
#include "unknown_0662e0.h"
#include "globals.h"
#include "unknown_08b110.h"
#include <xtl.h>
#include <string.h>

struct s_surface_description;
struct s_match_player_list;

/* a value of the session's properties (src/unknown_058ee0.cpp) */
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

/* the ratings of a session's players (function_7e210, src/unknown_07a9a0.cpp) */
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

/* the players of the session's published summary (src/unknown_06d4c0.cpp) */
struct s_session_player_summary
{
	byte unknown000[0x184];
	long player_count;
	dword players[16][3];
};

/* the longest wait for more players, in milliseconds (0x1936e0 stores it) */
struct s_session_variant
{
	byte unknown000[0x59c];
	long maximum_wait;
};

void function_71e00(c_session_state *arg_0);
s_surface_description *function_192e60(long arg_0);
long function_193400(s_surface_description *arg_0);
long function_1931d0(s_surface_description *arg_0, long arg_1);
bool function_1934b0(s_surface_description *arg_0);
long function_1933a0(s_surface_description *arg_0);
long function_1933d0(s_surface_description *arg_0);
bool function_1934d0(s_surface_description *arg_0);
long function_193370(s_surface_description *arg_0);
long function_193440(s_surface_description *arg_0);
bool function_193470(s_surface_description *arg_0);
bool function_7e210(c_class_58d20 *arg_0, s_matchmaking_ratings *arg_1);
bool network_session_players_match(c_class_58d20 *arg_0, c_class_58d20 *arg_1);
long network_session_get_maximum_players(c_class_58d20 *arg_0);
long network_session_find_player(c_class_58d20 *arg_0, const dword *arg_1);
bool network_session_members_ready(c_class_58d20 *arg_0, dword *arg_1);
bool function_73ae0(unsigned __int64 *arg_0);
bool network_session_host_set_id49f0(c_class_58d20 *arg_0, const s_session_id *arg_1);
bool network_session_host_set_data49cc(c_class_58d20 *arg_0, const dword *arg_1);
void session_property_value_set_kind2(s_session_property_value *arg_0, long arg_1);
void session_property_value_set_kind3(s_session_property_value *arg_0, long arg_1);
bool function_72140(c_session_state_matchmaking *arg_0);
bool balance_teams_by_count(long arg_0, long const *arg_1, long arg_2, long arg_3,
	bool arg_4, long arg_5, long arg_6, bool arg_7, long *arg_8);
bool balance_teams(long arg_0, long arg_1, bool arg_2, long arg_3, long arg_4,
	bool arg_5, long arg_6, long const *arg_7, long const *arg_8, bool arg_9, long *arg_10);
void function_71ff0(c_session_state_matchmaking *arg_0, long arg_1,
	const s_match_player_list *arg_2, const long *arg_3);

/* the milliseconds since a machine time, as in unknown_059ad0.cpp and unknown_06d4c0.cpp; retail expands 0x75890 */
static inline long network_session_time_since(long time)
{
	return time_now() - time;
}

/* a matchmaking session's host update while it waits for players: rates the players it has, waits for more until
   the variant's limit, forms the teams and starts the match, or gives up when the time is over */
// @retail 0x71730
bool __stdcall function_71730(c_session_state_matchmaking *arg_0)
{
	bool result = false;
	s_session_owner *owner = arg_0->owner;
	c_class_58d20 *session = owner->session_a;
	c_class_58d20 *other = owner->session_b;

	if (session->type == 11)
	{
		if (!session->function_058d20())
			function_71e00(arg_0);
		else if (!other->function_058d20())
		{
			arg_0->mode = 14;
			result = true;
		}
		else
		{
			long variant_index = other->get_value_49c8();
			s_surface_description *variant = function_192e60(variant_index);
			s_session_player_summary const *summary = (s_session_player_summary const *)other->get_data_4a00();
			long elapsed = network_session_time_since(arg_0->unknowna68);
			c_session_client *client = owner->client;
			bool leave = false;
			bool ready = false;
			bool valid = false;
			s_session_property_value property;
			s_matchmaking_ratings ratings;

			property.kind = 0;
			property.value04 = 0;
			property.value08 = 0;
			property.value0c = 0;
			property.value10 = 0;
			property.value14 = 0;
			property.value18 = 0;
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
			else if (function_7e210(other, &ratings) &&
				(ratings.imbalance <= function_193400(variant) ||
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
				if (!client->mode && (elapsed > g_network_configuration.value1a4 * 1000 ||
					client->request_count > g_network_configuration.value1a0))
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
						long wait = function_1931d0(variant, other->player_count);

						if (wait == 0x7fffffff || wait > waited)
						{
							ready = false;
							session_property_value_set_kind3(&property, (wait - waited) / 1000);
						}
						if (ready && function_1934b0(variant) && ratings.imbalance > function_193400(variant))
							ready = false;
						if (ready)
						{
							dword unready;

							if (!network_session_members_ready(other, &unready))
							{
								ready = false;
								property.value04 = 0;
								property.value08 = 0;
								property.value0c = 0;
								property.value10 = 0;
								property.value14 = 0;
								property.value18 = 0;
								property.kind = 4;
							}
						}
					}
				}

				if (!ready)
				{
					if (session_state_is_live(other) && other->flag49e8)
						leave = true;
				}
				else
				{
					if (!(session_state_is_live(other) && other->flag49e8))
					{
						unsigned __int64 id;

						function_73ae0(&id);
						network_session_host_set_id49f0(other, (s_session_id const *)&id);
					}
					if (client->mode != 1)
						client->mode = 1;
					ready = function_72140(arg_0);
					if (ready)
					{
						long team_indices[16];
						bool balanced = false;

						if (function_1934b0(variant))
						{
							long imbalance;

							if (balance_teams_by_count(ratings.player_count, ratings.groups, function_193440(variant),
									function_193370(variant), function_1934d0(variant), function_1933d0(variant),
									function_1933a0(variant), true, &imbalance) &&
								imbalance <= function_193400(variant) &&
								balance_teams(function_193440(variant), function_193370(variant), function_1934d0(variant),
									function_1933d0(variant), function_1933a0(variant), true, ratings.player_count,
									ratings.groups, ratings.first, true, team_indices))
								balanced = true;
							else if (!function_193470(variant) &&
								balance_teams_by_count(ratings.player_count, ratings.groups, function_193440(variant),
									function_193370(variant), function_1934d0(variant), function_1933d0(variant),
									function_1933a0(variant), false, &imbalance) &&
								imbalance <= function_193400(variant) &&
								balance_teams(function_193440(variant), function_193370(variant), function_1934d0(variant),
									function_1933d0(variant), function_1933a0(variant), false, ratings.player_count,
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
							function_71ff0(arg_0, variant_index, (s_match_player_list const *)&ratings, team_indices);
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
