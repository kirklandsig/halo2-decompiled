// @flags /O2 /Ob1 /arch:SSE /Gr
/* This file builds the summary of the party that the host sends to the session browsers of other machines.
   It takes the party's name, open slots and players from the session manager's party_session. During the party's
   own multiplayer game the summary also includes scores and the round clock. */

#include "base_definitions.h"
#include <string.h>
#include <wchar.h>
#include "globals.h"
#include "network_session_records.h"
#include "party_and_match_sessions.h"
#include "network_session_browser_summary.h"
#include "session_local_users.h"
#include "array_sort.h"
#include "network_session_host_and_peers.h"
#include "player_lifecycle.h"
#include "game_engine_shared_rules.h"
#include "network_session_description.h"
#include "session_states.h"
#include "game_variant_validation.h"
#include "game_loop.h"
#include "player_datum.h"
#include <stddef.h>

/* array_quicksort passes entries without their type. The sort key comes first in each entry. */
typedef bool (__stdcall *t_session_summary_compare)(const void *, const void *, const void *);

/* What the description tells about a player, kept beside the sort key until the players are in order. */
struct s_summary_player
{
	dword xuid[sizeof(XUID) / sizeof(dword)];
	s_player_properties properties;
};

struct s_summary_player_sort_entry
{
	s_sort_key sort;
	s_summary_player player;
};

