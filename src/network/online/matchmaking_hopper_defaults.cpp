// @flags /O2 /Ob1 /Gr
/* The seven built-in hoppers, the matchmaking playlists that the game uses when the download of the online
   list fails. matchmaking_hopper_file_initialize in matchmaking_hopper_list.cpp puts them in slots 0 to 6.
   matchmaking_hopper_build_default, at the end, is the place to begin: it has the
   team sizes, party rules and times of each playlist. The builders above it work out the start delay
   for each player count, and matchmaking_hopper_build_common adds what all playlists share, the text
   from the user interface and the level limits. */

#include "base_definitions.h"
#include <xtl.h>
#include <wchar.h>
#include <string.h>
#include "globals.h"
#include "language.h"
#include "matchmaking_hopper_defaults.h"
#include "localized_string_tables.h"
#include "localized_string_table_records.h"
#include "unicode_strings.h"
#include "utf8_string.h"
#include "matchmaking_hopper.h"
#include "value_limits.h"
#include "ui_definition.h"

enum
{
	/* The longest start delays for matches that have room for more players. The wait gets shorter
	   as the match fills up, in steps for teams. A full match has no delay, even at the minimum count. */
	k_start_delay_30_seconds_ms = 30000,
	k_start_delay_45_seconds_ms = 45000,
	/* The host gives up if the match is still not ready to start about this long after the last new high in
	   player count (matchmaking_update_gathering). */
	k_gather_limit_120_seconds_ms = 120000,
	k_gather_limit_150_seconds_ms = 150000,
	k_gather_limit_300_seconds_ms = 300000,

	/* String handles of the names and descriptions in the list game_variant_strings of the user interface.
	   The high byte holds the string length (string_handles.h). */
	_hopper_string_solo_name = 0x90007a4,
	_hopper_string_solo_description = 0xf0007a5,
	_hopper_string_small_team_name = 0x100007a6,
	_hopper_string_small_team_description = 0x160007a7,
	_hopper_string_duel_name = 0x120007a8,
	_hopper_string_duel_description = 0x180007a9,
	_hopper_string_large_team_name = 0xe0007aa,
	_hopper_string_large_team_description = 0x140007ab,
	_hopper_string_small_whole_team_name = 0x1a0007ac,
	_hopper_string_small_whole_team_description = 0x200007ad,
	_hopper_string_large_whole_team_name = 0x180007ae,
	_hopper_string_large_whole_team_description = 0x1e0007af,
	_hopper_string_unrestricted_team_name = 0x190007b0,
	_hopper_string_unrestricted_team_description = 0x1f0007b1
};

/* Teams that parties of any size can join. If allows_uneven_teams is set, they can differ by one player. */
struct s_hopper_team_settings
{
	long count;
	long minimum_size;
	long maximum_size;
	bool allows_uneven_teams;
	byte unknown0d[3];
};

/* Teams that are one party each. The players of such a party come from one clan. */
struct s_hopper_whole_team_settings
{
	long count;
	long minimum_size;
	long maximum_size;
	long maximum_imbalance;
};

/* The number by which leaderboards know a hopper, from 1 to 100. The builders pass it by value in this record. */
struct s_hopper_identifier
{
	dword value;
};

/* An s_matchmaking_hopper as the builders write it. The settings are split by type, so each builder copies
   only its own. Where s_matchmaking_hopper_teams has maximum_imbalance, teams that any party can join have
   the single byte allows_uneven_teams. */
struct s_built_hopper
{
	long type;
	long map_status;
	s_hopper_identifier identifier;
	char names[k_language_count][k_matchmaking_hopper_name_length];
	char descriptions[k_language_count][k_matchmaking_hopper_description_length];
	char highest_matched_level[k_matchmaking_hopper_level_count];
	long gather_time_limit_milliseconds;
	long maximum_start_delay_milliseconds;
	long start_delays[k_matchmaking_hopper_maximum_players];
	long required_level;
	bool is_always_listed;
	byte unknown5e9[3];
	union
	{
		s_matchmaking_hopper_players players;
		s_hopper_team_settings team;
		s_matchmaking_hopper_teams party_limited_teams;
		s_hopper_whole_team_settings whole_teams;
	} settings;
};
CHECK_SIZE(s_built_hopper, sizeof(s_matchmaking_hopper));
CHECK_OFFSET(s_built_hopper, required_level, offsetof(s_matchmaking_hopper, required_level));
CHECK_OFFSET(s_built_hopper, settings, offsetof(s_matchmaking_hopper, players));

