// @flags /O2 /arch:SSE /Gr
/* The party host collects levels and ratings for the selected hopper (matchmaking playlist) and checks that every
   machine has its maps. The search uses the lowest, highest and average levels of the party. */

#include "base_definitions.h"
#include "session_states.h"
#include "matchmaking_hopper.h"
#include "matchmaking_player_levels.h"
#include "network_session_membership.h"

// Collects the party's levels and ratings for the hopper and sets the level range and average for the search.
// The host waits for every non-guest's level and rating. A roster change, a failed map check or
// a party with no levels once the ratings are in ends matchmaking.
// @retail 0x72540
void matchmaking_update_player_levels(c_session_state_matchmaking *state)
{
	c_network_game_session *session = state->owner->party_session;
	s_matchmaking_setup *setup = (s_matchmaking_setup *)state;

	// Check each live player against the saved summary and collect missing levels and ratings.
	if (state->status == _matchmaking_status_running)
	{
		if (setup->player_count == session->player_count)
		{
			long pending_players = 0;
			for (long player_index = 0; player_index < MAXIMUM_PLAYERS_PER_SESSION; player_index++)
			{
				if (session->player_mask & (1 << player_index))
				{
					s_network_session_player *player = &session->players[player_index];
					long summary_index = session_summary_find_player(
						(s_session_summary *)setup->party_list, (long)&player->user_id);
					if (summary_index != NONE)
					{
						long &level = setup->hopper_levels[summary_index];
						// Guests share an account and have no level of their own.
						if (!(player->user_flags & k_user_guest_number_mask))
						{
							if (level == NONE || setup->hopper_ratings[summary_index] == NONE)
							{
								s_player_properties *properties = (s_player_properties *)player->assigned_properties;
								pending_players++;
								if (properties->matchmaking_list_index == setup->hopper_index &&
									properties->hopper_rating != NONE && properties->hopper_level != NONE)
								{
									level = properties->hopper_level;
									setup->hopper_ratings[summary_index] = properties->hopper_rating;
									pending_players--;
								}
							}
						}
						else
						{
							level = NONE;
							setup->hopper_ratings[summary_index] = NONE;
						}
					}
					else
						state->status = _matchmaking_status_party_changed;
				}
			}
			setup->has_all_levels_and_ratings = pending_players == 0;
		}
		else
			state->status = _matchmaking_status_party_changed;
	}

	// Every machine must have the maps, including machines whose ratings are still pending.
	if (state->status == _matchmaking_status_running)
	{
		for (long member_index = 0; member_index < session->member_count; member_index++)
		{
			if (session->members[member_index].properties.hopper_map_status[setup->hopper_index] != _hopper_map_status_present)
			{
				state->status = _matchmaking_status_party_changed;
				break;
			}
		}
	}

	// Set the search range and average from players with a level in this playlist.
	if (state->status == _matchmaking_status_running && setup->has_all_levels_and_ratings)
	{
		long highest_level = 0;
		long level_sum = 0;
		long rated_players = 0;
		long lowest_level = k_matchmaking_hopper_maximum_level;
		long *levels = setup->hopper_levels;
		for (long summary_index = 0; summary_index < setup->player_count; summary_index++)
		{
			long level = levels[summary_index];
			if (level != NONE)
			{
				if (lowest_level > level)
					lowest_level = level;
				if (highest_level <= level)
					highest_level = level;
				level_sum += level;
				rated_players++;
			}
		}
		if (rated_players > 0)
		{
			setup->minimum_level = lowest_level;
			setup->maximum_level = highest_level;
			setup->average_level = level_sum / rated_players;
		}
		else
			state->status = _matchmaking_status_inactive;
	}
}
