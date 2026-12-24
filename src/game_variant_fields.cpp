// @flags /O1 /arch:SSE /Gr
// The settings of a game variant by setting index: where each one lies in s_game_variant and how it is
// stored. The variant menus and the preset variants read and write every setting through this table.

#include "base_definitions.h"
#include "slot_handler.h"

// The bit number of a setting that is a flag (i), or the factor from the stored number to the menu's (r).
union field_param
{
	long i;
	real r;
};

// Describes one setting: its type, its byte offset in s_game_variant and its bit number or factor.
// Type 0 is a bit of a word, 1 a bit of a dword, 2 a byte that is true or false, 3 a byte, 4 a short,
// 5 a long and 6 a real. The settings here use only types 1, 3, 4 and 5, always with a factor of one.
typedef void (__stdcall *field_info_proc)(long *type, long *offset, field_param *param);

void __stdcall game_variant_round_limit_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_score_limit_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_time_limit_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_map_reset_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_tiebreaker_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_optional_team_field(long *type, long *offset, field_param *param);
void __stdcall function_236bbe(long *type, long *offset, field_param *param);
void __stdcall function_236be5(long *type, long *offset, field_param *param);
void __stdcall game_variant_living_players_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_lives_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_respawn_time_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_suicide_penalty_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_shields_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_motion_sensor_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_camouflage_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_team_switching_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_team_scoring_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_team_respawn_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_friendly_fire_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_betrayal_penalty_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_damage_boost_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_damage_resistance_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_respawn_balance_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_touch_return_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_objective_mode_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_home_flag_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_objective_reset_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_carrier_speed_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_carrier_damage_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_carrier_vehicle_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_objective_marker_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_carrier_resistance_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_carrier_camouflage_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_bomb_arming_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_bomb_fuse_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_retained_charge_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_oddball_damage_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_oddball_speed_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_oddball_marker_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_objective_overtime_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_slayer_bonus_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_mode_parameter_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_territory_count_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_territory_neutralization_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_vehicle_respawn_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_first_vehicle_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_second_vehicle_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_third_vehicle_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_fourth_vehicle_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_fifth_vehicle_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_sixth_vehicle_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_seventh_vehicle_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_weapon_set_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_shield_pickup_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_single_pickup_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_paired_pickups_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_weapon_respawn_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_starting_grenades_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_primary_weapon_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_secondary_weapon_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_teams_field(long *type, long *offset, field_param *param);
void __stdcall game_variant_team_limit_field(long *type, long *offset, field_param *param);

// The function that describes each setting, by setting index; 0 where an index has no setting. Several
// indexes share a function, because the game modes give the same place in the variant different meanings.
field_info_proc g_game_variant_fields_table[0x70] =
{
	game_variant_round_limit_field, game_variant_score_limit_field, game_variant_score_limit_field, game_variant_score_limit_field, game_variant_score_limit_field, game_variant_score_limit_field, game_variant_score_limit_field, game_variant_score_limit_field, game_variant_score_limit_field, game_variant_score_limit_field, game_variant_time_limit_field, game_variant_map_reset_field, game_variant_tiebreaker_field, game_variant_optional_team_field, function_236bbe, function_236be5,
	game_variant_lives_field, game_variant_respawn_time_field, game_variant_suicide_penalty_field, game_variant_shields_field, game_variant_motion_sensor_field, game_variant_camouflage_field, game_variant_team_switching_field, game_variant_team_scoring_field, game_variant_friendly_fire_field, game_variant_team_respawn_field, game_variant_betrayal_penalty_field, 0, game_variant_slayer_bonus_field, game_variant_objective_overtime_field, game_variant_touch_return_field, 0,
	0, 0, 0, 0, 0, 0, game_variant_slayer_bonus_field, game_variant_objective_overtime_field, game_variant_mode_parameter_field, game_variant_touch_return_field, game_variant_home_flag_field, game_variant_mode_parameter_field, game_variant_oddball_damage_field, game_variant_oddball_speed_field, game_variant_slayer_bonus_field, game_variant_oddball_marker_field,
	0, 0, game_variant_objective_mode_field, game_variant_objective_overtime_field, game_variant_touch_return_field, game_variant_home_flag_field, game_variant_objective_reset_field, game_variant_carrier_speed_field, game_variant_carrier_damage_field, game_variant_carrier_vehicle_field, game_variant_objective_marker_field, game_variant_objective_mode_field, game_variant_objective_overtime_field, game_variant_objective_reset_field, game_variant_home_flag_field, game_variant_bomb_arming_field,
	game_variant_carrier_speed_field, game_variant_carrier_damage_field, game_variant_carrier_vehicle_field, game_variant_objective_marker_field, game_variant_home_flag_field, game_variant_carrier_vehicle_field, game_variant_retained_charge_field, game_variant_objective_overtime_field, game_variant_touch_return_field, game_variant_slayer_bonus_field, game_variant_territory_count_field, game_variant_vehicle_respawn_field, game_variant_first_vehicle_field, game_variant_second_vehicle_field, game_variant_third_vehicle_field, game_variant_fourth_vehicle_field,
	game_variant_fifth_vehicle_field, game_variant_sixth_vehicle_field, game_variant_seventh_vehicle_field, game_variant_weapon_set_field, game_variant_shield_pickup_field, game_variant_single_pickup_field, game_variant_paired_pickups_field, game_variant_weapon_respawn_field, game_variant_starting_grenades_field, game_variant_primary_weapon_field, game_variant_living_players_field, game_variant_teams_field, game_variant_touch_return_field, game_variant_team_limit_field, game_variant_secondary_weapon_field, game_variant_bomb_fuse_field,
	game_variant_mode_parameter_field, game_variant_retained_charge_field, game_variant_territory_neutralization_field, game_variant_mode_parameter_field, game_variant_objective_overtime_field, game_variant_carrier_vehicle_field, game_variant_touch_return_field, game_variant_home_flag_field, game_variant_damage_boost_field, game_variant_damage_resistance_field, game_variant_carrier_resistance_field, game_variant_carrier_camouflage_field, game_variant_carrier_resistance_field, game_variant_carrier_resistance_field, game_variant_carrier_camouflage_field, game_variant_respawn_balance_field,
};

