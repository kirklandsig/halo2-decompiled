/* A matchmaking hopper sets the party sizes, level limits and start delays for a playlist.
   The file multiplayer_hopper.dat holds 16 hoppers followed by their map lists.
   The session's matchmaking_list_index selects a slot in g_matchmaking_hoppers. */

#ifndef MATCHMAKING_HOPPER_H
#define MATCHMAKING_HOPPER_H

#include "base_definitions.h"
#include "languages.h"
#include <stddef.h>
#include "pending_messages.h"
#include "layout_checks.h"

enum
{
	k_matchmaking_hopper_count = 16,
	k_matchmaking_hopper_name_length = 0x10,
	k_matchmaking_hopper_description_length = 0x80,
	k_matchmaking_hopper_level_count = 128,
	k_matchmaking_hopper_maximum_level = k_matchmaking_hopper_level_count - 1,
	k_matchmaking_hopper_maximum_players = 16,
	k_matchmaking_hopper_no_start = 0x7fffffff, /* the start delay for a player count that cannot play */
};

/* Types 1 and 2 match individuals. Types 3 through 5 form teams.
   Types 1 and 3 accept any party that fits in a game. Type 2 accepts only solo players.
   Type 4 sets explicit party limits. Type 5 requires a party from one clan, within the team's
   minimum and maximum sizes. Each such party forms a team. */
enum e_matchmaking_hopper_type
{
	_matchmaking_hopper_type_players = 1,
	_matchmaking_hopper_type_players_alone = 2,
	_matchmaking_hopper_type_teams = 3,
	_matchmaking_hopper_type_teams_party_limits = 4,
	_matchmaking_hopper_type_teams_party_of_team = 5,
};

/* Whether a machine has the maps of a hopper (matchmaking_hopper_get_map_status). Each member of a
   session reports it for all sixteen hoppers. */
enum e_hopper_map_status
{
	_hopper_map_status_unknown,          /* not checked yet, or no hopper selected */
	_hopper_map_status_present,
	_hopper_map_status_missing,          /* a map is missing or the list of maps cannot be read */
	_hopper_map_status_invalid_hopper,

	k_hopper_map_status_count
};

/* Types 1 and 2 give the player limits for the whole game. */
struct s_matchmaking_hopper_players
{
	long minimum_count;
	long maximum_count;
};

/* Types 3 through 5 give the player limits per team. The imbalance is the difference in
   player count between the largest and smallest teams. */
struct s_matchmaking_hopper_teams
{
	long count;
	long minimum_size;
	long maximum_size;
	/* Type 3 uses only the low byte as a flag allowing a difference of one player. */
	long maximum_imbalance;
	/* Only type 4 uses the remaining fields. A party within the first pair of limits may join.
	   If party_team_limits is set, the last three fields govern parties that form teams of their own. */
	long minimum_party_size;
	long maximum_party_size;
	bool party_team_limits;
	byte unknown605[3];
	long party_team_minimum;
	long party_team_maximum;
	long party_team_spread; /* the last such party in roster order can have at most this many players more than the first */
};

/* One playlist in the loaded list. The game keeps these settings in memory and reads the
   corresponding map list from disk when it needs it. s_built_hopper in matchmaking_hopper_defaults.cpp
   splits the team settings by type to copy just the fields each preset supplies. */
struct s_matchmaking_hopper
{
	long type;       /* e_matchmaking_hopper_type selects players or teams below */
	long map_status; /* e_hopper_map_status, cached on the first map check */
	dword identifier; /* 1 to 100, independent of the slot in the list */

	/* The menus read the UTF-8 text for the current language. */
	char names[k_language_count][k_matchmaking_hopper_name_length];
	char descriptions[k_language_count][k_matchmaking_hopper_description_length];

	/* A matchmaking level runs from 0 to 127. Each entry gives the highest level that its own level can match. */
	char highest_matched_level[k_matchmaking_hopper_level_count];

	/* Only a new high in player count restarts both the gather timeout and the start delay. */
	long gather_time_limit_milliseconds; /* The host adds a random adjustment that can lengthen or shorten the wait. */
	long maximum_start_delay_milliseconds; /* Built-in playlists scale the delays below from this value. */
	/* Milliseconds by player count minus one. A full game starts at once.
	   k_matchmaking_hopper_no_start marks counts outside the allowed range. */
	long start_delays[k_matchmaking_hopper_maximum_players];

	long required_level; /* Minimum Bungie.net access level for every player in the party. */
	bool is_always_listed; /* Show the playlist below that level without waiving the entry requirement. */
	byte unknown5e9[3];

