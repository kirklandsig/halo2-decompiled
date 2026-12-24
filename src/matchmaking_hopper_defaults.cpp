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

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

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
	char names[9][0x10];
	char descriptions[9][0x80];
	char highest_matched_rating[128];
	long maximum_wait_time;
	long maximum_start_wait_time;
	long points[16];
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
long language_from_console_setting(long value);
const char *string_table_find(s_string_table *table, long first, long count, long string_handle);
void utf8_string_to_utf16_string(const char *source, word *destination, long destination_count);
void utf16_string_to_utf8_string(const word *source, char *destination, long destination_size);

/* This inline form of string_table_get_string leaves the buffer untouched if the table is unloaded. */
__forceinline void variant_string_table_get(s_string_table *table, long first, long count, long string_handle, word *buffer)
{
	if (table->loaded)
	{
		word string[0x100];

		utf8_string_to_utf16_string(string_table_find(table, first, count, string_handle), string, 0x100);
		wcsncpy((wchar_t *)buffer, (wchar_t *)string, 0xff);
		buffer[0xff] = 0;
	}
}

/* The caller checks for NONE before looking up text in the current language, so the lookup
   can skip the first check in localized_text_copy. */
__forceinline void variant_string_get(long tag_index, long string_handle, word *buffer)
{
	get_current_language();
	s_variant_string_list_view const *list = (s_variant_string_list_view *)g_tag_instances[tag_index & 0xffff].bytes;
	s_variant_string_tables_view *tables = (s_variant_string_tables_view *)g_globals_tag;

	variant_string_table_get(&tables->tables[g_game_language], list->languages[g_game_language].first,
		list->languages[g_game_language].count, string_handle, buffer);
}

/* With a UI string list, all nine slots receive the name and description in the current language.
   The upper rating limit starts five levels above the player's level. The gap grows in steps
   to ten levels, with a ceiling of 127. */
// @retail 0x1936e0
void matchmaking_hopper_build_common(s_built_variant *variant, long type, s_variant_field_8 field_8, long description_string, long field_5a0, long const *points, long field_59c, long name_string)
{
	word text[0x100];
	s_variant_strings_view *strings;
	long i;

	text[0] = 0;
	variant->type = type;
	variant->map_status = 0;
	variant->identifier = field_8;
	strings = (s_variant_strings_view *)ui_mode_definition_get();
	if (strings && strings->string_list_index != NONE)
	{
		long string_list_index = strings->string_list_index;

		for (long name_index = 0; name_index < 9; ++name_index)
		{
			variant_string_get(string_list_index, name_string, text);
			utf16_string_to_utf8_string(text, variant->names[name_index], sizeof(variant->names[0]));
		}
		for (long description_index = 0; description_index < 9; ++description_index)
		{
			variant_string_get(string_list_index, description_string, text);
			utf16_string_to_utf8_string(text, variant->descriptions[description_index], sizeof(variant->descriptions[0]));
		}
	}
	for (i = 0; i <= 5; i++)
		variant->highest_matched_rating[i] = PIN(i + 5, i, 127);
	for (i = 6; i <= 15; i++)
		variant->highest_matched_rating[i] = PIN(i + 6, i, 127);
	for (i = 16; i <= 25; i++)
		variant->highest_matched_rating[i] = PIN(i + 7, i, 127);
	for (i = 26; i <= 30; i++)
		variant->highest_matched_rating[i] = PIN(i + 8, i, 127);
	for (i = 31; i <= 35; i++)
		variant->highest_matched_rating[i] = PIN(i + 9, i, 127);
	for (i = 36; i <= 127; i++)
		variant->highest_matched_rating[i] = PIN(i + 10, i, 127);
	variant->maximum_wait_time = field_59c;
	variant->maximum_start_wait_time = field_5a0;
	long const *point_input = points;
	for (i = 0; i < 16; i++)
	{
		variant->points[i] = *point_input;
		++point_input;
	}
}

void matchmaking_hopper_build_player_start_delays(long scale, long first, long last, long *points);
void matchmaking_hopper_build_team_start_delays(long *points, long team_size, long last_team, long first_team, long scale);

/* Type 4 limits party sizes. The scale sets the longest start delay in milliseconds. */
// @retail 0x193ac0
void matchmaking_hopper_build_limited_teams(s_built_variant *variant, long name_string, long description_string, s_variant_field_8 field_8, long scale, s_variant_type4_settings const *settings, long field_59c)
{
	long points[16];

	matchmaking_hopper_build_team_start_delays(points, settings->team_size, settings->last_team, settings->first_team, scale);
	matchmaking_hopper_build_common(variant, 4, field_8, description_string, scale, points, field_59c, name_string);
	variant->settings.party_limited_teams = *settings;
}