// Locates the setting that ends a match after a fixed number of rounds or wins.
// @retail 0x236ae6
void __stdcall game_variant_round_limit_field(long *type, long *offset, field_param *param)
{
	*type = 5;
	*offset = 0x4c;
	param->r = 1.0f;
}

// Locates the score needed to win a round, shared by all nine score settings.
// @retail 0x236b0d
void __stdcall game_variant_score_limit_field(long *type, long *offset, field_param *param)
{
	*type = 5;
	*offset = 0x50;
	param->r = 1.0f;
}

// Locates the number of seconds allowed for a round.
// @retail 0x236b34
void __stdcall game_variant_time_limit_field(long *type, long *offset, field_param *param)
{
	*type = 5;
	*offset = 0x54;
	param->r = 1.0f;
}

// Identifies the flag that clears the map and restores its item placements between rounds.
// @retail 0x236b5b
void __stdcall game_variant_map_reset_field(long *type, long *offset, field_param *param)
{
	*type = 1;
	*offset = 0x48;
	param->i = 3;
}

// Identifies the flag that adds more statistics to break ties in the final standings.
// @retail 0x236b7c
void __stdcall game_variant_tiebreaker_field(long *type, long *offset, field_param *param)
{
	*type = 1;
	*offset = 0x48;
	param->i = 4;
}

// Identifies the flag that lets a lobby player select no team.
// @retail 0x236b9d
void __stdcall game_variant_optional_team_field(long *type, long *offset, field_param *param)
{
	*type = 1;
	*offset = 0x48;
	param->i = 5;
}

// Locates unknown58, a setting from 0 to 2 that is 0 by default.
// @retail 0x236bbe
void __stdcall function_236bbe(long *type, long *offset, field_param *param)
{
	*type = 5;
	*offset = 0x58;
	param->r = 1.0f;
}

// Locates unknown74, a setting from 0 to 16 that is 16 by default.
// @retail 0x236be5
void __stdcall function_236be5(long *type, long *offset, field_param *param)
{
	*type = 5;
	*offset = 0x74;
	param->r = 1.0f;
}

// Locates the limit on living players per side that determines who must wait to respawn.
// @retail 0x236c0c
void __stdcall game_variant_living_players_field(long *type, long *offset, field_param *param)
{
	*type = 5;
	*offset = 0x78;
	param->r = 1.0f;
}

// Locates the number of lives each player starts with, where zero allows unlimited lives.
// @retail 0x236c33
void __stdcall game_variant_lives_field(long *type, long *offset, field_param *param)
{
	*type = 5;
	*offset = 0x7c;
	param->r = 1.0f;
}