	union
	{
		s_matchmaking_hopper_players players;
		s_matchmaking_hopper_teams teams;
	};
};

CHECK_SIZE(s_matchmaking_hopper_players, 0x8);
CHECK_SIZE(s_matchmaking_hopper_teams, 0x28);
CHECK_SIZE(s_matchmaking_hopper, 0x614);
CHECK_OFFSET(s_matchmaking_hopper, highest_matched_level, 0x51c);
CHECK_OFFSET(s_matchmaking_hopper, start_delays, 0x5a4);
CHECK_OFFSET(s_matchmaking_hopper, required_level, 0x5e4);

/* Sign-in starts this request for the file with the hoppers. */
extern s_pending_request g_matchmaking_hopper_request;
extern s_matchmaking_hopper g_matchmaking_hoppers[k_matchmaking_hopper_count];

/* Return the hopper in the requested slot. Return NULL if the list is unavailable, index is outside
   0 to 15 or the slot fails validation. */
s_matchmaking_hopper *matchmaking_hopper_get(long index);

/* Returns true if the hopper passes the common checks and the checks for its type.
   A missing map does not invalidate the rules. */
bool matchmaking_hopper_is_valid(s_matchmaking_hopper *hopper);

/* Returns true when the file request has data. No slot can be used before then. */
static inline bool matchmaking_hoppers_available(void)
{
	return g_matchmaking_hopper_request.kind &&
		(g_matchmaking_hopper_request.all_flags & _pending_request_has_data_flag);
}

/* Returns true if the list is available, the index is in range and the hopper's rules are valid. */
static inline bool matchmaking_hopper_valid(long index)
{
	bool result = false;

	if (index >= 0 && index < k_matchmaking_hopper_count && matchmaking_hoppers_available())
	{
		result = matchmaking_hopper_is_valid(&g_matchmaking_hoppers[index]);
	}
	return result;
}

/* Return the hopper in the requested slot, or NULL for an unavailable or invalid slot.
   Rating updates, statistics and identifier searches use this inline form of matchmaking_hopper_get.
   The player level calculation in matchmaking_session_rate_players uses it for the same lookup as
   session_summary_get_adjusted_level. */
static inline s_matchmaking_hopper *matchmaking_hopper_at(long index)
{
	s_matchmaking_hopper *result = NULL;

	if (matchmaking_hopper_valid(index))
	{
		result = &g_matchmaking_hoppers[index];
	}
	return result;
}

/* Returns true if the type, map status, identifier and level limits are valid.
   Each level must be able to match itself and its upper limit must be at most 127. */
bool __fastcall matchmaking_hopper_verify_common(s_matchmaking_hopper *hopper);

/* Returns true if the player counts are valid for a game without teams.
   Types 1 and 2 require 1 <= minimum_count <= maximum_count <= 16. */
byte __fastcall matchmaking_hopper_verify_players(s_matchmaking_hopper *hopper);

/* Returns true if the team, party and imbalance limits are valid for a hopper with explicit party limits.
   Type 4 requires at least two teams of at least two players, with at most 16 players in all.
   Party sizes must run from at least one to at most a full team. The allowed imbalance ranges
   from zero through maximum_size minus minimum_size. */
byte __fastcall matchmaking_hopper_verify_teams_party_limits(s_matchmaking_hopper *hopper);

/* Returns true if the team count and sizes are valid for teams that any party can join.
   Type 3 requires at least two teams of one or more players, with at most 16 players in all. */
byte __fastcall matchmaking_hopper_verify_teams(s_matchmaking_hopper *hopper);

/* Returns true if the team count and sizes are valid for teams that each consist of one clan party.
   Type 5 has the same team count and size limits as type 3.
   They share one copy of this code in the original. */
byte __fastcall matchmaking_hopper_verify_teams_party_of_team(s_matchmaking_hopper *hopper);

/* Builds the start delay table by player count for a game without teams. It fills all 16 entries.
   Within the allowed counts each open slot adds an equal share of longest_delay in milliseconds.
   Outside those counts the entry is k_matchmaking_hopper_no_start. */
void __fastcall matchmaking_hopper_build_player_start_delays(
	long longest_delay, long minimum_count, long maximum_count, long *start_delays);

/* Builds the start delay table by player count for a game with teams. It uses the team size limits
   and longest_delay in milliseconds. It rounds the average team size down, so six and seven players
   on two teams wait equally long if both counts are allowed. */
void __fastcall matchmaking_hopper_build_team_start_delays(
	long *start_delays, long team_count, long maximum_size, long minimum_size, long longest_delay);

#endif
