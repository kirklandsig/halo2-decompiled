// @flags /O1 /arch:SSE /Gr
// The menus for a game variant (a set of multiplayer rules) use this table to read and write settings by index.
// Presets and game type defaults use it to override individual settings in s_game_variant.
// Each function in the table gives the byte offset and storage type of one field. For flags it also
// gives the bit number. The menu reads and writes through a pointer of the selected type.
// Start at game_variant_read_menu_option and game_variant_set_setting, at the end.

#include "base_definitions.h"
#include "game_variant_validation.h"
#include "x87_round.h"
#include "game_variant_fields.h"

enum { k_variant_setting_count = 0x70 };

enum e_variant_field_type
{
	_variant_word_bit = 0,
	_variant_dword_bit = 1,
	_variant_boolean = 2,
	_variant_byte = 3,
	_variant_short = 4,
	_variant_long = 5,
	_variant_real = 6
};

// What a function of the table gives besides the byte offset in s_game_variant and the type to read or write there:
// the number of the bit for a flag, or for a number the factor from the stored value to the menu value.
union u_variant_field_parameter
{
	long bit;
	real scale;
};

// A function of the table. It fills in all three outputs for its setting.
typedef void (__stdcall *t_variant_field_info)(long *type, long *offset, u_variant_field_parameter *parameter);

void __stdcall game_variant_round_limit_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_score_limit_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_time_limit_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_map_reset_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_tiebreaker_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_optional_team_field(long *type, long *offset, u_variant_field_parameter *parameter);
// Locate the integer fields for menu settings 0x0e and 0x0f. Their effects on play are unknown.
void __stdcall game_variant_setting_0e_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_setting_0f_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_living_players_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_lives_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_respawn_time_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_suicide_penalty_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_shields_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_motion_sensor_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_camouflage_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_team_switching_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_team_scoring_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_team_respawn_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_friendly_fire_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_betrayal_penalty_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_damage_boost_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_damage_resistance_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_respawn_balance_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_touch_return_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_objective_mode_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_home_flag_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_objective_reset_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_carrier_speed_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_carrier_damage_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_carrier_vehicle_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_objective_marker_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_carrier_resistance_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_carrier_camouflage_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_bomb_arming_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_bomb_fuse_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_retained_charge_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_oddball_damage_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_oddball_speed_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_oddball_marker_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_objective_overtime_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_slayer_bonus_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_mode_parameter_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_territory_count_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_territory_neutralization_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_vehicle_respawn_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_first_vehicle_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_second_vehicle_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_third_vehicle_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_fourth_vehicle_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_fifth_vehicle_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_sixth_vehicle_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_seventh_vehicle_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_weapon_set_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_shield_pickup_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_camouflage_pickup_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_grenade_pickups_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_weapon_respawn_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_starting_grenades_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_primary_weapon_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_secondary_weapon_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_teams_field(long *type, long *offset, u_variant_field_parameter *parameter);
void __stdcall game_variant_team_limit_field(long *type, long *offset, u_variant_field_parameter *parameter);