// Locates the base delay in seconds before a dead player can respawn.
// @retail 0x236c5a
void __stdcall game_variant_respawn_time_field(long *type, long *offset, field_param *param)
{
	*type = 5;
	*offset = 0x80;
	param->r = 1.0f;
}

// Locates the extra seconds added to the respawn timer when a player kills themselves.
// @retail 0x236c81
void __stdcall game_variant_suicide_penalty_field(long *type, long *offset, field_param *param)
{
	*type = 5;
	*offset = 0x84;
	param->r = 1.0f;
}

// Locates the setting for normal, disabled or triple player shields.
// @retail 0x236ca8
void __stdcall game_variant_shields_field(long *type, long *offset, field_param *param)
{
	*type = 5;
	*offset = 0x88;
	param->r = 1.0f;
}

// Identifies the flag that enables the motion sensor for players by default.
// @retail 0x236ccf
void __stdcall game_variant_motion_sensor_field(long *type, long *offset, field_param *param)
{
	*type = 1;
	*offset = 0x48;
	param->i = 1;
}

// Identifies the flag that gives players active camouflage unless the game mode overrides it.
// @retail 0x236ceb
void __stdcall game_variant_camouflage_field(long *type, long *offset, field_param *param)
{
	*type = 1;
	*offset = 0x48;
	param->i = 2;
}

// Identifies the flag that permits players to change teams from the pause menu.
// @retail 0x236d0c
void __stdcall game_variant_team_switching_field(long *type, long *offset, field_param *param)
{
	*type = 1;
	*offset = 0x48;
	param->i = 6;
}

// Locates the rule for adding points to a team or using its lowest or highest player score.
// @retail 0x236d2d
void __stdcall game_variant_team_scoring_field(long *type, long *offset, field_param *param)
{
	*type = 5;
	*offset = 0xa4;
	param->r = 1.0f;
}

// Locates the rule for respawning with teammates, at fixed intervals or after an individual delay.
// @retail 0x236d54
void __stdcall game_variant_team_respawn_field(long *type, long *offset, field_param *param)
{
	*type = 5;
	*offset = 0xa8;
	param->r = 1.0f;
}

// Identifies the flag that permits damage between teammates.
// @retail 0x236d7b
void __stdcall game_variant_friendly_fire_field(long *type, long *offset, field_param *param)
{
	*type = 1;
	*offset = 0x48;
	param->i = 7;
}

// Locates the extra respawn delay charged to a player for killing a teammate.
// @retail 0x236d9c
void __stdcall game_variant_betrayal_penalty_field(long *type, long *offset, field_param *param)
{
	*type = 5;
	*offset = 0xac;
	param->r = 1.0f;
}

// Identifies the flag that makes players deal 1.5 times the damage, unless the game mode overrides it.
// @retail 0x236dc3
void __stdcall game_variant_damage_boost_field(long *type, long *offset, field_param *param)
{
	*type = 1;
	*offset = 0x48;
	param->i = 12;
}

// Identifies the flag that makes players take half the damage, unless the game mode overrides it.
// @retail 0x236de4
void __stdcall game_variant_damage_resistance_field(long *type, long *offset, field_param *param)
{
	*type = 1;
	*offset = 0x48;
	param->i = 13;
}

// Identifies the flag that delays respawns on the larger team to keep team sizes even.
// @retail 0x236e05
void __stdcall game_variant_respawn_balance_field(long *type, long *offset, field_param *param)
{
	*type = 1;
	*offset = 0x48;
	param->i = 14;
}

// Identifies a flag for flag and bomb returns on touch, Slayer death penalties, extra damage dealt on the
// hill, damage resistance of the ball carrier or Juggernaut camouflage, depending on mode.
// @retail 0x236e26
void __stdcall game_variant_touch_return_field(long *type, long *offset, field_param *param)
{
	*type = 1;
	*offset = 0xf0;
	param->i = 2;
}

// Locates the rule for using team, single or neutral objectives in Capture the Flag and Assault.
// @retail 0x236e47
void __stdcall game_variant_objective_mode_field(long *type, long *offset, field_param *param)
{
	*type = 5;
	*offset = 0x104;
	param->r = 1.0f;
}

// Identifies a flag for requiring the home flag to score, resisting damage on the hill or losing a point for
// kills between players who are not the Juggernaut, depending on mode.
// @retail 0x236e6e
void __stdcall game_variant_home_flag_field(long *type, long *offset, field_param *param)
{
	*type = 1;
	*offset = 0xf0;
	param->i = 3;
}

