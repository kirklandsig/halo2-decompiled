// @flags /O2 /Ob1 /Gr
/* When the game builds a local matchmaking file, it fills seven slots with built-in hoppers.
   Each hopper combines text from the user interface with rating limits, party rules and
   start delays for each player count. */

#include "base_definitions.h"
#include <xtl.h>
#include <wchar.h>
#include <string.h>
#include "globals.h"
#include "language.h"
#include "matchmaking_hopper_defaults.h"
#include "localized_string_tables.h"
#include "unicode_strings.h"
#include "utf8_string.h"
#include "matchmaking_hopper.h"

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))
#define k_datum_index_mask 0xffff

enum
{
	k_hopper_name_length = 0x10,
	k_hopper_description_length = 0x80,
	_matchmaking_hopper_map_status_unchecked = 0,
	k_matchmaking_hopper_maximum_rating = k_matchmaking_hopper_rating_count - 1,

	k_start_delay_30_seconds_ms = 30000,
	k_start_delay_45_seconds_ms = 45000,
	k_gather_limit_120_seconds_ms = 120000,
	k_gather_limit_150_seconds_ms = 150000,
	k_gather_limit_300_seconds_ms = 300000,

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

/* The numbers of players with which a game without teams can start */
struct s_hopper_player_settings
{
	long minimum_count;
	long maximum_count;
};

/* Teams that parties of any size can join. They can differ by one player. */
struct s_hopper_team_settings
{
	long team_count;
	long minimum_team_size;
	long maximum_team_size;
	bool allows_uneven_teams;
	byte unknown0d[3];
};

/* Teams with limits for the size of a party. Parties in a particular range can have a team of their own. */
struct s_hopper_limited_team_settings
{
	long team_count;
	long minimum_team_size;
	long maximum_team_size;
	long maximum_imbalance;
	long minimum_party_size;
	long maximum_party_size;
	bool has_party_team_limits;
	byte unknown19[3];
	long party_team_minimum;
	long party_team_maximum;
	long party_team_spread;
};

/* Teams that are one party each */
struct s_hopper_whole_team_settings
{
	long team_count;
	long minimum_team_size;
	long maximum_team_size;
	long maximum_imbalance;
};

/* The builders pass the hopper identifier at offset 8 by value. */
struct s_hopper_identifier
{
	dword value;
};

/* A hopper (s_matchmaking_hopper) as the builders below fill it in. The start delays are in milliseconds, for 1 to 16
   players. */
struct s_built_hopper
{
	long type;
	long map_status;
	s_hopper_identifier identifier;
	char names[k_matchmaking_hopper_language_count][k_hopper_name_length];
	char descriptions[k_matchmaking_hopper_language_count][k_hopper_description_length];
	char highest_matched_rating[k_matchmaking_hopper_rating_count];
	long gather_time_limit_milliseconds;
	long maximum_start_delay_milliseconds;
	long start_delays[k_matchmaking_hopper_maximum_players];
	byte unknown5e4[8];
	union
	{
		s_hopper_player_settings place;
		s_hopper_team_settings team;
		s_hopper_limited_team_settings party_limited_teams;
		s_hopper_whole_team_settings whole_teams;
	} settings;
};

/* The shared interface settings select one string list for both hopper names and descriptions. */
struct s_hopper_strings_view
{
	byte unknown00[0x1c];
	long string_list_index;
};

struct s_user_interface_shared_globals *ui_mode_definition_get(void);

/* This inline form of string_table_get_string leaves the buffer untouched if the table is unloaded. */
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

/* The caller checks for NONE before looking up text in the current language, so the lookup
   can skip the first check in localized_text_copy. */
__forceinline void hopper_string_get(long tag_index, long string_handle, word *buffer)
{
	get_current_language();
	s_unicode_string_list const *list = (s_unicode_string_list *)g_tag_instances[tag_index & k_datum_index_mask].bytes;
	s_string_table_globals *tables = (s_string_table_globals *)g_globals_tag;

	hopper_string_table_get(&tables->tables[g_game_language], list->languages[g_game_language].first,
		list->languages[g_game_language].count, string_handle, buffer);
}

/* With a UI string list, all nine slots receive the name and description in the current language.
   The upper rating limit starts five levels above the player's level. The gap grows in steps
   to ten levels, with a ceiling of 127. */
// @retail 0x1936e0
void matchmaking_hopper_build_common(s_built_hopper *hopper, long type, s_hopper_identifier identifier, long description_string, long maximum_start_delay_milliseconds, long const *start_delays, long gather_time_limit_milliseconds, long name_string)
{
	word text[k_localized_text_capacity];
	s_hopper_strings_view *strings;
	long i;

	text[0] = 0;
	hopper->type = type;
	hopper->map_status = _matchmaking_hopper_map_status_unchecked;
	hopper->identifier = identifier;
	strings = (s_hopper_strings_view *)ui_mode_definition_get();
	if (strings && strings->string_list_index != NONE)
	{
		long string_list_index = strings->string_list_index;

		for (long name_index = 0; name_index < k_matchmaking_hopper_language_count; ++name_index)
		{
			hopper_string_get(string_list_index, name_string, text);
			utf16_string_to_utf8_string(text, hopper->names[name_index], sizeof(hopper->names[0]));
		}
		for (long description_index = 0; description_index < k_matchmaking_hopper_language_count; ++description_index)
		{
			hopper_string_get(string_list_index, description_string, text);
			utf16_string_to_utf8_string(text, hopper->descriptions[description_index], sizeof(hopper->descriptions[0]));
		}
	}

	/* the highest rating that each rating can meet */
	for (i = 0; i <= 5; i++)
		hopper->highest_matched_rating[i] = PIN(i + 5, i, k_matchmaking_hopper_maximum_rating);
	for (i = 6; i <= 15; i++)
		hopper->highest_matched_rating[i] = PIN(i + 6, i, k_matchmaking_hopper_maximum_rating);
	for (i = 16; i <= 25; i++)
		hopper->highest_matched_rating[i] = PIN(i + 7, i, k_matchmaking_hopper_maximum_rating);
	for (i = 26; i <= 30; i++)
		hopper->highest_matched_rating[i] = PIN(i + 8, i, k_matchmaking_hopper_maximum_rating);
	for (i = 31; i <= 35; i++)
		hopper->highest_matched_rating[i] = PIN(i + 9, i, k_matchmaking_hopper_maximum_rating);
	for (i = 36; i <= k_matchmaking_hopper_maximum_rating; i++)
		hopper->highest_matched_rating[i] = PIN(i + 10, i, k_matchmaking_hopper_maximum_rating);

	hopper->gather_time_limit_milliseconds = gather_time_limit_milliseconds;
	hopper->maximum_start_delay_milliseconds = maximum_start_delay_milliseconds;
	long const *start_delay_input = start_delays;
	for (i = 0; i < k_matchmaking_hopper_maximum_players; i++)
	{
		hopper->start_delays[i] = *start_delay_input;
		++start_delay_input;
	}
}

/* Teams with limits for the size of a party */
// @retail 0x193ac0
void matchmaking_hopper_build_limited_teams(s_built_hopper *hopper, long name_string, long description_string, s_hopper_identifier identifier, long maximum_start_delay_milliseconds, s_hopper_limited_team_settings const *settings, long gather_time_limit_milliseconds)
{
	long start_delays[k_matchmaking_hopper_maximum_players];

	matchmaking_hopper_build_team_start_delays(start_delays, settings->team_count, settings->maximum_team_size, settings->minimum_team_size, maximum_start_delay_milliseconds);
	matchmaking_hopper_build_common(hopper, _matchmaking_hopper_type_teams_party_limits, identifier, description_string, maximum_start_delay_milliseconds, start_delays, gather_time_limit_milliseconds, name_string);
	hopper->settings.party_limited_teams = *settings;
}

/* Teams that take any party that fits in the match, even if it must split across teams */
// @retail 0x193b30
void matchmaking_hopper_build_teams(s_built_hopper *hopper, long name_string, long description_string, s_hopper_identifier identifier, long maximum_start_delay_milliseconds, s_hopper_team_settings const *settings, long gather_time_limit_milliseconds)
{
	long start_delays[k_matchmaking_hopper_maximum_players];

	matchmaking_hopper_build_team_start_delays(start_delays, settings->team_count, settings->maximum_team_size, settings->minimum_team_size, maximum_start_delay_milliseconds);
	matchmaking_hopper_build_common(hopper, _matchmaking_hopper_type_teams, identifier, description_string, maximum_start_delay_milliseconds, start_delays, gather_time_limit_milliseconds, name_string);
	hopper->settings.team = *settings;
}

/* Games without teams, for single players only or for any party that fits */
// @retail 0x193ba0
void matchmaking_hopper_build_players(bool solo_only, s_built_hopper *hopper, long name_string, long description_string, s_hopper_identifier identifier, s_hopper_player_settings const *settings, long gather_time_limit_milliseconds, long maximum_start_delay_milliseconds)
{
	long start_delays[k_matchmaking_hopper_maximum_players];

	matchmaking_hopper_build_player_start_delays(maximum_start_delay_milliseconds, settings->minimum_count, settings->maximum_count, start_delays);
	matchmaking_hopper_build_common(hopper, solo_only ? _matchmaking_hopper_type_players_alone : _matchmaking_hopper_type_players, identifier, description_string, maximum_start_delay_milliseconds, start_delays, gather_time_limit_milliseconds, name_string);
	hopper->settings.place = *settings;
}

/* Teams that are one party each. They start without delay at any permitted player count. */
// @retail 0x193c00
void matchmaking_hopper_build_whole_teams(s_built_hopper *hopper, long name_string, long description_string, s_hopper_identifier identifier, s_hopper_whole_team_settings const *settings, long gather_time_limit_milliseconds)
{
	long start_delays[k_matchmaking_hopper_maximum_players];

	matchmaking_hopper_build_team_start_delays(start_delays, settings->team_count, settings->maximum_team_size, settings->minimum_team_size, 0);
	matchmaking_hopper_build_common(hopper, _matchmaking_hopper_type_teams_party_of_team, identifier, description_string, 0, start_delays, gather_time_limit_milliseconds, name_string);
	hopper->settings.whole_teams = *settings;
}

/* Fills in the built-in hopper of a slot (e_default_hopper), or leaves it empty, so that it fails the hopper validity
   check. */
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
		s_hopper_player_settings settings;

