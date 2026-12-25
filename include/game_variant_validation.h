#ifndef GAME_VARIANT_VALIDATION_H
#define GAME_VARIANT_VALIDATION_H

#include "string_handles.h"
#include "saved_game_variant_types.h"
#include "localized_string_tables.h"
/* The game variant that the variant menus, the saved games and the network session pass around: its layout,
   the ranges of its settings, its defaults for each game type and its checks. */

#include "base_definitions.h"
#include <stddef.h>
#include <string.h>
#include <wchar.h>
#include "globals.h"

/* The settings of capture the flag (engine type 1) and assault (9). Times are in seconds. */
struct s_game_variant_flag_settings
{
	dword flags;          // 8 bits
	long reset_time;       // 0..0x7fff
	long carrier_speed;       // 0..2
	long carrier_damage;       // 0..1
	long marker_mode;      // 0..3
	long objective_mode;      // 0..2
	short bomb_arming_time;     // 0..15 (assault)
	short bomb_fuse_time;     // 0..15 (assault)
};

/* The settings of oddball (engine type 3). */
struct s_game_variant_ball_settings
{
	dword flags;          // 3 bits
	short ball_count;      // 0..3
	short carrier_damage;      // 0..1
	short carrier_speed;      // 0..2
	short marker_mode;      // 0..3
};

/* The settings of king of the hill (engine type 4) and juggernaut (7). mode_parameter is the number of
   seconds between moves of the hill (0..0x7fff), or the speed of the juggernaut (0..2). */
struct s_game_variant_king_settings
{
	dword flags;          // 5 bits (king), 7 bits (juggernaut)
	short mode_parameter;
};

/* The settings of territories (engine type 8). */
struct s_game_variant_territories_settings
{
	short territory_count;      // 1..8
	short neutralization_time;      // 1..0x7fff
	short capture_time;      // 1..0x7fff
};

/* A game variant (0x130 bytes): its name, its engine type, the settings that all game types share, and the
   settings of its own game type in the union at the end. game_variant_fields.cpp tells what each setting and
   each bit of rule_flags is for. */
struct s_game_variant
{
	word flags;
	byte unknown02;
	char preset_text_index;
	wchar_t name[0x20];
	/* 1 capture the flag, 2 slayer, 3 oddball, 4 king of the hill, 7 juggernaut, 8 territories, 9 assault */
	long engine_type;
	union
	{
		dword rule_flags;    // 15 bits
		struct
		{
			dword teams_enabled : 1;
			dword motion_sensor_enabled : 1;
			dword flags_bits2 : 30;
		};
	};
	long round_limit;
	long score_limit;
	long round_time_limit;
	long unknown58;
	byte unknown5c[0x74 - 0x5c];
	long unknown74;
	long living_player_limit;
	long starting_lives;
	long respawn_time;
	long suicide_penalty_time;
	long shield_mode;
	byte unknown8c[0xa4 - 0x8c];
	long team_scoring;
	long team_respawn_mode;
	long betrayal_penalty_time;
	long unknownb0;
	long team_limit;
	byte unknownb8[0xcc - 0xb8];
	char vehicle_respawn_rate;
	char first_vehicle_choice;
	char second_vehicle_choice;
	char third_vehicle_choice;
	char fourth_vehicle_choice;
	char fifth_vehicle_choice;
	char sixth_vehicle_choice;
	char seventh_vehicle_choice;
	char map_pickup_palette;
	char weapon_respawn_rate;
	char primary_starting_weapon;
	char secondary_starting_weapon;
	byte unknownd8[0xf0 - 0xd8];
	union
	{
		dword engine_flags;
		s_game_variant_flag_settings flag;
		s_game_variant_ball_settings ball;
		s_game_variant_king_settings king;
		s_game_variant_territories_settings territories;
		byte engine_settings[0x130 - 0xf0];
	};
};

s_game_variant *__stdcall game_variant_initialize_defaults(s_game_variant *variant, long type);
bool game_variant_is_valid(s_game_variant *variant);

/* The multiplayer globals tag that the globals tag refers to. Its first block element holds the string list
   of the default variant names. */
struct s_multiplayer_globals_element
{
	byte unknown00[0x1c];
	long string_list_tag_index;
};

struct s_multiplayer_globals
{
	long count;
	s_multiplayer_globals_element *elements;
};

/* Fills a variant with the defaults of a variant type: 0 slayer, 1 oddball, 2 juggernaut, 3 king of the hill,
   4 capture the flag, 5 assault, 6 territories. These numbers are not the engine types. The body is in the
   header because the original also has it expanded in place in other files. */