// Locates the time in seconds before a dropped flag or bomb returns home.
// @retail 0x236e8f
void __stdcall game_variant_objective_reset_field(long *type, long *offset, field_param *param)
{
	*type = 5;
	*offset = 0xf4;
	param->r = 1.0f;
}

// Locates the speed of a player carrying a flag or bomb: 0 is 75%, 1 is 100% and 2 is 125% of normal.
// @retail 0x236eb6
void __stdcall game_variant_carrier_speed_field(long *type, long *offset, field_param *param)
{
	*type = 5;
	*offset = 0xf8;
	param->r = 1.0f;
}

// Locates the rule for extra damage dealt by a player carrying a flag or bomb, which 0 turns on.
// @retail 0x236edd
void __stdcall game_variant_carrier_damage_field(long *type, long *offset, field_param *param)
{
	*type = 5;
	*offset = 0xfc;
	param->r = 1.0f;
}

// Identifies a flag for carrier vehicle use, camouflage on the hill or increased Juggernaut damage.
// @retail 0x236f04
void __stdcall game_variant_carrier_vehicle_field(long *type, long *offset, field_param *param)
{
	*type = 1;
	*offset = 0xf0;
	param->i = 4;
}

// Locates the rule that decides when a flag or bomb marker appears on the HUD.
// @retail 0x236f25
void __stdcall game_variant_objective_marker_field(long *type, long *offset, field_param *param)
{
	*type = 5;
	*offset = 0x100;
	param->r = 1.0f;
}

// Identifies the flag that reduces damage taken by a flag carrier, bomb carrier or Juggernaut.
// @retail 0x236f4c
void __stdcall game_variant_carrier_resistance_field(long *type, long *offset, field_param *param)
{
	*type = 1;
	*offset = 0xf0;
	param->i = 6;
}

// Identifies the flag that gives a player carrying a flag or bomb active camouflage.
// @retail 0x236f6d
void __stdcall game_variant_carrier_camouflage_field(long *type, long *offset, field_param *param)
{
	*type = 1;
	*offset = 0xf0;
	param->i = 7;
}

// Locates the seconds a bomb carrier must spend in the arming zone to arm the bomb.
// @retail 0x236f8e
void __stdcall game_variant_bomb_arming_field(long *type, long *offset, field_param *param)
{
	*type = 4;
	*offset = 0x108;
	param->r = 1.0f;
}

// Locates the countdown in seconds for a planted bomb.
// @retail 0x236fb5
void __stdcall game_variant_bomb_fuse_field(long *type, long *offset, field_param *param)
{
	*type = 4;
	*offset = 0x10a;
	param->r = 1.0f;
}

// Identifies a flag for keeping bomb charge on a drop or giving the Juggernaut unlimited ammunition.
// @retail 0x236fdc
void __stdcall game_variant_retained_charge_field(long *type, long *offset, field_param *param)
{
	*type = 1;
	*offset = 0xf0;
	param->i = 5;
}

// Locates the rule for extra damage dealt by the ball carrier, which 0 turns on.
// @retail 0x236ffd
void __stdcall game_variant_oddball_damage_field(long *type, long *offset, field_param *param)
{
	*type = 4;
	*offset = 0xf6;
	param->r = 1.0f;
}

// Locates the speed of a player holding a ball: 0 is 75%, 1 is 100% and 2 is 125% of normal.
// @retail 0x237024
void __stdcall game_variant_oddball_speed_field(long *type, long *offset, field_param *param)
{
	*type = 4;
	*offset = 0xf8;
	param->r = 1.0f;
}

// Locates the rule for showing markers for loose balls and their carriers.
// @retail 0x23704b
void __stdcall game_variant_oddball_marker_field(long *type, long *offset, field_param *param)
{
	*type = 4;
	*offset = 0xfa;
	param->r = 1.0f;
}

// Identifies a flag for objective overtime, Slayer suicide penalties, scoring by every team member on the
// hill, camouflage of the ball carrier or Juggernaut shields, depending on mode.
// @retail 0x237072
void __stdcall game_variant_objective_overtime_field(long *type, long *offset, field_param *param)
{
	*type = 1;
	*offset = 0xf0;
	param->i = 1;
}