/* Copies one string of the table into the buffer as UTF-16. The buffer stays untouched if the table is unloaded.
   This is the inline form of string_table_get_string. */
__forceinline void hopper_string_table_get(s_string_table *table, long first, long count, long string_handle, word *buffer)
{
	if (table->loaded)
	{
		word string[k_localized_text_capacity];

		utf8_string_to_utf16_string(string_table_find(table, first, count, string_handle), string, k_localized_text_capacity);
		wcsncpy((wchar_t *)buffer, (wchar_t *)string, k_localized_text_capacity - 1);
		buffer[k_localized_text_capacity - 1] = 0;
	}
}

/* Copies one string of a string list into the buffer, in the current language. The buffer stays untouched if the
   table of that language is unloaded. The caller checks tag_index for NONE, so this lookup can skip the first
   check in localized_text_copy. */
__forceinline void hopper_string_get(long tag_index, long string_handle, word *buffer)
{
	get_current_language();
	s_unicode_string_list const *list = (s_unicode_string_list *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
	s_string_table_globals *tables = (s_string_table_globals *)g_globals_tag;

	hopper_string_table_get(&tables->tables[g_game_language], list->languages[g_game_language].first,
		list->languages[g_game_language].count, string_handle, buffer);
}

/* Fills in the settings common to all built-in hoppers, including level limits and start delays.
   The UI supplies one string list for both names and descriptions. With the list and its table loaded,
   every language slot receives the text in the current language.
   The gap between a player's level and the highest permitted opponent level grows in steps,
   then shrinks as the player approaches the level cap. */
// @retail 0x1936e0
void matchmaking_hopper_build_common(s_built_hopper *hopper, long type, s_hopper_identifier identifier,
	long description_string, long maximum_start_delay_milliseconds, long const *start_delays,
	long gather_time_limit_milliseconds, long name_string)
{
	word text[k_localized_text_capacity];
	s_user_interface_shared_globals *shared_globals;
	long i;

	text[0] = 0;
	hopper->type = type;
	hopper->map_status = _hopper_map_status_unknown;
	hopper->identifier = identifier;
	shared_globals = ui_shared_globals_get();
	if (shared_globals && shared_globals->game_variant_strings.tag_index != NONE)
	{
		long string_list_index = shared_globals->game_variant_strings.tag_index;

		for (long name_index = 0; name_index < k_language_count; ++name_index)
		{
			hopper_string_get(string_list_index, name_string, text);
			utf16_string_to_utf8_string(text, hopper->names[name_index], sizeof(hopper->names[0]));
		}
		for (long description_index = 0; description_index < k_language_count; ++description_index)
		{
			hopper_string_get(string_list_index, description_string, text);
			utf16_string_to_utf8_string(text, hopper->descriptions[description_index], sizeof(hopper->descriptions[0]));
		}
	}

	/* the highest level that each level can meet */
	for (i = 0; i <= 5; i++)
		hopper->highest_matched_level[i] = PIN(i + 5, i, k_matchmaking_hopper_maximum_level);
	for (i = 6; i <= 15; i++)
		hopper->highest_matched_level[i] = PIN(i + 6, i, k_matchmaking_hopper_maximum_level);
	for (i = 16; i <= 25; i++)
		hopper->highest_matched_level[i] = PIN(i + 7, i, k_matchmaking_hopper_maximum_level);
	for (i = 26; i <= 30; i++)
		hopper->highest_matched_level[i] = PIN(i + 8, i, k_matchmaking_hopper_maximum_level);
	for (i = 31; i <= 35; i++)
		hopper->highest_matched_level[i] = PIN(i + 9, i, k_matchmaking_hopper_maximum_level);
	for (i = 36; i <= k_matchmaking_hopper_maximum_level; i++)
		hopper->highest_matched_level[i] = PIN(i + 10, i, k_matchmaking_hopper_maximum_level);

	hopper->gather_time_limit_milliseconds = gather_time_limit_milliseconds;
	hopper->maximum_start_delay_milliseconds = maximum_start_delay_milliseconds;
	long const *start_delay_input = start_delays;
	for (i = 0; i < k_matchmaking_hopper_maximum_players; i++)
	{
		hopper->start_delays[i] = *start_delay_input;
		++start_delay_input;
	}
}

/* Builds a hopper for teams with limits on the size of a party. */
// @retail 0x193ac0
void matchmaking_hopper_build_limited_teams(s_built_hopper *hopper, long name_string, long description_string,
	s_hopper_identifier identifier, long maximum_start_delay_milliseconds,
	s_matchmaking_hopper_teams const *settings, long gather_time_limit_milliseconds)
{
	long start_delays[k_matchmaking_hopper_maximum_players];

	matchmaking_hopper_build_team_start_delays(start_delays, settings->count,
		settings->maximum_size, settings->minimum_size, maximum_start_delay_milliseconds);
	matchmaking_hopper_build_common(hopper, _matchmaking_hopper_type_teams_party_limits, identifier,
		description_string, maximum_start_delay_milliseconds, start_delays, gather_time_limit_milliseconds, name_string);
	hopper->settings.party_limited_teams = *settings;
}

/* Builds a hopper for teams that take any party that fits in the match, even if it must split across teams. */
// @retail 0x193b30
void matchmaking_hopper_build_teams(s_built_hopper *hopper, long name_string, long description_string,
	s_hopper_identifier identifier, long maximum_start_delay_milliseconds,
	s_hopper_team_settings const *settings, long gather_time_limit_milliseconds)
{
	long start_delays[k_matchmaking_hopper_maximum_players];

	matchmaking_hopper_build_team_start_delays(start_delays, settings->count,
		settings->maximum_size, settings->minimum_size, maximum_start_delay_milliseconds);
	matchmaking_hopper_build_common(hopper, _matchmaking_hopper_type_teams, identifier,
		description_string, maximum_start_delay_milliseconds, start_delays, gather_time_limit_milliseconds, name_string);
	hopper->settings.team = *settings;
}

/* Builds a hopper for games without teams, either for single players only or for any party that fits. */
// @retail 0x193ba0
void matchmaking_hopper_build_players(bool solo_only, s_built_hopper *hopper, long name_string,
	long description_string, s_hopper_identifier identifier, s_matchmaking_hopper_players const *settings,
	long gather_time_limit_milliseconds, long maximum_start_delay_milliseconds)
{
	long start_delays[k_matchmaking_hopper_maximum_players];

	matchmaking_hopper_build_player_start_delays(maximum_start_delay_milliseconds,
		settings->minimum_count, settings->maximum_count, start_delays);
	matchmaking_hopper_build_common(hopper,
		solo_only ? _matchmaking_hopper_type_players_alone : _matchmaking_hopper_type_players,
		identifier, description_string, maximum_start_delay_milliseconds, start_delays,
		gather_time_limit_milliseconds, name_string);
	hopper->settings.players = *settings;
}

/* Builds a hopper for teams that are one clan party each. The start delay is zero at every permitted player count. */
// @retail 0x193c00
void matchmaking_hopper_build_whole_teams(s_built_hopper *hopper, long name_string, long description_string,
	s_hopper_identifier identifier, s_hopper_whole_team_settings const *settings,
	long gather_time_limit_milliseconds)
{
	long start_delays[k_matchmaking_hopper_maximum_players];

	matchmaking_hopper_build_team_start_delays(start_delays, settings->count,
		settings->maximum_size, settings->minimum_size, 0);
	matchmaking_hopper_build_common(hopper, _matchmaking_hopper_type_teams_party_of_team, identifier,
		description_string, 0, start_delays, gather_time_limit_milliseconds, name_string);
	hopper->settings.whole_teams = *settings;
}

/* Fills in the built-in hopper for an e_default_hopper index. Other indices leave the hopper zeroed,
   so it fails the validity check. */
// @retail 0x193c70
void matchmaking_hopper_build_default(s_built_hopper *hopper, long index)
{
	s_hopper_whole_team_settings whole_team_settings;
	s_hopper_team_settings team_settings;
	memset(hopper, 0, sizeof(*hopper));
	switch (index)
	{
	case _default_hopper_solo:
	{
		s_hopper_identifier identifier = {1};
		s_matchmaking_hopper_players settings;

		settings.minimum_count = 4;
		settings.maximum_count = 8;
		matchmaking_hopper_build_players(true, hopper, _hopper_string_solo_name, _hopper_string_solo_description,
			identifier, &settings, k_gather_limit_150_seconds_ms, k_start_delay_30_seconds_ms);
		break;
	}
	case _default_hopper_small_team:
	{
		s_hopper_identifier identifier = {2};
		s_matchmaking_hopper_teams settings;

		memset(&settings, 0, sizeof(settings));
		settings.count = 2;
		settings.minimum_size = 3;
		settings.maximum_size = 4;
		settings.maximum_imbalance = 0;
		settings.minimum_party_size = 1;
		settings.maximum_party_size = 4;
		settings.party_team_limits = true;
		settings.party_team_minimum = 3;
		settings.party_team_maximum = 4;
		settings.party_team_spread = 0;
		matchmaking_hopper_build_limited_teams(hopper, _hopper_string_small_team_name,
			_hopper_string_small_team_description, identifier, k_start_delay_30_seconds_ms,
			&settings, k_gather_limit_150_seconds_ms);
		break;
	}
	case _default_hopper_duel:
	{
		s_hopper_identifier identifier = {3};
		s_matchmaking_hopper_players settings;

		settings.minimum_count = 2;
		settings.maximum_count = 2;
		matchmaking_hopper_build_players(true, hopper, _hopper_string_duel_name, _hopper_string_duel_description,
			identifier, &settings, k_gather_limit_120_seconds_ms, k_start_delay_30_seconds_ms);
		break;
	}
	case _default_hopper_large_team:
	{
		s_hopper_identifier identifier = {4};
		s_matchmaking_hopper_teams settings;

		memset(&settings, 0, sizeof(settings));
		settings.count = 2;
		settings.minimum_size = 5;
		settings.maximum_size = 8;
		settings.maximum_imbalance = 1;
		settings.minimum_party_size = 1;
		settings.maximum_party_size = 5;
		settings.party_team_limits = true;
		settings.party_team_minimum = 3;
		settings.party_team_maximum = 5;
		settings.party_team_spread = 2;
		matchmaking_hopper_build_limited_teams(hopper, _hopper_string_large_team_name,
			_hopper_string_large_team_description, identifier, k_start_delay_45_seconds_ms,
			&settings, k_gather_limit_300_seconds_ms);
		break;
	}
	case _default_hopper_small_whole_team:
	{
		s_hopper_identifier identifier = {0x19};
		memset(&whole_team_settings, 0, sizeof(whole_team_settings));
		whole_team_settings.count = 2;
		whole_team_settings.minimum_size = 3;
		whole_team_settings.maximum_size = 4;
		whole_team_settings.maximum_imbalance = 0;
		matchmaking_hopper_build_whole_teams(hopper, _hopper_string_small_whole_team_name,
			_hopper_string_small_whole_team_description, identifier, &whole_team_settings,
			k_gather_limit_120_seconds_ms);
		break;
	}
	case _default_hopper_large_whole_team:
	{
		s_hopper_identifier identifier = {0x1a};
		memset(&whole_team_settings, 0, sizeof(whole_team_settings));
		whole_team_settings.count = 2;
		whole_team_settings.minimum_size = 6;
		whole_team_settings.maximum_size = 8;
		whole_team_settings.maximum_imbalance = 2;
		matchmaking_hopper_build_whole_teams(hopper, _hopper_string_large_whole_team_name,
			_hopper_string_large_whole_team_description, identifier, &whole_team_settings,
			k_gather_limit_120_seconds_ms);
		break;
	}
	case _default_hopper_unrestricted_team:
	{
		s_hopper_identifier identifier = {5};
		memset(&team_settings, 0, sizeof(team_settings));
		team_settings.count = 2;
		team_settings.minimum_size = 2;
		team_settings.maximum_size = 4;
		team_settings.allows_uneven_teams = true;
		matchmaking_hopper_build_teams(hopper, _hopper_string_unrestricted_team_name,
			_hopper_string_unrestricted_team_description, identifier, k_start_delay_30_seconds_ms,
			&team_settings, k_gather_limit_150_seconds_ms);
		break;
	}
	}
}
