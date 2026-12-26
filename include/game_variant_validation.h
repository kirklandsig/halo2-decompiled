#ifndef GAME_VARIANT_VALIDATION_H
#define GAME_VARIANT_VALIDATION_H

#include "string_handles.h"
#include "saved_game_variant_types.h"
#include "localized_string_tables.h"

#include "base_definitions.h"
#include <stddef.h>
#include <string.h>
#include <wchar.h>
#include "globals.h"

enum
{
	k_variant_name_capacity = 0x20,
	k_variant_name_limit = k_variant_name_capacity - 1,
	k_variant_localized_name_capacity = 0x100,
	k_variant_header_flag_mask = 1,
	k_variant_rule_mask = 0x7fff,
	k_variant_teams_flag = 1,
	k_variant_flag_mode_mask = 0xff,
	k_variant_slayer_mask = 7,
	k_variant_ball_mask = 7,
	k_variant_hill_mask = 0x1f,
	k_variant_juggernaut_mask = 0x7f,
	k_variant_setting_0e_limit = 2,
	k_variant_setting_0f_limit = 0x10,
	k_variant_max_seconds = 0x7fff,
	k_variant_max_bomb_seconds = 0xf
};

/* s_game_variant::rule_flags. The functions of game_variant_fields.cpp tell what each rule is for. */
enum e_variant_rule_bit
{
	_variant_teams_bit = 0,
	_variant_motion_sensor_bit = 1,
	_variant_camouflage_bit = 2,
	_variant_map_reset_bit = 3,
	_variant_tiebreaker_bit = 4,
	_variant_optional_team_bit = 5,
	_variant_team_switching_bit = 6,
	_variant_friendly_fire_bit = 7,
	_variant_shield_pickup_bit = 8,
	_variant_single_pickup_bit = 9,
	_variant_paired_pickups_bit = 10,
	_variant_starting_grenades_bit = 11,
	_variant_damage_boost_bit = 12,
	_variant_damage_resistance_bit = 13,
	_variant_respawn_balance_bit = 14
};

/* s_game_variant::engine_flags. The game types use the same bits for rules of their own. The names are those of capture
   the flag and assault, or the first type that has the bit. */
enum e_variant_engine_bit
{
	_variant_slayer_bonus_bit = 0,
	_variant_objective_overtime_bit = 1,
	_variant_touch_return_bit = 2,
	_variant_home_flag_bit = 3,
	_variant_carrier_vehicle_bit = 4,
	_variant_retained_charge_bit = 5,
	_variant_carrier_resistance_bit = 6,
	_variant_carrier_camouflage_bit = 7
};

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
   settings of its own game type in the union at the end. game_variant_fields.cpp tells what each setting is for. */