// Identifies a flag for Slayer bonuses, lone hill control, Oddball vehicle use or the motion sensor of the
// Juggernaut, depending on mode.
// @retail 0x23708e
void __stdcall game_variant_slayer_bonus_field(long *type, long *offset, field_param *param)
{
	*type = 1;
	*offset = 0xf0;
	param->i = 0;
}

// Locates the ball count, hill move interval, Juggernaut speed or territory capture time, depending on mode.
// @retail 0x2370ac
void __stdcall game_variant_mode_parameter_field(long *type, long *offset, field_param *param)
{
	*type = 4;
	*offset = 0xf4;
	param->r = 1.0f;
}

// Locates the number of territories to put in play.
// @retail 0x2370d3
void __stdcall game_variant_territory_count_field(long *type, long *offset, field_param *param)
{
	*type = 4;
	*offset = 0xf0;
	param->r = 1.0f;
}

// Locates the time needed to remove enemy control of a territory before claiming it.
// @retail 0x2370fa
void __stdcall game_variant_territory_neutralization_field(long *type, long *offset, field_param *param)
{
	*type = 4;
	*offset = 0xf2;
	param->r = 1.0f;
}

// Locates the setting for normal, disabled, faster or slower vehicle respawns.
// @retail 0x237121
void __stdcall game_variant_vehicle_respawn_field(long *type, long *offset, field_param *param)
{
	*type = 3;
	*offset = 0xcc;
	param->r = 1.0f;
}

// Locates the vehicle choice for placement kind 1, with five alternatives plus default, random and none.
// @retail 0x237148
void __stdcall game_variant_first_vehicle_field(long *type, long *offset, field_param *param)
{
	*type = 3;
	*offset = 0xcd;
	param->r = 1.0f;
}

// Locates the vehicle choice for placement kind 2, which uses the same five alternatives as kind 1.
// @retail 0x23716f
void __stdcall game_variant_second_vehicle_field(long *type, long *offset, field_param *param)
{
	*type = 3;
	*offset = 0xce;
	param->r = 1.0f;
}

// Locates the vehicle choice for placement kind 3, with two alternatives plus default, random and none.
// @retail 0x237196
void __stdcall game_variant_third_vehicle_field(long *type, long *offset, field_param *param)
{
	*type = 3;
	*offset = 0xcf;
	param->r = 1.0f;
}

// Locates the vehicle choice for placement kind 4, whose two explicit choices use the same vehicle.
// @retail 0x2371bd
void __stdcall game_variant_fourth_vehicle_field(long *type, long *offset, field_param *param)
{
	*type = 3;
	*offset = 0xd0;
	param->r = 1.0f;
}

// Locates the vehicle choice for placement kind 5, which uses the same two alternatives as kind 3.
// @retail 0x2371e4
void __stdcall game_variant_fifth_vehicle_field(long *type, long *offset, field_param *param)
{
	*type = 3;
	*offset = 0xd1;
	param->r = 1.0f;
}

// Locates the vehicle choice for placement kind 6, with four alternatives plus default, random and none.
// @retail 0x23720b
void __stdcall game_variant_sixth_vehicle_field(long *type, long *offset, field_param *param)
{
	*type = 3;
	*offset = 0xd2;
	param->r = 1.0f;
}

// Locates the vehicle choice for placement kind 7, which uses the same four alternatives as kind 6.
// @retail 0x237232
void __stdcall game_variant_seventh_vehicle_field(long *type, long *offset, field_param *param)
{
	*type = 3;
	*offset = 0xd3;
	param->r = 1.0f;
}

// Locates the weapon set that determines which weapons replace the default map pickups.
// @retail 0x237259
void __stdcall game_variant_weapon_set_field(long *type, long *offset, field_param *param)
{
	*type = 3;
	*offset = 0xd4;
	param->r = 1.0f;
}

// Identifies the flag that permits shield pickups when player shields are enabled.
// @retail 0x237280
void __stdcall game_variant_shield_pickup_field(long *type, long *offset, field_param *param)
{
	*type = 1;
	*offset = 0x48;
	param->i = 8;
}

// Identifies the flag that allows the first powerup in the list regardless of the shield setting.
// @retail 0x2372a1
void __stdcall game_variant_single_pickup_field(long *type, long *offset, field_param *param)
{
	*type = 1;
	*offset = 0x48;
	param->i = 9;
}

// Identifies the flag that enables or removes both pickups in the first map item group.
// @retail 0x2372c2
void __stdcall game_variant_paired_pickups_field(long *type, long *offset, field_param *param)
{
	*type = 1;
	*offset = 0x48;
	param->i = 10;
}

