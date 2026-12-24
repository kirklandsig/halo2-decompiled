/* A matchmaking hopper sets the party sizes, ratings and start delays for a playlist.
   The file multiplayer_hopper.dat holds 16 hoppers followed by their map lists.
   The session's matchmaking_list_index selects a slot in g_matchmaking_hoppers. */

#ifndef MATCHMAKING_HOPPER_H
#define MATCHMAKING_HOPPER_H

#include "base_definitions.h"
#include <stddef.h>

enum
{
	k_matchmaking_hopper_count = 16,
	k_matchmaking_hopper_language_count = 9,
	k_matchmaking_hopper_rating_count = 128,
	k_matchmaking_hopper_maximum_players = 16,
};

/* Types 1 and 2 match individuals. Types 3 through 5 form teams.
   Types 1 and 3 accept any party that fits in a game. Type 2 accepts only solo players.
   Type 4 sets explicit party limits. Type 5 accepts parties up to the size of a team. */
enum e_matchmaking_hopper_type
{
	_matchmaking_hopper_type_players = 1,
	_matchmaking_hopper_type_players_alone = 2,
	_matchmaking_hopper_type_teams = 3,
	_matchmaking_hopper_type_teams_party_limits = 4,
	_matchmaking_hopper_type_teams_party_of_team = 5,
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
	long party_team_spread;
};

/* The user interface reads the current language's text for hopper_name and hopper_description.
   The description path is multiplayer\matchmaking_hopper_descriptions. */
struct s_surface_description
{
	long type;
	/* In game_variant_get_map_status, 0 means unchecked or no hopper selected (NONE).
	   A result of 1 means all maps are present, 2 means a map is missing or the list is unreadable
	   and 3 means the hopper is invalid. */
	long map_status;
	dword identifier; /* Identifiers range from 1 to 100 and are independent of the slot index. */
	char names[k_matchmaking_hopper_language_count][0x10];
	char descriptions[k_matchmaking_hopper_language_count][0x80];
	/* Each rating from 0 to 127 indexes the highest rating it can match. */
	char highest_matched_rating[k_matchmaking_hopper_rating_count];
	long field_59c; /* The host adds extra time to this gathering limit in milliseconds. */
	long field_5a0; /* Built-in hoppers scale their start delays from this maximum in milliseconds. */
	/* Entry zero is the delay in milliseconds for one player. A full game has no delay.
	   A delay of 0x7fffffff rules out a start with that many players. */
	long start_delays[k_matchmaking_hopper_maximum_players];
	long required_level;
	bool is_always_listed;
	byte unknown5e9[3];
	/* The hopper type selects the limits stored at offset 0x5ec. */
	union
	{
		s_matchmaking_hopper_players players;
		s_matchmaking_hopper_teams teams;
	};
};
typedef s_surface_description s_matchmaking_hopper;

typedef char assert_matchmaking_hopper_players_size[(sizeof(s_matchmaking_hopper_players) == 0x8) ? 1 : -1];
typedef char assert_matchmaking_hopper_teams_size[(sizeof(s_matchmaking_hopper_teams) == 0x28) ? 1 : -1];
typedef char assert_matchmaking_hopper_size[(sizeof(s_matchmaking_hopper) == 0x614) ? 1 : -1];
typedef char assert_matchmaking_hopper_ratings[(offsetof(s_matchmaking_hopper, highest_matched_rating) == 0x51c) ? 1 : -1];
typedef char assert_matchmaking_hopper_start_delays[(offsetof(s_matchmaking_hopper, start_delays) == 0x5a4) ? 1 : -1];
typedef char assert_matchmaking_hopper_limits[(offsetof(s_matchmaking_hopper, required_level) == 0x5e4) ? 1 : -1];

/* Sign-in starts the hopper file request. The fields through size occupy the first 0x2c bytes
   of s_pending_message_header. Here count holds the request kind and flag 0x2 marks the hoppers as loaded. */
struct s_game_variant_globals
{
	dword unknown0;
	dword flags;
	word count;
	word state;
	long unknown0c;
	long unknown10;
	long values[3];
	long pending_index;
	void *data;
	long size;
	long capacity;
};

extern s_game_variant_globals g_matchmaking_hopper_request;
extern s_surface_description g_matchmaking_hoppers[16];

s_surface_description *matchmaking_hopper_get(long index);
bool matchmaking_hopper_is_valid(s_surface_description *hopper);

static inline bool matchmaking_hoppers_available(void)
{
	return g_matchmaking_hopper_request.count && (g_matchmaking_hopper_request.flags & 2);
}

static inline bool matchmaking_hopper_valid(long index)
{
	bool result = false;

	if (index >= 0 && index < 16 && matchmaking_hoppers_available())
	{
		result = matchmaking_hopper_is_valid(&g_matchmaking_hoppers[index]);
	}
	return result;
}

/* Rating updates, statistics and identifier searches use this inline form of matchmaking_hopper_get.
   The player level calculation in matchmaking_session_rate_players uses it for the same lookup
   as session_summary_get_player_value. */
static inline s_surface_description *matchmaking_hopper_at(long index)
{
	s_surface_description *result = NULL;

	if (matchmaking_hopper_valid(index))
	{
		result = &g_matchmaking_hoppers[index];
	}
	return result;
}

#endif