/* Type 3 accepts any party that fits in the match, even if it must split across teams. */
// @retail 0x193b30
void matchmaking_hopper_build_teams(s_built_variant *variant, long name_string, long description_string, s_variant_field_8 field_8, long scale, s_variant_team_settings const *settings, long field_59c)
{
	long points[16];

	matchmaking_hopper_build_team_start_delays(points, settings->team_size, settings->last_team, settings->first_team, scale);
	matchmaking_hopper_build_common(variant, 3, field_8, description_string, scale, points, field_59c, name_string);
	variant->settings.team = *settings;
}

/* The flag selects solo entry (type 2). Otherwise any party that fits can join (type 1). */
// @retail 0x193ba0
void matchmaking_hopper_build_players(bool flag, s_built_variant *variant, long name_string, long description_string, s_variant_field_8 field_8, s_variant_place_settings const *settings, long field_59c, long scale)
{
	long points[16];

	matchmaking_hopper_build_player_start_delays(scale, settings->first, settings->last, points);
	matchmaking_hopper_build_common(variant, flag ? 2 : 1, field_8, description_string, scale, points, field_59c, name_string);
	variant->settings.place = *settings;
}

/* Type 5 has no start delay at any permitted player count. */
// @retail 0x193c00
void matchmaking_hopper_build_whole_teams(s_built_variant *variant, long name_string, long description_string, s_variant_field_8 field_8, s_variant_type5_settings const *settings, long field_59c)
{
	long points[16];

	matchmaking_hopper_build_team_start_delays(points, settings->team_size, settings->last_team, settings->first_team, 0);
	matchmaking_hopper_build_common(variant, 5, field_8, description_string, 0, points, field_59c, name_string);
	variant->settings.whole_teams = *settings;
}

/* game_variants_file_initialize visits all 16 slots. Only indices 0 through 6 have defaults.
   The remaining slots stay empty and fail the hopper validity check. */
// @retail 0x193c70
void matchmaking_hopper_build_default(s_built_variant *variant, long index)
{
	s_variant_type5_settings type5_settings;
	s_variant_team_settings team_settings;
	memset(variant, 0, sizeof(*variant));
	switch (index)
	{
	case 0:
	{
		s_variant_field_8 field_8 = {1};
		s_variant_place_settings settings;

		settings.first = 4;
		settings.last = 8;
		matchmaking_hopper_build_players(true, variant, 0x90007a4, 0xf0007a5, field_8, &settings, 0x249f0, 0x7530);
		break;
	}
	case 1:
	{
		s_variant_field_8 field_8 = {2};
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
		matchmaking_hopper_build_limited_teams(variant, 0x100007a6, 0x160007a7, field_8, 0x7530, &settings, 0x249f0);
		break;
	}
	case 2:
	{
		s_variant_field_8 field_8 = {3};
		s_variant_place_settings settings;

		settings.first = 2;
		settings.last = 2;
		matchmaking_hopper_build_players(true, variant, 0x120007a8, 0x180007a9, field_8, &settings, 0x1d4c0, 0x7530);
		break;
	}
	case 3:
	{
		s_variant_field_8 field_8 = {4};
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
		matchmaking_hopper_build_limited_teams(variant, 0xe0007aa, 0x140007ab, field_8, 0xafc8, &settings, 0x493e0);
		break;
	}
	case 4:
	{
		s_variant_field_8 field_8 = {0x19};
		memset(&type5_settings, 0, sizeof(type5_settings));
		type5_settings.team_size = 2;
		type5_settings.first_team = 3;
		type5_settings.last_team = 4;
		type5_settings.maximum_imbalance = 0;
		matchmaking_hopper_build_whole_teams(variant, 0x1a0007ac, 0x200007ad, field_8, &type5_settings, 0x1d4c0);
		break;
	}
	case 5:
	{
		s_variant_field_8 field_8 = {0x1a};
		memset(&type5_settings, 0, sizeof(type5_settings));
		type5_settings.team_size = 2;
		type5_settings.first_team = 6;
		type5_settings.last_team = 8;
		type5_settings.maximum_imbalance = 2;
		matchmaking_hopper_build_whole_teams(variant, 0x180007ae, 0x1e0007af, field_8, &type5_settings, 0x1d4c0);
		break;
	}
	case 6:
	{
		s_variant_field_8 field_8 = {5};
		memset(&team_settings, 0, sizeof(team_settings));
		team_settings.team_size = 2;
		team_settings.first_team = 2;
		team_settings.last_team = 4;
		team_settings.allows_uneven_teams = true;
		matchmaking_hopper_build_teams(variant, 0x190007b0, 0x1f0007b1, field_8, 0x7530, &team_settings, 0x249f0);
		break;
	}
	}
}
