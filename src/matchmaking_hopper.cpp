// @flags /O2 /Ob1 /Gr
/* Matchmaking checks each hopper's rating and player limits before using it.
   For built-in hoppers the game also calculates how long to wait for more players
   at each possible player count. */

#include "base_definitions.h"
#include "matchmaking_hopper.h"

enum
{
	k_matchmaking_hopper_maximum_identifier = 100
};

/* matchmaking_hopper_is_valid runs this check before the one for the hopper type.
   Every rating must be able to match itself, and no rating can exceed 127. */
// @retail 0x193560
bool matchmaking_hopper_verify_common(s_matchmaking_hopper *hopper)
{
	bool valid;
	dword rating;

	valid = (hopper->type == _matchmaking_hopper_type_players_alone ||
		hopper->type == _matchmaking_hopper_type_players ||
		hopper->type == _matchmaking_hopper_type_teams_party_limits ||
		hopper->type == _matchmaking_hopper_type_teams ||
		hopper->type == _matchmaking_hopper_type_teams_party_of_team) &&
		hopper->map_status >= _hopper_map_status_unknown && hopper->map_status < k_hopper_map_status_count &&
		hopper->identifier > 0 && hopper->identifier <= k_matchmaking_hopper_maximum_identifier;
	for (rating = 0; rating < k_matchmaking_hopper_rating_count; rating++)
	{
		valid = valid && hopper->highest_matched_rating[rating] >= (long)rating &&
			hopper->highest_matched_rating[rating] <= k_matchmaking_hopper_maximum_rating;
	}
	return valid;
}

// Solo and party playlists without teams set limits for the whole game.
// @retail 0x193610
byte matchmaking_hopper_verify_players(s_matchmaking_hopper *hopper)
{
	long minimum_count = hopper->players.minimum_count;
	if (minimum_count >= 1)
	{
		long maximum_count = hopper->players.maximum_count;
		if (maximum_count <= k_matchmaking_hopper_maximum_players && minimum_count <= maximum_count)
		{
			return true;
		}
	}
	return false;
}

// With explicit party limits, each team needs at least two players and room for the largest party.
// The allowed imbalance must fit within the range of team sizes.
// @retail 0x193630
byte matchmaking_hopper_verify_teams_party_limits(s_matchmaking_hopper *hopper)
{
	long team_count = hopper->teams.count;
	if (team_count > 1 && team_count <= k_matchmaking_hopper_maximum_players)
	{
		long minimum_size = hopper->teams.minimum_size;
		if (minimum_size > 1)
		{
			long maximum_size = hopper->teams.maximum_size;
			if (maximum_size <= k_matchmaking_hopper_maximum_players / team_count && minimum_size <= maximum_size)
			{
				long minimum_party_size = hopper->teams.minimum_party_size;
				if (minimum_party_size > 0)
				{
					long maximum_party_size = hopper->teams.maximum_party_size;
					if (maximum_party_size <= maximum_size && minimum_party_size <= maximum_party_size)
					{
						long maximum_imbalance = hopper->teams.maximum_imbalance;
						if (maximum_imbalance >= 0 && maximum_imbalance <= maximum_size - minimum_size)
						{
							return true;
						}
					}
				}
			}
		}
	}
	return false;
}

// Without explicit party limits, teams of one are allowed.
// @retail 0x1936a0
byte matchmaking_hopper_verify_teams(s_matchmaking_hopper *hopper)
{
	long team_count = hopper->teams.count;
	if (team_count > 1 && team_count <= k_matchmaking_hopper_maximum_players)
	{
		long minimum_size = hopper->teams.minimum_size;
		if (minimum_size >= 1)
		{
			long maximum_size = hopper->teams.maximum_size;
			if (maximum_size <= k_matchmaking_hopper_maximum_players / team_count && minimum_size <= maximum_size)
			{
				return true;
			}
		}
	}
	return false;
}

/* Types 3 and 5 use the same team size check. They share one copy of this code in the original. */
byte matchmaking_hopper_verify_teams_party_of_team(s_matchmaking_hopper *hopper)
{
	long team_count = hopper->teams.count;
	if (team_count > 1 && team_count <= k_matchmaking_hopper_maximum_players)
	{
		long minimum_size = hopper->teams.minimum_size;
		if (minimum_size >= 1)
		{
			long maximum_size = hopper->teams.maximum_size;
			if (maximum_size <= k_matchmaking_hopper_maximum_players / team_count && minimum_size <= maximum_size)
			{
				return true;
			}
		}
	}
	return false;
}

// Each open slot adds an equal share of the longest delay in milliseconds.
// A full game skips the division because the minimum and maximum can be equal.
// @retail 0x1939f0
void matchmaking_hopper_build_player_start_delays(
	long longest_delay, long minimum_count, long maximum_count, long *start_delays)
{
	for (long player_count = 1; player_count <= k_matchmaking_hopper_maximum_players; player_count++)
	{
		long start_delay;

		if (player_count < minimum_count || player_count > maximum_count)
			start_delay = k_matchmaking_hopper_no_start;
		else if (player_count == maximum_count)
			start_delay = 0;
		else
			start_delay = longest_delay * (maximum_count - player_count) / (maximum_count - minimum_count);
		start_delays[player_count - 1] = start_delay;
	}
}

/* The delay uses the average number of players per team rounded down. With two teams, six and
   seven players therefore have the same delay if both counts are allowed. */
// @retail 0x193a50
void matchmaking_hopper_build_team_start_delays(
	long *start_delays, long team_count, long maximum_size, long minimum_size, long longest_delay)
{
	long maximum_count = team_count * maximum_size;
	long minimum_count = team_count * minimum_size;

	for (long player_count = 1; player_count <= k_matchmaking_hopper_maximum_players; player_count++)
	{
		long start_delay;

		if (player_count < minimum_count || player_count > maximum_count)
			start_delay = k_matchmaking_hopper_no_start;
		else if (player_count == maximum_count)
			start_delay = 0;
		else
			start_delay = (maximum_size - player_count / team_count) * longest_delay / (maximum_size - minimum_size);
		start_delays[player_count - 1] = start_delay;
	}
}