// Each entry describes one setting, or is zero for an unused index. Several indexes share a function
// because the game modes give the same place in the variant different meanings. Such a function is named
// after one of these meanings, and the comment above it gives the others. The setting tags of the menu
// (s_game_variant_setting_definition) hold the index that each menu item uses.
t_variant_field_info g_game_variant_fields_table[k_variant_setting_count] =
{
	// 0x00 through 0x0f
	game_variant_round_limit_field, game_variant_score_limit_field,
	game_variant_score_limit_field, game_variant_score_limit_field,
	game_variant_score_limit_field, game_variant_score_limit_field,
	game_variant_score_limit_field, game_variant_score_limit_field,
	game_variant_score_limit_field, game_variant_score_limit_field,
	game_variant_time_limit_field, game_variant_map_reset_field,
	game_variant_tiebreaker_field, game_variant_optional_team_field,
	game_variant_setting_0e_field, game_variant_setting_0f_field,
	// 0x10 through 0x1f
	game_variant_lives_field, game_variant_respawn_time_field,
	game_variant_suicide_penalty_field, game_variant_shields_field,
	game_variant_motion_sensor_field, game_variant_camouflage_field,
	game_variant_team_switching_field, game_variant_team_scoring_field,
	game_variant_friendly_fire_field, game_variant_team_respawn_field,
	game_variant_betrayal_penalty_field, 0,
	game_variant_slayer_bonus_field, game_variant_objective_overtime_field,
	game_variant_touch_return_field, 0,
	// 0x20 through 0x2f
	0, 0,
	0, 0,
	0, 0,
	game_variant_slayer_bonus_field, game_variant_objective_overtime_field,
	game_variant_mode_parameter_field, game_variant_touch_return_field,
	game_variant_home_flag_field, game_variant_mode_parameter_field,
	game_variant_oddball_damage_field, game_variant_oddball_speed_field,
	game_variant_slayer_bonus_field, game_variant_oddball_marker_field,
	// 0x30 through 0x3f
	0, 0,
	game_variant_objective_mode_field, game_variant_objective_overtime_field,
	game_variant_touch_return_field, game_variant_home_flag_field,
	game_variant_objective_reset_field, game_variant_carrier_speed_field,
	game_variant_carrier_damage_field, game_variant_carrier_vehicle_field,
	game_variant_objective_marker_field, game_variant_objective_mode_field,
	game_variant_objective_overtime_field, game_variant_objective_reset_field,
	game_variant_home_flag_field, game_variant_bomb_arming_field,
	// 0x40 through 0x4f
	game_variant_carrier_speed_field, game_variant_carrier_damage_field,
	game_variant_carrier_vehicle_field, game_variant_objective_marker_field,
	game_variant_home_flag_field, game_variant_carrier_vehicle_field,
	game_variant_retained_charge_field, game_variant_objective_overtime_field,
	game_variant_touch_return_field, game_variant_slayer_bonus_field,
	game_variant_territory_count_field, game_variant_vehicle_respawn_field,
	game_variant_first_vehicle_field, game_variant_second_vehicle_field,
	game_variant_third_vehicle_field, game_variant_fourth_vehicle_field,
	// 0x50 through 0x5f
	game_variant_fifth_vehicle_field, game_variant_sixth_vehicle_field,
	game_variant_seventh_vehicle_field, game_variant_weapon_set_field,
	game_variant_shield_pickup_field, game_variant_camouflage_pickup_field,
	game_variant_grenade_pickups_field, game_variant_weapon_respawn_field,
	game_variant_starting_grenades_field, game_variant_primary_weapon_field,
	game_variant_living_players_field, game_variant_teams_field,
	game_variant_touch_return_field, game_variant_team_limit_field,
	game_variant_secondary_weapon_field, game_variant_bomb_fuse_field,
	// 0x60 through 0x6f
	game_variant_mode_parameter_field, game_variant_retained_charge_field,
	game_variant_territory_neutralization_field, game_variant_mode_parameter_field,
	game_variant_objective_overtime_field, game_variant_carrier_vehicle_field,
	game_variant_touch_return_field, game_variant_home_flag_field,
	game_variant_damage_boost_field, game_variant_damage_resistance_field,
	game_variant_carrier_resistance_field, game_variant_carrier_camouflage_field,
	game_variant_carrier_resistance_field, game_variant_carrier_resistance_field,
	game_variant_carrier_camouflage_field, game_variant_respawn_balance_field,
};

// Locates the choice of the round or win limit. Choices 0 through 3 play 1, 2, 4 or 6 rounds.
// Choices 4 through 6 end the match at 2, 3 or 4 wins. A match lasts at most 32 rounds.
// @retail 0x236ae6
void __stdcall game_variant_round_limit_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_long;
	*offset = offsetof(s_game_variant, round_limit);
	parameter->scale = 1.0f;
}

// Locates the score needed to win a round. All nine settings share it. Zero disables it.
// @retail 0x236b0d
void __stdcall game_variant_score_limit_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_long;
	*offset = offsetof(s_game_variant, score_limit);
	parameter->scale = 1.0f;
}

// Locates the round time limit in seconds before overtime. Zero disables it.
// @retail 0x236b34
void __stdcall game_variant_time_limit_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_long;
	*offset = offsetof(s_game_variant, round_time_limit);
	parameter->scale = 1.0f;
}

// Identifies the flag that clears the map and restores its item placements between rounds.
// @retail 0x236b5b
void __stdcall game_variant_map_reset_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_dword_bit;
	*offset = offsetof(s_game_variant, rule_flags);
	parameter->bit = _variant_map_reset_bit;
}

