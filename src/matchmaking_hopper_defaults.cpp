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
	k_localized_text_buffer_length = 0x100,
	k_localized_text_maximum_length = 0xff,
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

/* For types 1 and 2, first and last are the smallest and largest player counts that can start. */
struct s_variant_place_settings
{
	long first;
	long last;
};

/* In all three team layouts, team_size counts teams. The fields first_team and last_team
   give the minimum and maximum players per team. Type 3 can allow a difference of one player. */
struct s_variant_team_settings
{
	long team_size;
	long first_team;
	long last_team;
	bool allows_uneven_teams;
	byte unknown0d[3];
};

/* Type 4 can give parties in a particular size range a team of their own. */
struct s_variant_type4_settings
{
	long team_size;
	long first_team;
	long last_team;
	long maximum_imbalance;
	long minimum_party_size;
	long maximum_party_size;
	bool has_party_team_limits;
	byte unknown19[3];
	long party_team_minimum;
	long party_team_maximum;
	long party_team_spread;
};

/* Type 5 uses the team size limits for parties that form whole teams. */
struct s_variant_type5_settings
{
	long team_size;
	long first_team;
	long last_team;
	long maximum_imbalance;
};

/* The builders pass the hopper identifier at offset 8 by value. */
struct s_variant_field_8
{
	dword value;
};

/* This 0x614-byte record has the layout that matchmaking_hopper_is_valid checks.
   The points array holds start delays in milliseconds for player counts 1 through 16. */
struct s_built_variant
{
	long type;
	long map_status;
	s_variant_field_8 identifier;
	char names[k_matchmaking_hopper_language_count][k_hopper_name_length];
	char descriptions[k_matchmaking_hopper_language_count][k_hopper_description_length];
	char highest_matched_rating[k_matchmaking_hopper_rating_count];
	long gather_time_limit_milliseconds;
	long maximum_start_delay_milliseconds;
	long points[k_matchmaking_hopper_maximum_players];
	byte unknown5e4[8];
	union
	{
		s_variant_place_settings place;
		s_variant_team_settings team;
		s_variant_type4_settings party_limited_teams;
		s_variant_type5_settings whole_teams;
	} settings;
};

/* The shared interface settings select one string list for both hopper names and descriptions. */
struct s_variant_strings_view
{
	byte unknown00[0x1c];
	long string_list_index;
};

/* Each language has a string table. A string list selects a range in each table. */
struct s_string_reference;

struct s_string_table
{
	s_string_reference *references;
	char *data;
	long count;
	long data_size;
	long references_offset;
	long data_offset;
	bool loaded;
	byte unknown19[3];
};

struct s_variant_string_tables_view
{
	byte unknown000[0x188];
	s_string_table tables[1];
};

struct s_variant_language_range
{
	short first;
	short count;
};

struct s_variant_string_list_view
{
	byte unknown00[0x10];
	s_variant_language_range languages[1];
};

struct s_user_interface_shared_globals *ui_mode_definition_get(void);

/* This inline form of string_table_get_string leaves the buffer untouched if the table is unloaded. */
__forceinline void variant_string_table_get(s_string_table *table, long first, long count, long string_handle, word *buffer)
{
	if (table->loaded)
	{
		word string[k_localized_text_buffer_length];

		utf8_string_to_utf16_string(string_table_find(table, first, count, string_handle), string, k_localized_text_buffer_length);
		wcsncpy((wchar_t *)buffer, (wchar_t *)string, k_localized_text_maximum_length);
		buffer[k_localized_text_maximum_length] = 0;
	}
}

/* The caller checks for NONE before looking up text in the current language, so the lookup
   can skip the first check in localized_text_copy. */
__forceinline void variant_string_get(long tag_index, long string_handle, word *buffer)
{
	get_current_language();
	s_variant_string_list_view const *list = (s_variant_string_list_view *)g_tag_instances[tag_index & k_datum_index_mask].bytes;
	s_variant_string_tables_view *tables = (s_variant_string_tables_view *)g_globals_tag;

	variant_string_table_get(&tables->tables[g_game_language], list->languages[g_game_language].first,
		list->languages[g_game_language].count, string_handle, buffer);
}

/* With a UI string list, all nine slots receive the name and description in the current language.
   The upper rating limit starts five levels above the player's level. The gap grows in steps
   to ten levels, with a ceiling of 127. */