__forceinline s_game_variant *variant_defaults_initialize(s_game_variant *variant, long type)
{
	s_game_variant result;
	long engine = _match_engine_slayer;
	long string_handle = 0;
	word name[0x100];

	memset(&result, 0, sizeof(result));
	switch (type)
	{
	case _variant_defaults_slayer:
		engine = _match_engine_slayer;
		string_handle = _variant_default_name_slayer;
		break;
	case _variant_defaults_juggernaut:
		engine = _match_engine_juggernaut;
		string_handle = _variant_default_name_juggernaut;
		break;
	case _variant_defaults_king_of_the_hill:
		engine = _match_engine_king_of_the_hill;
		string_handle = _variant_default_name_king_of_the_hill;
		break;
	case _variant_defaults_oddball:
		engine = _match_engine_oddball;
		string_handle = _variant_default_name_oddball;
		break;
	case _variant_defaults_capture_the_flag:
		engine = _match_engine_capture_the_flag;
		string_handle = _variant_default_name_capture_the_flag;
		break;
	case _variant_defaults_assault:
		engine = _match_engine_assault;
		string_handle = _variant_default_name_assault;
		break;
	case _variant_defaults_territories:
		engine = _match_engine_territories;
		string_handle = _variant_default_name_territories;
		break;
	}
	name[0] = 0;
	if (g_globals_tag && g_globals_tag->index != NONE)
	{
		s_multiplayer_globals_element *elements = ((s_multiplayer_globals *)g_tag_instances[g_globals_tag->index & 0xffff].bytes)->elements;

		if (elements->string_list_tag_index != NONE)
		{
			localized_text_copy(elements->string_list_tag_index, string_handle, name);
		}
	}
	wcsncpy(result.name, name, 0x1f);
	result.name[0x1f] = 0;
	result.engine_type = engine;
	result.preset_text_index = -1;
	/* Capture the flag, assault and territories have teams by default (bit 0 of rule_flags). */
	bool teams_by_default = type >= _variant_defaults_capture_the_flag && type <= _variant_defaults_territories;

	if (teams_by_default)
	{
		result.rule_flags |= 1;
	}
	else
	{
		result.rule_flags &= ~1;
	}
	/* On: motion sensor, map reset, tiebreaker, friendly fire, the three pickup flags and starting grenades.
	   Off: camouflage, choosing no team, team switching, damage boost, damage resistance, respawn balance. */
	result.rule_flags = (result.rule_flags & 0xffff8f9b) | 0xf9a;
	result.round_limit = 0;
	switch (type)
	{
	case _variant_defaults_slayer:
		result.score_limit = 0x19;
		break;
	case _variant_defaults_juggernaut:
		result.score_limit = 0xf;
		break;
	case _variant_defaults_king_of_the_hill:
		result.score_limit = 0x78;
		break;
	case _variant_defaults_oddball:
		result.score_limit = 0x78;
		break;
	case _variant_defaults_territories:
		result.score_limit = 0x12c;
		break;
	case _variant_defaults_capture_the_flag:
		result.score_limit = 3;
		break;
	case _variant_defaults_assault:
		result.score_limit = 3;
		break;
	}
	result.round_time_limit = 0x1e0;
	result.unknown58 = 0;
	result.unknown74 = 0x10;
	result.living_player_limit = 0x10;
	result.starting_lives = 0;
	result.respawn_time = type >= _variant_defaults_capture_the_flag && type <= _variant_defaults_territories ? 10 : 5;
	result.suicide_penalty_time = type >= _variant_defaults_capture_the_flag && type <= _variant_defaults_territories ? 10 : 5;
	result.shield_mode = 0;
	result.team_scoring = 0;
	result.team_respawn_mode = 2;
	result.betrayal_penalty_time = 10;
	result.unknownb0 = 0;
	result.vehicle_respawn_rate = 0;
	result.first_vehicle_choice = 0;
	result.second_vehicle_choice = 0;
	result.third_vehicle_choice = 0;
	result.fourth_vehicle_choice = 0;
	result.fifth_vehicle_choice = 0;
	result.sixth_vehicle_choice = 0;
	result.seventh_vehicle_choice = 0;
	result.map_pickup_palette = 0;
	result.weapon_respawn_rate = 0;
	result.primary_starting_weapon = 0;
	result.secondary_starting_weapon = 0;
	switch (type)
	{
	case _variant_defaults_slayer:
		result.engine_flags = (result.engine_flags & ~5) | 2;
		break;
	case _variant_defaults_juggernaut:
		result.king.mode_parameter = 2;
		result.king.flags = (result.king.flags & ~0x24) | 0x1b;
		break;
	case _variant_defaults_king_of_the_hill:
		result.king.flags &= ~0x1f;
		result.king.mode_parameter = 0x3c;
		break;
	case _variant_defaults_oddball:
		result.ball.flags &= ~7;
		result.ball.ball_count = 1;
		result.ball.carrier_damage = 0;
		result.ball.carrier_speed = 0;
		result.ball.marker_mode = 0;
		break;
	case _variant_defaults_assault:
		result.flag.flags = (result.flag.flags & ~0xdc) | 0x22;
		result.flag.carrier_damage = 0;
		result.flag.bomb_arming_time = 5;
		result.flag.bomb_fuse_time = 3;
		result.flag.reset_time = 0x1e;
		result.flag.carrier_speed = 0;
		result.flag.objective_mode = 0;
		result.flag.marker_mode = 1;
		break;
	case _variant_defaults_capture_the_flag:
		result.flag.flags = (result.flag.flags & ~0xfc) | 2;
		result.flag.carrier_damage = 0;
		result.flag.bomb_arming_time = 0;
		result.flag.bomb_fuse_time = 0;
		result.flag.reset_time = 0x1e;
		result.flag.carrier_speed = 0;
		result.flag.objective_mode = 0;
		result.flag.marker_mode = 0;
		break;
	case _variant_defaults_territories:
		result.territories.capture_time = 5;
		result.territories.territory_count = 3;
		result.territories.neutralization_time = 5;
		break;
	}
	*variant = result;
	return variant;
}

/* Checks the name terminator, flags and setting ranges. */
bool __fastcall game_variant_validate_or_reset(s_game_variant *variant);

#endif
