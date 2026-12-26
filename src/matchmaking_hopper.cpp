// @flags /O2 /Ob1 /Gr
/* Matchmaking checks the level and player limits of each hopper (a matchmaking playlist) before using it.
   matchmaking_hopper_is_valid in matchmaking_hopper_list.cpp calls the checks, the common one first and then
   the one for the hopper's type. For built-in hoppers the game also calculates how long to wait for more
   players at each possible player count. */

#include "base_definitions.h"
#include "matchmaking_hopper.h"

enum
{
	k_matchmaking_hopper_maximum_identifier = 100
};

/* Checks the type, map status, identifier and level limits common to all hoppers.
   Each level must be able to match itself without exceeding the game's maximum level. */
// @retail 0x193560
bool matchmaking_hopper_verify_common(s_matchmaking_hopper *hopper)
{
	bool valid;
	dword level;

	valid = (hopper->type == _matchmaking_hopper_type_players_alone ||
		hopper->type == _matchmaking_hopper_type_players ||
		hopper->type == _matchmaking_hopper_type_teams_party_limits ||
		hopper->type == _matchmaking_hopper_type_teams ||
		hopper->type == _matchmaking_hopper_type_teams_party_of_team) &&
		hopper->map_status >= _hopper_map_status_unknown && hopper->map_status < k_hopper_map_status_count &&
		hopper->identifier > 0 && hopper->identifier <= k_matchmaking_hopper_maximum_identifier;
	for (level = 0; level < k_matchmaking_hopper_level_count; level++)
	{
		valid = valid && hopper->highest_matched_level[level] >= (long)level &&
			hopper->highest_matched_level[level] <= k_matchmaking_hopper_maximum_level;
	}
	return valid;
}

// Checks the minimum and maximum player counts for a game without teams, whether players join alone or in parties.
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

// Checks the team, party and imbalance limits for a hopper with explicit party limits.
// Each team needs at least two players and room for the largest party.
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

// Checks the team count and size limits for a hopper without explicit party limits.
// Teams of one are allowed, but all teams at maximum size must fit in the game.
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

/* Checks the team count and size limits for a hopper in which each party from one clan forms a team.
   Teams that any party can join have the same limits (matchmaking_hopper_verify_teams), and the original
   keeps one copy of the code for both. */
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

// Builds the start delay table by player count and rules out counts outside the hopper's limits.
// The delay is proportional to the number of open slots, rounded down to whole milliseconds.
// A full game gets a delay of zero even when the minimum and maximum are equal.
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

/* Builds the start delay table by player count for a game with teams. The delay uses the average number of
   players per team rounded down. With two teams, six and seven players therefore have the same delay if both
   counts are allowed. */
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