// @retail 0x1936e0
void matchmaking_hopper_build_common(s_built_variant *variant, long type, s_variant_field_8 field_8, long description_string, long maximum_start_delay_milliseconds, long const *start_delays, long gather_time_limit_milliseconds, long name_string)
{
	word text[k_localized_text_buffer_length];
	s_variant_strings_view *strings;
	long i;

	text[0] = 0;
	variant->type = type;
	variant->map_status = _matchmaking_hopper_map_status_unchecked;
	variant->identifier = field_8;
	strings = (s_variant_strings_view *)ui_mode_definition_get();
	if (strings && strings->string_list_index != NONE)
	{
		long string_list_index = strings->string_list_index;

		for (long name_index = 0; name_index < k_matchmaking_hopper_language_count; ++name_index)
		{
			variant_string_get(string_list_index, name_string, text);
			utf16_string_to_utf8_string(text, variant->names[name_index], sizeof(variant->names[0]));
		}
		for (long description_index = 0; description_index < k_matchmaking_hopper_language_count; ++description_index)
		{
			variant_string_get(string_list_index, description_string, text);
			utf16_string_to_utf8_string(text, variant->descriptions[description_index], sizeof(variant->descriptions[0]));
		}
	}
	for (i = 0; i <= 5; i++)
		variant->highest_matched_rating[i] = PIN(i + 5, i, k_matchmaking_hopper_maximum_rating);
	for (i = 6; i <= 15; i++)
		variant->highest_matched_rating[i] = PIN(i + 6, i, k_matchmaking_hopper_maximum_rating);
	for (i = 16; i <= 25; i++)
		variant->highest_matched_rating[i] = PIN(i + 7, i, k_matchmaking_hopper_maximum_rating);
	for (i = 26; i <= 30; i++)
		variant->highest_matched_rating[i] = PIN(i + 8, i, k_matchmaking_hopper_maximum_rating);
	for (i = 31; i <= 35; i++)
		variant->highest_matched_rating[i] = PIN(i + 9, i, k_matchmaking_hopper_maximum_rating);
	for (i = 36; i <= k_matchmaking_hopper_maximum_rating; i++)
		variant->highest_matched_rating[i] = PIN(i + 10, i, k_matchmaking_hopper_maximum_rating);
	variant->gather_time_limit_milliseconds = gather_time_limit_milliseconds;
	variant->maximum_start_delay_milliseconds = maximum_start_delay_milliseconds;
	long const *start_delay_input = start_delays;
	for (i = 0; i < k_matchmaking_hopper_maximum_players; i++)
	{
		variant->points[i] = *start_delay_input;
		++start_delay_input;
	}
}

/* Type 4 limits party sizes. */
// @retail 0x193ac0
void matchmaking_hopper_build_limited_teams(s_built_variant *variant, long name_string, long description_string, s_variant_field_8 identifier, long maximum_start_delay_milliseconds, s_variant_type4_settings const *settings, long gather_time_limit_milliseconds)
{
	long start_delays[k_matchmaking_hopper_maximum_players];

	matchmaking_hopper_build_team_start_delays(start_delays, settings->team_size, settings->last_team, settings->first_team, maximum_start_delay_milliseconds);
	matchmaking_hopper_build_common(variant, _matchmaking_hopper_type_teams_party_limits, identifier, description_string, maximum_start_delay_milliseconds, start_delays, gather_time_limit_milliseconds, name_string);
	variant->settings.party_limited_teams = *settings;
}

/* Type 3 accepts any party that fits in the match, even if it must split across teams. */
// @retail 0x193b30
void matchmaking_hopper_build_teams(s_built_variant *variant, long name_string, long description_string, s_variant_field_8 identifier, long maximum_start_delay_milliseconds, s_variant_team_settings const *settings, long gather_time_limit_milliseconds)
{
	long start_delays[k_matchmaking_hopper_maximum_players];

	matchmaking_hopper_build_team_start_delays(start_delays, settings->team_size, settings->last_team, settings->first_team, maximum_start_delay_milliseconds);
	matchmaking_hopper_build_common(variant, _matchmaking_hopper_type_teams, identifier, description_string, maximum_start_delay_milliseconds, start_delays, gather_time_limit_milliseconds, name_string);
	variant->settings.team = *settings;
}

/* Solo entry allows only single players (type 2). Otherwise any party that fits can join (type 1). */
// @retail 0x193ba0
void matchmaking_hopper_build_players(bool solo_only, s_built_variant *variant, long name_string, long description_string, s_variant_field_8 identifier, s_variant_place_settings const *settings, long gather_time_limit_milliseconds, long maximum_start_delay_milliseconds)
{
	long start_delays[k_matchmaking_hopper_maximum_players];

	matchmaking_hopper_build_player_start_delays(maximum_start_delay_milliseconds, settings->first, settings->last, start_delays);
	matchmaking_hopper_build_common(variant, solo_only ? _matchmaking_hopper_type_players_alone : _matchmaking_hopper_type_players, identifier, description_string, maximum_start_delay_milliseconds, start_delays, gather_time_limit_milliseconds, name_string);
	variant->settings.place = *settings;
}

/* Type 5 has no start delay at any permitted player count. */
// @retail 0x193c00
void matchmaking_hopper_build_whole_teams(s_built_variant *variant, long name_string, long description_string, s_variant_field_8 identifier, s_variant_type5_settings const *settings, long gather_time_limit_milliseconds)
{
	long start_delays[k_matchmaking_hopper_maximum_players];

	matchmaking_hopper_build_team_start_delays(start_delays, settings->team_size, settings->last_team, settings->first_team, 0);
	matchmaking_hopper_build_common(variant, _matchmaking_hopper_type_teams_party_of_team, identifier, description_string, 0, start_delays, gather_time_limit_milliseconds, name_string);
	variant->settings.whole_teams = *settings;
}