		settings.minimum_count = 4;
		settings.maximum_count = 8;
		matchmaking_hopper_build_players(true, hopper, _hopper_string_solo_name, _hopper_string_solo_description, identifier, &settings, k_gather_limit_150_seconds_ms, k_start_delay_30_seconds_ms);
		break;
	}
	case _default_hopper_small_team:
	{
		s_hopper_identifier identifier = {2};
		s_hopper_limited_team_settings settings;

		memset(&settings, 0, sizeof(settings));
		settings.team_count = 2;
		settings.minimum_team_size = 3;
		settings.maximum_team_size = 4;
		settings.maximum_imbalance = 0;
		settings.minimum_party_size = 1;
		settings.maximum_party_size = 4;
		settings.has_party_team_limits = true;
		settings.party_team_minimum = 3;
		settings.party_team_maximum = 4;
		settings.party_team_spread = 0;
		matchmaking_hopper_build_limited_teams(hopper, _hopper_string_small_team_name, _hopper_string_small_team_description, identifier, k_start_delay_30_seconds_ms, &settings, k_gather_limit_150_seconds_ms);
		break;
	}
	case _default_hopper_duel:
	{
		s_hopper_identifier identifier = {3};
		s_hopper_player_settings settings;

		settings.minimum_count = 2;
		settings.maximum_count = 2;
		matchmaking_hopper_build_players(true, hopper, _hopper_string_duel_name, _hopper_string_duel_description, identifier, &settings, k_gather_limit_120_seconds_ms, k_start_delay_30_seconds_ms);
		break;
	}
	case _default_hopper_large_team:
	{
		s_hopper_identifier identifier = {4};
		s_hopper_limited_team_settings settings;

		memset(&settings, 0, sizeof(settings));
		settings.team_count = 2;
		settings.minimum_team_size = 5;
		settings.maximum_team_size = 8;
		settings.maximum_imbalance = 1;
		settings.minimum_party_size = 1;
		settings.maximum_party_size = 5;
		settings.has_party_team_limits = true;
		settings.party_team_minimum = 3;
		settings.party_team_maximum = 5;
		settings.party_team_spread = 2;
		matchmaking_hopper_build_limited_teams(hopper, _hopper_string_large_team_name, _hopper_string_large_team_description, identifier, k_start_delay_45_seconds_ms, &settings, k_gather_limit_300_seconds_ms);
		break;
	}
	case _default_hopper_small_whole_team:
	{
		s_hopper_identifier identifier = {0x19};
		memset(&whole_team_settings, 0, sizeof(whole_team_settings));
		whole_team_settings.team_count = 2;
		whole_team_settings.minimum_team_size = 3;
		whole_team_settings.maximum_team_size = 4;
		whole_team_settings.maximum_imbalance = 0;
		matchmaking_hopper_build_whole_teams(hopper, _hopper_string_small_whole_team_name, _hopper_string_small_whole_team_description, identifier, &whole_team_settings, k_gather_limit_120_seconds_ms);
		break;
	}
	case _default_hopper_large_whole_team:
	{
		s_hopper_identifier identifier = {0x1a};
		memset(&whole_team_settings, 0, sizeof(whole_team_settings));
		whole_team_settings.team_count = 2;
		whole_team_settings.minimum_team_size = 6;
		whole_team_settings.maximum_team_size = 8;
		whole_team_settings.maximum_imbalance = 2;
		matchmaking_hopper_build_whole_teams(hopper, _hopper_string_large_whole_team_name, _hopper_string_large_whole_team_description, identifier, &whole_team_settings, k_gather_limit_120_seconds_ms);
		break;
	}
	case _default_hopper_unrestricted_team:
	{
		s_hopper_identifier identifier = {5};
		memset(&team_settings, 0, sizeof(team_settings));
		team_settings.team_count = 2;
		team_settings.minimum_team_size = 2;
		team_settings.maximum_team_size = 4;
		team_settings.allows_uneven_teams = true;
		matchmaking_hopper_build_teams(hopper, _hopper_string_unrestricted_team_name, _hopper_string_unrestricted_team_description, identifier, k_start_delay_30_seconds_ms, &team_settings, k_gather_limit_150_seconds_ms);
		break;
	}
	}
}