// Identifies the flag that adds more statistics to break ties in the final standings.
// @retail 0x236b7c
void __stdcall game_variant_tiebreaker_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_dword_bit;
	*offset = offsetof(s_game_variant, rule_flags);
	parameter->bit = _variant_tiebreaker_bit;
}

// Identifies the flag that lets a lobby player select no team.
// @retail 0x236b9d
void __stdcall game_variant_optional_team_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_dword_bit;
	*offset = offsetof(s_game_variant, rule_flags);
	parameter->bit = _variant_optional_team_bit;
}

// Locates menu setting 0x0e. Its effect on play is unknown.
// Validation accepts 0 through 2. The default is 0.
// @retail 0x236bbe
void __stdcall game_variant_setting_0e_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_long;
	*offset = offsetof(s_game_variant, menu_setting_0e);
	parameter->scale = 1.0f;
}

// Locates menu setting 0x0f. Its effect on play is unknown.
// Validation accepts 0 through 16. The default is 16.
// @retail 0x236be5
void __stdcall game_variant_setting_0f_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_long;
	*offset = offsetof(s_game_variant, menu_setting_0f);
	parameter->scale = 1.0f;
}

// Locates the limit on living players that holds up respawns per team or, without teams, per game.
// Zero disables the limit.
// @retail 0x236c0c
void __stdcall game_variant_living_players_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_long;
	*offset = offsetof(s_game_variant, living_player_limit);
	parameter->scale = 1.0f;
}

// Locates the number of lives each player starts with, where zero allows unlimited lives.
// @retail 0x236c33
void __stdcall game_variant_lives_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_long;
	*offset = offsetof(s_game_variant, starting_lives);
	parameter->scale = 1.0f;
}

// Locates the base respawn delay or wave interval in seconds.
// @retail 0x236c5a
void __stdcall game_variant_respawn_time_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_long;
	*offset = offsetof(s_game_variant, respawn_time);
	parameter->scale = 1.0f;
}

// Locates the extra seconds before respawn after a suicide. The penalty can delay entry into a respawn wave or
// countdown.
// @retail 0x236c81
void __stdcall game_variant_suicide_penalty_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_long;
	*offset = offsetof(s_game_variant, suicide_penalty_time);
	parameter->scale = 1.0f;
}

// Locates the setting for normal, disabled or triple shields.
// Triple shields require a separate flag for the Juggernaut.
// @retail 0x236ca8
void __stdcall game_variant_shields_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_long;
	*offset = offsetof(s_game_variant, shield_mode);
	parameter->scale = 1.0f;
}

// Identifies the flag that enables the motion sensor for players by default.
// @retail 0x236ccf
void __stdcall game_variant_motion_sensor_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_dword_bit;
	*offset = offsetof(s_game_variant, rule_flags);
	parameter->bit = _variant_motion_sensor_bit;
}

// Identifies the flag that gives players active camouflage unless the game mode overrides it.
// @retail 0x236ceb
void __stdcall game_variant_camouflage_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_dword_bit;
	*offset = offsetof(s_game_variant, rule_flags);
	parameter->bit = _variant_camouflage_bit;
}

// Identifies the flag that lets players change teams from the pause menu in custom games
// with teams or a no-team option.
// @retail 0x236d0c
void __stdcall game_variant_team_switching_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_dword_bit;
	*offset = offsetof(s_game_variant, rule_flags);
	parameter->bit = _variant_team_switching_bit;
}

// Locates the rule for adding team points or raising the team score to the lowest or highest player score.
// @retail 0x236d2d
void __stdcall game_variant_team_scoring_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_long;
	*offset = offsetof(s_game_variant, team_scoring);
	parameter->scale = 1.0f;
}

// Locates the rule for respawning with teammates, at fixed intervals or after an individual delay.
// A teammate's countdown can shorten the delay only if it meets the minimum wait.
// @retail 0x236d54
void __stdcall game_variant_team_respawn_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_long;
	*offset = offsetof(s_game_variant, team_respawn_mode);
	parameter->scale = 1.0f;
}

// Identifies the flag that lets teammates hurt each other.
// @retail 0x236d7b
void __stdcall game_variant_friendly_fire_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_dword_bit;
	*offset = offsetof(s_game_variant, rule_flags);
	parameter->bit = _variant_friendly_fire_bit;
}