// Fills in the party's listing for the session browser and returns true if the party can be listed.
// It needs a network type and a live session. The host sends the listing in search replies and
// quality of service probes.
// The nested tests and the pointer to the network type stand to match the original's code.
// @retail 0x64d70
bool __stdcall network_session_build_browser_summary(s_session_description *output)
{
	bool result = false;
	if (g_session_lifecycle_state.initialized)
	{
		c_network_game_session *current = (c_network_game_session *)g_session_lifecycle_state.party_session;
		long session_state = current->state;
		if (session_state)
		{
			// The second read of party_session matches the original code.
			c_network_game_session *session = (c_network_game_session *)g_session_lifecycle_state.party_session;
			const long *type = &current->network_type;
			if (*type)
			{
				if (session_state > _network_session_state_leaving_join)
				{
					if (session_state <= _network_session_state_host_transition)
					{
						long campaign_id = NONE;
						long map_id = NONE;
						byte *scenario_path;
						bool include_scores = false;
						dword teams_with_players = 0;
						long member_index = current->host_member_index;
						// The live roster has the layout of s_network_session_membership. The cast matches the
						// original's code.
						s_network_session_membership *membership = (s_network_session_membership *)&current->membership_version;
						s_game_variant const *variant = 0;
						if (SESSION_STATE_IS_LIVE(current->state))
							variant = (s_game_variant const *)current->multiplayer_rules;
						// The leader supplies the session name. The host supplies the address.
						const wchar_t *name = membership->members[membership->leader_index].properties.session_name;
						current->get_map_selection(&campaign_id, &map_id, &scenario_path);
						memset(output, 0, sizeof(*output));
						output->version = k_session_description_version;
						output->unlisted = 0;
						output->protocol = k_network_session_protocol;
						output->build = k_game_build_number;
						output->compatible_build = k_game_build_number;
						output->network_type = (short)*type;
						output->session_kind = (short)session->session_kind;
						long privacy = _network_session_privacy_public;
						if (SESSION_STATE_IS_LIVE(session->state))
							privacy = session->privacy;
						output->privacy = (short)privacy;
						if (*name)
						{
							wchar_t *summary_name = output->name;
							wcsncpy(summary_name, name, k_session_description_name_length - 1);
							summary_name[k_session_description_name_length - 1] = 0;
						}
						network_session_get_key(session, (s_session_id *)&output->session_id, (byte *)&output->key, NULL, NULL);
						memcpy(&output->host_address, &membership->members[member_index].identity, sizeof(output->host_address));
						long machine_limit = k_session_description_maximum_players;
						if (SESSION_STATE_IS_LIVE(session->state))
							machine_limit = session->max_member_count;
						// Once all machine slots are taken, the browser shows no openings even if player slots remain.
						if (membership->member_count >= machine_limit)
						{
							long used = membership->player_count;
							switch (output->privacy)
							{
							case _network_session_privacy_public:
								output->public_used = (short)used;
								break;
							case _network_session_privacy_private:
							case _network_session_privacy_closed:
								output->private_used = (short)used;
								break;
							}
						}
						else
						{
							long used = membership->player_count;
							long available = network_session_get_maximum_players(session) - used;
							switch (output->privacy)
							{
							case _network_session_privacy_public:
								output->public_used = (short)used;
								output->public_open = (short)available;
								break;
							case _network_session_privacy_private:
								output->private_used = (short)used;
								output->private_open = (short)available;
								break;
							case _network_session_privacy_closed:
								output->private_used = (short)used;
								break;
							}
						}
						output->party_purpose = network_session_interface_get_party_purpose() == _party_purpose_matchmaking ?
							_party_purpose_matchmaking : _party_purpose_own_game;

						// The browser reports the session manager's activity, such as matchmaking or playing.
						short manager_state = _session_manager_state_none;
						if (g_session_lifecycle_state.initialized)
							manager_state = (short)g_session_lifecycle_state.state;
						output->state = manager_state;
						output->engine_type = variant->engine_type;
						output->campaign_id = campaign_id;
						short difficulty = NONE;
						if (SESSION_STATE_IS_LIVE(session->state))
							difficulty = session->selected_difficulty;
						output->difficulty = difficulty;
						output->map_id = map_id;
						output->teams = variant->teams_enabled != 0;
						if (g_current_game && g_current_game->is_running && g_current_game->game_type == _game_state_multiplayer &&
							manager_state == _session_manager_state_in_game)
						{
							include_scores = true;
							game_engine_get_clock_for_summary(&output->clock_kind, &output->clock_seconds);
						}

						// Higher team scores come first, then higher individual scores.
						// The lower player index breaks a tie, including when scores are unavailable.
						s_summary_player_sort_entry entries[k_session_description_maximum_players];
						long count = 0;
						for (long i = 0; i < k_session_description_maximum_players; i++)
						{
							if (membership->player_mask & (1 << i))
							{
								const s_network_session_player *source = &membership->players[i];
								s_summary_player *player = &entries[count].player;
								// The online player ID (XUID) combines the first two fields, user_id and user_flags.
								memcpy(player->xuid, source, sizeof(player->xuid));
								memcpy(&player->properties, source->assigned_properties, sizeof(player->properties));
								entries[count].sort.player_index = i;
								entries[count].sort.score = 0;
								entries[count].sort.team_score = 0;
								// The scores come from the statborg, the table of the match's statistics.
								if (include_scores && i != NONE && i >= 0 && i < g_player_records->high_water_index)
								{
									s_player_datum const *datum = (s_player_datum const *)(g_player_records->data + i * g_player_records->size);
									if (datum->identifier && datum->team_byte != k_no_team_byte)
									{
										entries[count].sort.score =
											game_engine_get_individual_score(player_index_from_absolute_index(i));
										entries[count].sort.team_score =
											statborg_get_team_score(datum->signed_team);
										teams_with_players |= 1 << datum->team_byte;
									}
								}
								count++;
							}
						}
						array_quicksort(entries, count, sizeof(entries[0]), (t_session_summary_compare)sort_key_less_than, 0);
						output->player_count = (short)count;
						for (long j = 0; j < count; j++)
						{
							memcpy(&output->player_id_list[j], entries[j].player.xuid, sizeof(entries[j].player.xuid));
							memcpy(output->player_names[j], entries[j].player.properties.name, sizeof(output->player_names[j]));
							output->player_scores[j] = entries[j].sort.score;
							output->player_teams[j] = entries[j].player.properties.team;
							memcpy(&output->player_appearances[j], entries[j].player.properties.appearance,
								 sizeof(output->player_appearances[j]));
						}
						if (variant->teams_enabled && include_scores)
						{
							// Include teams with players even at zero points. The nonzero test also includes
							// NONE (-1), which statborg_get_team_score returns for an inactive team.
							output->team_mask = 0;
							for (long team = 0; team < k_session_description_maximum_teams; team++)
							{
								long score = statborg_get_team_score(team);
								output->team_scores[team] = score;
								if (score || (teams_with_players & (1 << team)))
									output->team_mask |= 1 << team;
							}
						}
						result = true;
					}
				}
			}
		}
	}
	return result;
}