struct s_game_variant
{
	word flags;
	byte unknown02;
	char preset_text_index;
	wchar_t name[k_variant_name_capacity];
	/* an e_match_engine */
	long engine_type;
	union
	{
		dword rule_flags;    // e_variant_rule_bit
		struct
		{
			dword teams_enabled : 1;
			dword motion_sensor_enabled : 1;
			dword flags_bits2 : 3;
			dword allows_no_team : 1;
			dword flags_bits6 : 26;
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

CHECK_SIZE(s_game_variant, k_game_variant_size);
CHECK_OFFSET(s_game_variant, engine_type, k_game_variant_engine_offset);
CHECK_OFFSET(s_game_variant, rule_flags, k_game_variant_rule_flags_offset);
CHECK_OFFSET(s_game_variant, engine_settings, 0xf0);
CHECK_OFFSET(s_game_variant, ball.ball_count, 0xf4);
CHECK_OFFSET(s_game_variant, territories.capture_time, 0xf4);
CHECK_OFFSET(s_game_variant, king.mode_parameter, 0xf4);

s_game_variant *__stdcall game_variant_initialize_defaults(s_game_variant *variant, long defaults_index);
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

// The default rules clear camouflage, optional teams, team switching, the damage modifiers
// and respawn balancing. They enable the sensor, map reset, tiebreaker, friendly fire,
// pickups and starting grenades. The team bit depends on the game type.
#define k_variant_default_keep_mask 0xffff8f9b

enum
{
	k_variant_default_rules = 0xf9a,
	k_variant_default_slayer_score = 0x19,
	k_variant_default_juggernaut_score = 0xf,
	k_variant_default_hill_score = 0x78,
	k_variant_default_ball_score = 0x78,
	k_variant_default_territories_score = 0x12c,
	k_variant_default_ctf_score = 3,
	k_variant_default_assault_score = 3,
	k_variant_default_juggernaut_speed = 2,
	k_variant_default_ball_count = 1,
	k_variant_default_territory_count = 3,
	_variant_single_round = 0,
	_variant_unlimited_lives = 0,
	_variant_normal_shields = 0,
	_variant_no_shields = 1,
	_variant_triple_shields = 2,
	_variant_add_team_points = 0,
	_variant_respawn_with_teammate = 0,
	_variant_respawn_in_waves = 1,
	_variant_individual_respawn = 2,
	_variant_normal_respawn_rate = 0,
	_variant_map_vehicle = 0,
	_variant_map_pickups = 0,
	_variant_map_weapon = 0,
	_variant_carrier_extra_damage = 0,
	_variant_carrier_speed_75_percent = 0,
	_variant_team_objectives = 0,
	_variant_one_team_objective = 1,
	_variant_neutral_objective = 2,
	k_variant_default_ball_marker = 0,
	k_variant_default_assault_marker = 1,
	k_variant_default_ctf_marker = 0,
	k_variant_default_round_seconds = 0x1e0,
	k_variant_default_team_respawn_seconds = 10,
	k_variant_default_respawn_seconds = 5,
	k_variant_default_betrayal_seconds = 10,
	k_variant_default_hill_seconds = 0x3c,
	k_variant_default_arm_seconds = 5,
	k_variant_default_fuse_seconds = 3,
	k_variant_default_reset_seconds = 0x1e,
	k_variant_default_capture_seconds = 5,
	k_variant_default_neutralization_seconds = 5,
	k_slayer_default_off = 5,
	k_slayer_default_on = 2,
	k_juggernaut_default_off = 0x24,
	k_juggernaut_default_on = 0x1b,
	k_assault_default_off = 0xdc,
	k_assault_default_on = 0x22,
	k_ctf_default_off = 0xfc,
	k_ctf_default_on = 2
};

// The defaults table, game engine and saved file each use a different order for game types.
__forceinline s_game_variant *variant_defaults_initialize(s_game_variant *variant, long defaults_index)
{
	s_game_variant result;
	long engine = _match_engine_slayer;
	long string_handle = 0;
	word name[k_variant_localized_name_capacity];

	// Choose the engine and the string for the default name.
	memset(&result, 0, sizeof(result));
	switch (defaults_index)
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

	// The saved name has less room than the translation buffer.
	name[0] = 0;
	if (g_globals_tag && g_globals_tag->index != NONE)
	{
		s_multiplayer_globals_element *elements = ((s_multiplayer_globals *)g_tag_instances[g_globals_tag->index & 0xffff].bytes)->elements;

		if (elements->string_list_tag_index != NONE)
		{
			localized_text_copy(elements->string_list_tag_index, string_handle, name);
		}
	}
	wcsncpy(result.name, name, k_variant_name_limit);
	result.name[k_variant_name_limit] = 0;
	result.engine_type = engine;
	result.preset_text_index = -1;

	// The last three defaults use teams. Other modes start with individual scoring.
	bool teams_by_default = defaults_index >= _variant_defaults_capture_the_flag && defaults_index <= _variant_defaults_territories;

	if (teams_by_default)
	{
		result.rule_flags |= k_variant_teams_flag;
	}
	else
	{
		result.rule_flags &= ~k_variant_teams_flag;
	}
	result.rule_flags = (result.rule_flags & k_variant_default_keep_mask) | k_variant_default_rules;

	// The score needed to win depends on the mode.
	result.round_limit = _variant_single_round;
	switch (defaults_index)
	{
	case _variant_defaults_slayer:
		result.score_limit = k_variant_default_slayer_score;
		break;
	case _variant_defaults_juggernaut:
		result.score_limit = k_variant_default_juggernaut_score;
		break;
	case _variant_defaults_king_of_the_hill:
		result.score_limit = k_variant_default_hill_score;
		break;
	case _variant_defaults_oddball:
		result.score_limit = k_variant_default_ball_score;
		break;
	case _variant_defaults_territories:
		result.score_limit = k_variant_default_territories_score;
		break;
	case _variant_defaults_capture_the_flag:
		result.score_limit = k_variant_default_ctf_score;
		break;
	case _variant_defaults_assault:
		result.score_limit = k_variant_default_assault_score;
		break;
	}

	// Team modes start with longer respawn and suicide delays.
	result.round_time_limit = k_variant_default_round_seconds;
	result.unknown58 = 0;
	result.unknown74 = k_variant_setting_0f_limit;
	result.living_player_limit = k_variant_player_limit;
	result.starting_lives = _variant_unlimited_lives;
	result.respawn_time = defaults_index >= _variant_defaults_capture_the_flag && defaults_index <= _variant_defaults_territories ?
		k_variant_default_team_respawn_seconds : k_variant_default_respawn_seconds;
	result.suicide_penalty_time = defaults_index >= _variant_defaults_capture_the_flag && defaults_index <= _variant_defaults_territories ?
		k_variant_default_team_respawn_seconds : k_variant_default_respawn_seconds;
	result.shield_mode = _variant_normal_shields;
	result.team_scoring = _variant_add_team_points;
	result.team_respawn_mode = _variant_individual_respawn;
	result.betrayal_penalty_time = k_variant_default_betrayal_seconds;
	result.unknownb0 = 0;

	// Start with the map's vehicle and weapon choices.
	result.vehicle_respawn_rate = _variant_normal_respawn_rate;
	result.first_vehicle_choice = _variant_map_vehicle;
	result.second_vehicle_choice = _variant_map_vehicle;
	result.third_vehicle_choice = _variant_map_vehicle;
	result.fourth_vehicle_choice = _variant_map_vehicle;
	result.fifth_vehicle_choice = _variant_map_vehicle;
	result.sixth_vehicle_choice = _variant_map_vehicle;
	result.seventh_vehicle_choice = _variant_map_vehicle;
	result.map_pickup_palette = _variant_map_pickups;
	result.weapon_respawn_rate = _variant_normal_respawn_rate;
	result.primary_starting_weapon = _variant_map_weapon;
	result.secondary_starting_weapon = _variant_map_weapon;

	// Only the selected mode owns the last part of the variant.
	switch (defaults_index)
	{
	case _variant_defaults_slayer:
		result.engine_flags = (result.engine_flags & ~k_slayer_default_off) | k_slayer_default_on;
		break;
	case _variant_defaults_juggernaut:
		result.king.mode_parameter = k_variant_default_juggernaut_speed;
		result.king.flags = (result.king.flags & ~k_juggernaut_default_off) | k_juggernaut_default_on;
		break;
	case _variant_defaults_king_of_the_hill:
		result.king.flags &= ~k_variant_hill_mask;
		result.king.mode_parameter = k_variant_default_hill_seconds;
		break;
	case _variant_defaults_oddball:
		result.ball.flags &= ~k_variant_ball_mask;
		result.ball.ball_count = k_variant_default_ball_count;
		result.ball.carrier_damage = _variant_carrier_extra_damage;
		result.ball.carrier_speed = _variant_carrier_speed_75_percent;
		result.ball.marker_mode = k_variant_default_ball_marker;
		break;
	case _variant_defaults_assault:
		result.flag.flags = (result.flag.flags & ~k_assault_default_off) | k_assault_default_on;
		result.flag.carrier_damage = _variant_carrier_extra_damage;
		result.flag.bomb_arming_time = k_variant_default_arm_seconds;
		result.flag.bomb_fuse_time = k_variant_default_fuse_seconds;
		result.flag.reset_time = k_variant_default_reset_seconds;
		result.flag.carrier_speed = _variant_carrier_speed_75_percent;
		result.flag.objective_mode = _variant_team_objectives;
		result.flag.marker_mode = k_variant_default_assault_marker;
		break;
	case _variant_defaults_capture_the_flag:
		result.flag.flags = (result.flag.flags & ~k_ctf_default_off) | k_ctf_default_on;
		result.flag.carrier_damage = _variant_carrier_extra_damage;
		result.flag.bomb_arming_time = 0;
		result.flag.bomb_fuse_time = 0;
		result.flag.reset_time = k_variant_default_reset_seconds;
		result.flag.carrier_speed = _variant_carrier_speed_75_percent;
		result.flag.objective_mode = _variant_team_objectives;
		result.flag.marker_mode = k_variant_default_ctf_marker;
		break;
	case _variant_defaults_territories:
		result.territories.capture_time = k_variant_default_capture_seconds;
		result.territories.territory_count = k_variant_default_territory_count;
		result.territories.neutralization_time = k_variant_default_neutralization_seconds;
		break;
	}
	*variant = result;
	return variant;
}

/* Checks the name terminator, flags and setting ranges. */
bool __fastcall game_variant_validate_or_reset(s_game_variant *variant);

#endif