// Locates the extra seconds before the killer's next respawn if the victim is nonhostile
// and has a zero respawn timer.
// @retail 0x236d9c
void __stdcall game_variant_betrayal_penalty_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_long;
	*offset = offsetof(s_game_variant, betrayal_penalty_time);
	parameter->scale = 1.0f;
}

// Identifies the flag that makes players deal 1.5 times the damage to other players, unless the game mode overrides it.
// @retail 0x236dc3
void __stdcall game_variant_damage_boost_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_dword_bit;
	*offset = offsetof(s_game_variant, rule_flags);
	parameter->bit = _variant_damage_boost_bit;
}

// Identifies the flag that makes players take half the damage from other players, unless the game mode overrides it.
// @retail 0x236de4
void __stdcall game_variant_damage_resistance_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_dword_bit;
	*offset = offsetof(s_game_variant, rule_flags);
	parameter->bit = _variant_damage_resistance_bit;
}

// Identifies the flag that delays respawns on larger teams to balance play.
// The smallest team that has players sets how many places each team gets. It counts those alive or free to
// respawn. Every team gets at least two places.
// @retail 0x236e05
void __stdcall game_variant_respawn_balance_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_dword_bit;
	*offset = offsetof(s_game_variant, rule_flags);
	parameter->bit = _variant_respawn_balance_bit;
}

// Identifies a flag for touch returns, Slayer death penalties, extra damage dealt on the hill,
// ball carrier damage resistance or Juggernaut camouflage. Touch returns apply to friendly
// flags and enemy bombs away from home until the finish countdown starts.
// @retail 0x236e26
void __stdcall game_variant_touch_return_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_dword_bit;
	*offset = offsetof(s_game_variant, engine_flags);
	parameter->bit = _variant_touch_return_bit;
}

// Locates the rule for using team, single or neutral objectives in Capture the Flag and Assault.
// @retail 0x236e47
void __stdcall game_variant_objective_mode_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_long;
	*offset = offsetof(s_game_variant, flag.objective_mode);
	parameter->scale = 1.0f;
}

// Identifies a flag for requiring the home flag to score when each team has a flag,
// resisting damage on the hill or losing a point for kills between two non-Juggernauts.
// @retail 0x236e6e
void __stdcall game_variant_home_flag_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_dword_bit;
	*offset = offsetof(s_game_variant, engine_flags);
	parameter->bit = _variant_home_flag_bit;
}

// Locates the return timer in seconds for a dropped flag or bomb.
// A nearby eligible player pauses it unless the bomb is armed.
// @retail 0x236e8f
void __stdcall game_variant_objective_reset_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_long;
	*offset = offsetof(s_game_variant, flag.reset_time);
	parameter->scale = 1.0f;
}

// Locates the speed setting for flag and bomb carriers, which allows 75%, 100% or 125% of normal speed.
// @retail 0x236eb6
void __stdcall game_variant_carrier_speed_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_long;
	*offset = offsetof(s_game_variant, flag.carrier_speed);
	parameter->scale = 1.0f;
}

// Locates the rule for extra damage dealt by a player carrying a flag or bomb, which 0 turns on.
// @retail 0x236edd
void __stdcall game_variant_carrier_damage_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_long;
	*offset = offsetof(s_game_variant, flag.carrier_damage);
	parameter->scale = 1.0f;
}

// Identifies a flag for carrying flags or bombs into vehicles, camouflage on the hill
// or increased Juggernaut damage.
// @retail 0x236f04
void __stdcall game_variant_carrier_vehicle_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_dword_bit;
	*offset = offsetof(s_game_variant, engine_flags);
	parameter->bit = _variant_carrier_vehicle_bit;
}

// Locates the rule for when the HUD marks friendly flags, enemy bombs and neutral objectives.
// A friendly carrier hides the item marker. A viewer with a unit can see the item on a teammate's
// marker if the item has an objective slot.
// @retail 0x236f25
void __stdcall game_variant_objective_marker_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_long;
	*offset = offsetof(s_game_variant, flag.marker_mode);
	parameter->scale = 1.0f;
}

// Identifies the flag that reduces damage taken by a flag carrier, bomb carrier or Juggernaut.
// @retail 0x236f4c
void __stdcall game_variant_carrier_resistance_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_dword_bit;
	*offset = offsetof(s_game_variant, engine_flags);
	parameter->bit = _variant_carrier_resistance_bit;
}

