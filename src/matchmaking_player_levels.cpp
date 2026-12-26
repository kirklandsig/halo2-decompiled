// @flags /O2 /arch:SSE /Gr
/* The party host collects levels and ratings for the selected hopper and checks that every machine
   has its maps. The search uses the lowest, highest and average levels of the party. */

#include "base_definitions.h"
#include "session_states.h"
#include "matchmaking_hopper.h"
#include "matchmaking_player_levels.h"
#include "network_session_membership.h"

// A missing level or rating delays the search. A change to the roster or a failed map check ends it.
// The host also stops matchmaking if no player has a level once all the ratings are in.
// @retail 0x72540
void matchmaking_update_player_levels(c_session_state_matchmaking *state)
{
	c_network_game_session *session = state->owner->party_session;
	s_matchmaking_setup *setup = (s_matchmaking_setup *)state;
	if (state->status == _matchmaking_status_running)
	{
		if (setup->player_count == session->player_count)
		{
			long missing = 0;
			for (long i = 0; i < 16; i++)
			{
				if (session->player_mask & (1 << i))
				{
					s_network_session_player *player = &session->players[i];
					long index = session_summary_find_player((s_session_summary *)setup->summary, (long)&player->user_id);
					if (index != NONE)
					{
						long &level = setup->hopper_levels[index];
						// The low two bits hold the guest number.
						// Guests do not count toward the party's levels.
						if (!(player->user_flags & 3))
						{
							if (level == NONE || setup->hopper_ratings[index] == NONE)
							{
								s_player_properties *properties = (s_player_properties *)player->assigned_properties;
								missing++;
								if (properties->matchmaking_list_index == setup->hopper_index &&
									properties->hopper_rating != NONE && properties->hopper_level != NONE)
								{
									level = properties->hopper_level;
									setup->hopper_ratings[index] = properties->hopper_rating;
									missing--;
								}
							}
						}
						else
						{
							level = NONE;
							setup->hopper_ratings[index] = NONE;
						}
					}
					else
						state->status = _matchmaking_status_party_changed;
				}
			}
			setup->has_all_levels = missing == 0;
		}
		else
			state->status = _matchmaking_status_party_changed;
	}
	if (state->status == _matchmaking_status_running)
	{
		for (long i = 0; i < session->member_count; i++)
		{
			if (session->members[i].properties.hopper_map_status[setup->hopper_index] != _hopper_map_status_present)
			{
				state->status = _matchmaking_status_party_changed;
				break;
			}
		}
	}
	if (state->status == _matchmaking_status_running && setup->has_all_levels)
	{
		long maximum = 0;
		long total = 0;
		long count = 0;
		long minimum = k_matchmaking_hopper_rating_count - 1;
		long *levels = setup->hopper_levels;
		for (long i = 0; i < setup->player_count; i++)
		{
			long level = levels[i];
			if (level != NONE)
			{
				if (minimum > level)
					minimum = level;
				if (maximum <= level)
					maximum = level;
				total += level;
				count++;
			}
		}
		if (count > 0)
		{
			setup->minimum_level = minimum;
			setup->maximum_level = maximum;
			setup->average_level = total / count;
		}
		else
			state->status = _matchmaking_status_inactive;
	}
}