/* matchmaking_hopper_file_initialize visits all 16 slots. Only indices 0 through 6 have defaults.
   The remaining slots stay empty and fail the hopper validity check. */
// @retail 0x193c70
void matchmaking_hopper_build_default(s_built_variant *variant, long index)
{
	s_variant_type5_settings type5_settings;
	s_variant_team_settings team_settings;
	memset(variant, 0, sizeof(*variant));
	switch (index)
	{
	/* Slot 0: 4 to 8 solo players. */
	case 0:
	{
		s_variant_field_8 identifier = {1};
		s_variant_place_settings settings;

		settings.first = 4;
		settings.last = 8;
		matchmaking_hopper_build_players(true, variant, _hopper_string_solo_name, _hopper_string_solo_description, identifier, &settings, k_gather_limit_150_seconds_ms, k_start_delay_30_seconds_ms);
		break;
	}
	/* Slot 1: two teams of 3 to 4 players with party limits. */
	case 1:
	{
		s_variant_field_8 identifier = {2};
		s_variant_type4_settings settings;

		memset(&settings, 0, sizeof(settings));
		settings.team_size = 2;
		settings.first_team = 3;
		settings.last_team = 4;
		settings.maximum_imbalance = 0;
		settings.minimum_party_size = 1;
		settings.maximum_party_size = 4;
		settings.has_party_team_limits = true;
		settings.party_team_minimum = 3;
		settings.party_team_maximum = 4;
		settings.party_team_spread = 0;
		matchmaking_hopper_build_limited_teams(variant, _hopper_string_small_team_name, _hopper_string_small_team_description, identifier, k_start_delay_30_seconds_ms, &settings, k_gather_limit_150_seconds_ms);
		break;
	}
	/* Slot 2: 2 solo players (duel). */
	case 2:
	{
		s_variant_field_8 identifier = {3};
		s_variant_place_settings settings;

		settings.first = 2;
		settings.last = 2;
		matchmaking_hopper_build_players(true, variant, _hopper_string_duel_name, _hopper_string_duel_description, identifier, &settings, k_gather_limit_120_seconds_ms, k_start_delay_30_seconds_ms);
		break;
	}
	/* Slot 3: two teams of 5 to 8 players with party limits. */
	case 3:
	{
		s_variant_field_8 identifier = {4};
		s_variant_type4_settings settings;

		memset(&settings, 0, sizeof(settings));
		settings.team_size = 2;
		settings.first_team = 5;
		settings.last_team = 8;
		settings.maximum_imbalance = 1;
		settings.minimum_party_size = 1;
		settings.maximum_party_size = 5;
		settings.has_party_team_limits = true;
		settings.party_team_minimum = 3;
		settings.party_team_maximum = 5;
		settings.party_team_spread = 2;
		matchmaking_hopper_build_limited_teams(variant, _hopper_string_large_team_name, _hopper_string_large_team_description, identifier, k_start_delay_45_seconds_ms, &settings, k_gather_limit_300_seconds_ms);
		break;
	}
	/* Slot 4: two whole-team parties of 3 to 4 players. */
	case 4:
	{
		s_variant_field_8 identifier = {0x19};
		memset(&type5_settings, 0, sizeof(type5_settings));
		type5_settings.team_size = 2;
		type5_settings.first_team = 3;
		type5_settings.last_team = 4;
		type5_settings.maximum_imbalance = 0;
		matchmaking_hopper_build_whole_teams(variant, _hopper_string_small_whole_team_name, _hopper_string_small_whole_team_description, identifier, &type5_settings, k_gather_limit_120_seconds_ms);
		break;
	}
	/* Slot 5: two whole-team parties of 6 to 8 players. */
	case 5:
	{
		s_variant_field_8 identifier = {0x1a};
		memset(&type5_settings, 0, sizeof(type5_settings));
		type5_settings.team_size = 2;
		type5_settings.first_team = 6;
		type5_settings.last_team = 8;
		type5_settings.maximum_imbalance = 2;
		matchmaking_hopper_build_whole_teams(variant, _hopper_string_large_whole_team_name, _hopper_string_large_whole_team_description, identifier, &type5_settings, k_gather_limit_120_seconds_ms);
		break;
	}
	/* Slot 6: two teams of 2 to 4 players with any party size and uneven teams allowed. */
	case 6:
	{
		s_variant_field_8 identifier = {5};
		memset(&team_settings, 0, sizeof(team_settings));
		team_settings.team_size = 2;
		team_settings.first_team = 2;
		team_settings.last_team = 4;
		team_settings.allows_uneven_teams = true;
		matchmaking_hopper_build_teams(variant, _hopper_string_unrestricted_team_name, _hopper_string_unrestricted_team_description, identifier, k_start_delay_30_seconds_ms, &team_settings, k_gather_limit_150_seconds_ms);
		break;
	}
	}
}