// Identifies the flag that gives a player carrying a flag or bomb active camouflage.
// @retail 0x236f6d
void __stdcall game_variant_carrier_camouflage_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_dword_bit;
	*offset = offsetof(s_game_variant, engine_flags);
	parameter->bit = _variant_carrier_camouflage_bit;
}

// Locates the number of seconds needed to arm the bomb.
// @retail 0x236f8e
void __stdcall game_variant_bomb_arming_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_short;
	*offset = offsetof(s_game_variant, flag.bomb_arming_time);
	parameter->scale = 1.0f;
}

// Locates the bomb fuse in seconds. Each second the fuse is capped at the longer of five
// seconds and the return time. Returning the bomb can detonate it early.
// @retail 0x236fb5
void __stdcall game_variant_bomb_fuse_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_short;
	// A zero fuse starts the planted bomb's countdown at 10 seconds, but the HUD measures its remaining fraction against 5.
	*offset = offsetof(s_game_variant, flag.bomb_fuse_time);
	parameter->scale = 1.0f;
}

// Identifies a flag for keeping bomb charge on drops away from home or giving the Juggernaut
// unlimited ammunition. Losing charge does not disarm a bomb.
// @retail 0x236fdc
void __stdcall game_variant_retained_charge_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_dword_bit;
	*offset = offsetof(s_game_variant, engine_flags);
	parameter->bit = _variant_retained_charge_bit;
}

// Locates the rule for extra damage dealt by the ball carrier, which 0 turns on.
// @retail 0x236ffd
void __stdcall game_variant_oddball_damage_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_short;
	*offset = offsetof(s_game_variant, ball.carrier_damage);
	parameter->scale = 1.0f;
}

// Locates the speed setting for ball carriers, which allows 75%, 100% or 125% of normal speed.
// @retail 0x237024
void __stdcall game_variant_oddball_speed_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_short;
	*offset = offsetof(s_game_variant, ball.carrier_speed);
	parameter->scale = 1.0f;
}

// Locates the rule for showing markers for loose balls and their carriers.
// @retail 0x23704b
void __stdcall game_variant_oddball_marker_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_short;
	*offset = offsetof(s_game_variant, ball.marker_mode);
	parameter->scale = 1.0f;
}

// Identifies a flag for objective overtime, Slayer suicide penalties, scoring by every team member
// on the hill, camouflage of the ball carrier or triple Juggernaut shields, depending on mode.
// @retail 0x237072
void __stdcall game_variant_objective_overtime_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_dword_bit;
	*offset = offsetof(s_game_variant, engine_flags);
	parameter->bit = _variant_objective_overtime_bit;
}

// Identifies a flag for Slayer bonuses, uncontested hill scoring, carrying the ball into
// vehicles or the Juggernaut's motion sensor. An uncontested hill holds exactly one team
// or, without teams, one player.
// @retail 0x23708e
void __stdcall game_variant_slayer_bonus_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_dword_bit;
	*offset = offsetof(s_game_variant, engine_flags);
	parameter->bit = _variant_slayer_bonus_bit;
}

// Locates the short that holds the ball count, hill move interval, Juggernaut speed or territory capture time,
// depending on the game mode.
// @retail 0x2370ac
void __stdcall game_variant_mode_parameter_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_short;
	*offset = offsetof(s_game_variant, king.mode_parameter);
	parameter->scale = 1.0f;
}

// Locates the number of territories to put in play.
// @retail 0x2370d3
void __stdcall game_variant_territory_count_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_short;
	*offset = offsetof(s_game_variant, territories.territory_count);
	parameter->scale = 1.0f;
}

// Locates the time needed to remove enemy control of a territory before claiming it.
// @retail 0x2370fa
void __stdcall game_variant_territory_neutralization_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_short;
	*offset = offsetof(s_game_variant, territories.neutralization_time);
	parameter->scale = 1.0f;
}

// Locates the setting for normal, disabled, faster or slower vehicle respawns.
// @retail 0x237121
void __stdcall game_variant_vehicle_respawn_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_byte;
	*offset = offsetof(s_game_variant, vehicle_respawn_rate);
	parameter->scale = 1.0f;
}