// Locates the setting for normal, disabled, faster or slower weapon respawns.
// @retail 0x2372e3
void __stdcall game_variant_weapon_respawn_field(long *type, long *offset, field_param *param)
{
	*type = 3;
	*offset = 0xd5;
	param->r = 1.0f;
}

// Identifies the flag that lets players start with grenades.
// @retail 0x23730a
void __stdcall game_variant_starting_grenades_field(long *type, long *offset, field_param *param)
{
	*type = 1;
	*offset = 0x48;
	param->i = 11;
}

// Locates the selection for the first weapon a player receives on spawning.
// @retail 0x23732b
void __stdcall game_variant_primary_weapon_field(long *type, long *offset, field_param *param)
{
	*type = 3;
	*offset = 0xd6;
	param->r = 1.0f;
}

// Locates the selection for the second weapon a player receives on spawning.
// @retail 0x237352
void __stdcall game_variant_secondary_weapon_field(long *type, long *offset, field_param *param)
{
	*type = 3;
	*offset = 0xd7;
	param->r = 1.0f;
}

// Identifies the flag that enables team play.
// @retail 0x237379
void __stdcall game_variant_teams_field(long *type, long *offset, field_param *param)
{
	*type = 1;
	*offset = 0x48;
	param->i = 0;
}

// Locates the maximum number of teams in play, with zero allowing up to eight.
// @retail 0x237397
void __stdcall game_variant_team_limit_field(long *type, long *offset, field_param *param)
{
	*type = 5;
	*offset = 0xb4;
	param->r = 1.0f;
}

// Writes a menu value to the variant's setting with this index, changing a flag or scaling a number as its
// type asks. An index without a setting is ignored.
// @retail 0x2373be
void game_variant_set_setting(long index, void *base, long field_store_amount)
{
	field_info_proc proc;
	long type;
	long offset;
	field_param param;

	proc = (index >= 0 && index < 0x70) ? g_game_variant_fields_table[index] : 0;
	if (base && proc)
	{
		proc(&type, &offset, &param);

		switch (type)
		{
		case 0:
			if (field_store_amount)
				*(word *)((byte *)base + offset) |= (word)(1 << param.i);
			else
				*(word *)((byte *)base + offset) &= ~(word)(1 << param.i);
			break;
		case 1:
			if (field_store_amount)
				*(dword *)((byte *)base + offset) |= (1 << param.i);
			else
				*(dword *)((byte *)base + offset) &= ~(1 << param.i);
			break;
		case 2:
			*(byte *)((byte *)base + offset) = (field_store_amount != 0);
			break;
		case 3:
			field_store_amount *= real_to_long(1.0f / param.r);
			*(byte *)((byte *)base + offset) = (byte)field_store_amount;
			break;
		case 4:
			field_store_amount *= real_to_long(1.0f / param.r);
			*(word *)((byte *)base + offset) = (word)field_store_amount;
			break;
		case 5:
			field_store_amount *= real_to_long(1.0f / param.r);
			*(long *)((byte *)base + offset) = field_store_amount;
			break;
		case 6:
			*(real *)((byte *)base + offset) = (1.0f / param.r) * (real)field_store_amount;
			break;
		}
	}
}

// Reads the variant's setting with this index as the value that the menus show; 0 without such a setting.
// @retail 0x2374f0
long game_variant_read_menu_option(void *base, long index)
{
	long result = 0;
	field_info_proc proc;

	proc = (index >= 0 && index < 0x70) ? g_game_variant_fields_table[index] : 0;
	if (proc && base)
	{
		long type;
		long offset;
		field_param param;

		proc(&type, &offset, &param);
		switch (type)
		{
		case 0:
			result = (*(short *)((byte *)base + offset) & (1 << param.i)) != 0;
			break;
		case 1:
			result = (*(long *)((byte *)base + offset) & (1 << param.i)) != 0;
			break;
		case 2:
			result = (bool)*(byte *)((byte *)base + offset);
			break;
		case 3:
			result = real_to_long((real)*(byte *)((byte *)base + offset) * param.r);
			break;
		case 4:
			result = real_to_long((real)*(short *)((byte *)base + offset) * param.r);
			break;
		case 5:
			result = real_to_long((real)*(long *)((byte *)base + offset) * param.r);
			break;
		case 6:
			result = real_to_long(*(real *)((byte *)base + offset) * param.r);
			break;
		}
	}
	return result;
}