// Locates the vehicle choice for map placements of the kind _map_equipment_five_way_first, with five alternatives
// plus default, random and none. The map gives each vehicle placement one of seven kinds (e_map_equipment_kind in
// game_engine_shared_rules.cpp). c_engine_equipment::choose there takes the setting that belongs to the kind.
// @retail 0x237148
void __stdcall game_variant_first_vehicle_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_byte;
	*offset = offsetof(s_game_variant, first_vehicle_choice);
	parameter->scale = 1.0f;
}

// Locates the vehicle choice for the placement kind _map_equipment_five_way_second, which has the same five
// alternatives as the first.
// @retail 0x23716f
void __stdcall game_variant_second_vehicle_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_byte;
	*offset = offsetof(s_game_variant, second_vehicle_choice);
	parameter->scale = 1.0f;
}

// Locates the vehicle choice for the placement kind _map_equipment_two_way_first, with two alternatives
// plus default, random and none.
// @retail 0x237196
void __stdcall game_variant_third_vehicle_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_byte;
	*offset = offsetof(s_game_variant, third_vehicle_choice);
	parameter->scale = 1.0f;
}

// Locates the vehicle choice for the placement kind _map_equipment_single_vehicle, whose two explicit
// choices use the same vehicle.
// @retail 0x2371bd
void __stdcall game_variant_fourth_vehicle_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_byte;
	*offset = offsetof(s_game_variant, fourth_vehicle_choice);
	parameter->scale = 1.0f;
}

// Locates the vehicle choice for the placement kind _map_equipment_two_way_second, which has the same two
// alternatives as the first.
// @retail 0x2371e4
void __stdcall game_variant_fifth_vehicle_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_byte;
	*offset = offsetof(s_game_variant, fifth_vehicle_choice);
	parameter->scale = 1.0f;
}

// Locates the vehicle choice for the placement kind _map_equipment_four_way_first, with four alternatives
// plus default, random and none.
// @retail 0x23720b
void __stdcall game_variant_sixth_vehicle_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_byte;
	*offset = offsetof(s_game_variant, sixth_vehicle_choice);
	parameter->scale = 1.0f;
}

// Locates the vehicle choice for the placement kind _map_equipment_four_way_second, which has the same four
// alternatives as the first.
// @retail 0x237232
void __stdcall game_variant_seventh_vehicle_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_byte;
	*offset = offsetof(s_game_variant, seventh_vehicle_choice);
	parameter->scale = 1.0f;
}

// Locates the weapon set that replaces or removes map weapons listed in the multiplayer globals.
// @retail 0x237259
void __stdcall game_variant_weapon_set_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_byte;
	*offset = offsetof(s_game_variant, map_pickup_palette);
	parameter->scale = 1.0f;
}

// Identifies the flag that permits shield pickups when player shields are enabled.
// @retail 0x237280
void __stdcall game_variant_shield_pickup_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_dword_bit;
	*offset = offsetof(s_game_variant, rule_flags);
	parameter->bit = _variant_shield_pickup_bit;
}

// Identifies the flag that allows camouflage pickups regardless of the shield setting.
// Camouflage comes first in individual_pickup_references.
// @retail 0x2372a1
void __stdcall game_variant_camouflage_pickup_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_dword_bit;
	*offset = offsetof(s_game_variant, rule_flags);
	parameter->bit = _variant_camouflage_pickup_bit;
}

// Identifies the flag that allows both grenade pickups listed in paired_pickups.
// @retail 0x2372c2
void __stdcall game_variant_grenade_pickups_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_dword_bit;
	*offset = offsetof(s_game_variant, rule_flags);
	parameter->bit = _variant_grenade_pickups_bit;
}

// Locates the setting for normal, disabled, faster or slower weapon respawns.
// @retail 0x2372e3
void __stdcall game_variant_weapon_respawn_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_byte;
	*offset = offsetof(s_game_variant, weapon_respawn_rate);
	parameter->scale = 1.0f;
}

// Identifies the flag that lets players keep their starting grenades.
// @retail 0x23730a
void __stdcall game_variant_starting_grenades_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_dword_bit;
	*offset = offsetof(s_game_variant, rule_flags);
	parameter->bit = _variant_starting_grenades_bit;
}

// Locates the selection for the primary weapon a player starts with.
// @retail 0x23732b
void __stdcall game_variant_primary_weapon_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_byte;
	*offset = offsetof(s_game_variant, primary_starting_weapon);
	parameter->scale = 1.0f;
}

// Locates the selection for the secondary weapon a player starts with.
// @retail 0x237352
void __stdcall game_variant_secondary_weapon_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_byte;
	*offset = offsetof(s_game_variant, secondary_starting_weapon);
	parameter->scale = 1.0f;
}

// Identifies the flag that enables teams.
// @retail 0x237379
void __stdcall game_variant_teams_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_dword_bit;
	*offset = offsetof(s_game_variant, rule_flags);
	parameter->bit = _variant_teams_bit;
}

// Locates the limit for filling empty team slots. Zero allows eight teams.
// Teams chosen by players stay in play even above the limit.
// @retail 0x237397
void __stdcall game_variant_team_limit_field(long *type, long *offset, u_variant_field_parameter *parameter)
{
	*type = _variant_long;
	*offset = offsetof(s_game_variant, team_limit);
	parameter->scale = 1.0f;
}

// Writes a menu value to the variant's setting with this index. Ignores an index without a setting.
// A nonzero value sets a flag. Numeric values are stored without a range check.
// Every numeric setting in this table has scale 1. The integer cases round the reciprocal before multiplying.
// @retail 0x2373be
void game_variant_set_setting(long setting_index, void *variant, long field_store_amount)
{
	t_variant_field_info describe;
	long type;
	long offset;
	u_variant_field_parameter parameter;

	describe = (setting_index >= 0 && setting_index < k_variant_setting_count) ?
		g_game_variant_fields_table[setting_index] : 0;
	if (variant && describe)
	{
		describe(&type, &offset, &parameter);

		switch (type)
		{
		case _variant_word_bit:
			if (field_store_amount)
				*(word *)((byte *)variant + offset) |= (word)(1 << parameter.bit);
			else
				*(word *)((byte *)variant + offset) &= ~(word)(1 << parameter.bit);
			break;
		case _variant_dword_bit:
			if (field_store_amount)
				*(dword *)((byte *)variant + offset) |= (1 << parameter.bit);
			else
				*(dword *)((byte *)variant + offset) &= ~(1 << parameter.bit);
			break;
		case _variant_boolean:
			*(byte *)((byte *)variant + offset) = (field_store_amount != 0);
			break;
		case _variant_byte:
			field_store_amount *= real_to_long(1.0f / parameter.scale);
			*(byte *)((byte *)variant + offset) = (byte)field_store_amount;
			break;
		case _variant_short:
			field_store_amount *= real_to_long(1.0f / parameter.scale);
			*(word *)((byte *)variant + offset) = (word)field_store_amount;
			break;
		case _variant_long:
			field_store_amount *= real_to_long(1.0f / parameter.scale);
			*(long *)((byte *)variant + offset) = field_store_amount;
			break;
		case _variant_real:
			*(real *)((byte *)variant + offset) = (1.0f / parameter.scale) * (real)field_store_amount;
			break;
		}
	}
}

// Returns the menu value for this setting, or zero if the variant or setting is missing.
// Byte choices read as unsigned even though the variant stores them in char fields.
// @retail 0x2374f0
long game_variant_read_menu_option(void *variant, long setting_index)
{
	long result = 0;
	t_variant_field_info describe;

	describe = (setting_index >= 0 && setting_index < k_variant_setting_count) ?
		g_game_variant_fields_table[setting_index] : 0;
	if (describe && variant)
	{
		long type;
		long offset;
		u_variant_field_parameter parameter;

		describe(&type, &offset, &parameter);
		switch (type)
		{
		case _variant_word_bit:
			result = (*(short *)((byte *)variant + offset) & (1 << parameter.bit)) != 0;
			break;
		case _variant_dword_bit:
			result = (*(long *)((byte *)variant + offset) & (1 << parameter.bit)) != 0;
			break;
		case _variant_boolean:
			result = (bool)*(byte *)((byte *)variant + offset);
			break;
		case _variant_byte:
			result = real_to_long((real)*(byte *)((byte *)variant + offset) * parameter.scale);
			break;
		case _variant_short:
			result = real_to_long((real)*(short *)((byte *)variant + offset) * parameter.scale);
			break;
		case _variant_long:
			result = real_to_long((real)*(long *)((byte *)variant + offset) * parameter.scale);
			break;
		case _variant_real:
			result = real_to_long(*(real *)((byte *)variant + offset) * parameter.scale);
			break;
		}
	}
	return result;
}
