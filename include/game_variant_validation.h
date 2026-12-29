/* The rules saved with a multiplayer game variant, the defaults for each game type and the checks
   applied to saved and network games. s_game_variant holds the rules for one game.
   variant_defaults_initialize fills it with the defaults for the chosen game type. */

#ifndef GAME_VARIANT_VALIDATION_H
#define GAME_VARIANT_VALIDATION_H

#include "string_handles.h"
#include "saved_game_variant_types.h"
#include "localized_string_tables.h"
#include "tag_links.h"

#include "base_definitions.h"
#include <stddef.h>
#include <string.h>
#include <wchar.h>
#include "globals.h"
#include "multiplayer_globals.h"

/* k_variant_header_flag_mask applies to s_game_variant::flags. k_variant_rule_mask and
   k_variant_teams_flag apply to rule_flags. The remaining masks apply to engine_flags.
   Capture the Flag and Assault share k_variant_flag_mode_mask. */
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
	k_variant_setting_0f_limit = 16,
	k_variant_max_seconds = 0x7fff,
	k_variant_max_bomb_seconds = 15
};

/* The highest valid values of the other settings. The network codec sends most of them in as few bits as these
   values need. */
enum
{
	/* Round limits are choices. Values 0 through 3 count rounds played and 4 through 6 count wins. */
	k_variant_max_round_limit = 6,
	k_variant_max_score = 0x7fff,
	k_variant_max_lives = 0x7fff,
	k_variant_max_shield_mode = 2,
	k_variant_max_team_scoring = 2,
	k_variant_max_team_respawn_mode = 2,
	k_variant_max_respawn_rate = 3,
	k_variant_max_vehicle_choice_1_2 = 7,
	k_variant_max_vehicle_choice_3_5 = 4,
	k_variant_max_vehicle_choice_6_7 = 6,
	k_variant_max_pickup_palette = 19,     /* k_random_weapon_set */
	k_variant_max_starting_weapon = 20,    /* _starting_weapon_for_slot_17 (saved_game_variant_types.h) */
	k_variant_max_speed = 2,
	k_variant_max_carrier_damage = 1,
	k_variant_max_marker_mode = 3,
	k_variant_max_objective_mode = 2,
	k_variant_max_balls = 3,
	k_variant_max_territories = 8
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
	_variant_camouflage_pickup_bit = 9,
	_variant_grenade_pickups_bit = 10,
	_variant_starting_grenades_bit = 11,
	_variant_damage_boost_bit = 12,
	_variant_damage_resistance_bit = 13,
	_variant_respawn_balance_bit = 14
};

/* s_game_variant::engine_flags. The game types use the same bits for rules of their own. The names are those of capture
   the flag and assault, or the first type that has the bit. The functions of game_variant_fields.cpp tell what each
   bit does in each game type. */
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

/* The default rules clear camouflage, optional teams, team switching, the damage modifiers
   and respawn balancing. They enable the sensor, map reset, tiebreaker, friendly fire,
   pickups and starting grenades. The team bit depends on the game type. */
#define k_variant_default_keep_mask 0xffff8f9b

enum
{
	k_variant_default_rules = 0xf9a,

	/* score_limit of s_game_variant, the score that wins a round */
	k_variant_default_slayer_score = 25,
	k_variant_default_juggernaut_score = 15,
	k_variant_default_hill_score = 120,
	k_variant_default_ball_score = 120,
	k_variant_default_territories_score = 300,
	k_variant_default_ctf_score = 3,
	k_variant_default_assault_score = 3,

	k_variant_default_juggernaut_speed = 2,
	k_variant_default_ball_count = 1,
	k_variant_default_territory_count = 3,

	/* choices for round_limit */
	_variant_single_round = 0,
	_play_two_rounds = 1,
	_play_four_rounds = 2,
	_play_six_rounds = 3,
	_first_to_two_rounds = 4,
	_first_to_three_rounds = 5,
	_first_to_four_rounds = 6,

	/* starting_lives, shield_mode, team_scoring, team_respawn_mode and the respawn rates */
	_variant_unlimited_lives = 0,
	_variant_normal_shields = 0,
	_variant_no_shields = 1,
	_variant_triple_shields = 2,
	_variant_add_team_points = 0,
	_team_score_lowest = 1,
	_team_score_highest = 2,
	_variant_respawn_with_teammate = 0,
	_variant_respawn_in_waves = 1,
	_variant_individual_respawn = 2,
	_variant_normal_respawn_rate = 0,

	/* vehicles, map weapons and starting weapons as the map has them */
	_variant_map_vehicle = 0,
	_variant_map_pickups = 0,
	_variant_map_weapon = 0,

	/* the settings of a flag, bomb or ball: carrier_damage, carrier_speed, objective_mode and marker_mode */
	_variant_carrier_extra_damage = 0,
	_variant_carrier_speed_75_percent = 0,
	_variant_team_objectives = 0,
	_variant_one_team_objective = 1,
	_variant_neutral_objective = 2,
	k_variant_default_ball_marker = 0,     /* Loose balls and enemy carriers. */
	k_variant_default_assault_marker = 1,  /* Enemy bomb dropped away from home. */
	k_variant_default_ctf_marker = 0,      /* Own flag dropped away from home. */

	k_variant_default_round_seconds = 480,
	k_variant_default_team_respawn_seconds = 10,
	k_variant_default_respawn_seconds = 5,
	k_variant_default_betrayal_seconds = 10,
	k_variant_default_hill_seconds = 60,
	k_variant_default_arm_seconds = 5,
	k_variant_default_fuse_seconds = 3,
	k_variant_default_reset_seconds = 30,
	k_variant_default_capture_seconds = 5,
	k_variant_default_neutralization_seconds = 5,

	/* The engine_flags that the defaults of each game type turn off and on. Slayer and Juggernaut give the bits
	   meanings of their own, so their masks stand as numbers. */
	k_slayer_default_off = 5,         /* Bonus points and the death penalty. */
	k_slayer_default_on = 2,          /* The suicide penalty. */
	k_juggernaut_default_off = 0x24,  /* Camouflage and unlimited ammunition. */
	k_juggernaut_default_on = 0x1b,   /* Motion sensor, extra shields, bystander kill penalty and extra damage. */
	k_assault_default_off = (1 << _variant_touch_return_bit) | (1 << _variant_home_flag_bit) |
		(1 << _variant_carrier_vehicle_bit) | (1 << _variant_carrier_resistance_bit) |
		(1 << _variant_carrier_camouflage_bit),
	k_assault_default_on = (1 << _variant_objective_overtime_bit) | (1 << _variant_retained_charge_bit),
	k_ctf_default_off = k_assault_default_off | (1 << _variant_retained_charge_bit),
	k_ctf_default_on = 1 << _variant_objective_overtime_bit
};

/* The weapon sets are the choices for map_pickup_palette. game_engine_apply_weapon_set replaces or removes
   weapons on the map only if they appear in the multiplayer globals list. _variant_map_pickups (0) keeps
   every weapon. The comments identify the weapons each set leaves by their slots in that list
   (_listed_weapon_* in multiplayer_starting_weapons.h). */
enum e_weapon_set_choice
{
	_weapon_set_none = 1,
	_weapon_set_rockets = 2,
	_weapon_set_shotguns = 3,
	_weapon_set_swords = 4,
	_weapon_set_brute = 5,                       /* slot 12 */
	_weapon_set_slots_0_2_to_7_and_9 = 6,        /* includes the pistol, shotgun and needler */
	_weapon_set_slots_1_and_10_to_17 = 7,        /* includes the rifle, brute weapon and sword */
	_weapon_set_rockets_brute_and_slot_15 = 8,   /* slots 5, 12 and 15, and 17 where the map has it */
	_weapon_set_pistol_group = 9,                /* slots 0, 1 and 6 to 9 */
	_weapon_set_without_pistol_group = 10,       /* the other twelve */
	_weapon_set_rifles = 11,                     /* slots 3 and 10, and 4, 13, 16 and 17 where the map has them */
	_weapon_set_sniper_and_slot_13 = 12,         /* slots 4 and 13 */
	_weapon_set_replace_sniper_and_slot_13 = 13, /* all but slots 4 and 13 */
	_weapon_set_pistol_pair = 14,                /* slots 0 and 6 */
	_weapon_set_plasma_pistol_and_slots_7_8 = 15,
	_weapon_set_slots_0_to_5 = 16,
	_weapon_set_slots_6_to_15 = 17,
	_weapon_set_first_sixteen_to_slot_16 = 18,   /* slot 16, and 17 where the map has it */
	k_random_weapon_set = 19                     /* one of 2 to 18, the same throughout a game */
};

/* Capture the Flag and Assault share these settings. Times are in seconds.
   For the team's own flag, marker modes 0, 1 and 2 mean dropped, always and away from home.
   For an enemy bomb, they mean always, dropped and armed. Mode 3 hides these markers.
   Both games default to the dropped item rule. */
struct s_game_variant_flag_settings
{
	dword flags;                /* 8 bits (e_variant_engine_bit) */
	long reset_time;            /* 0..0x7fff */
	long carrier_speed;         /* 0..2 for 75%, 100% and 125% of normal speed */
	long carrier_damage;        /* 0..1, where 0 gives the carrier extra damage */
	long marker_mode;           /* 0..3 */
	long objective_mode;        /* 0 for one item per team, 1 for a single defending team, 2 for one neutral item */
	short bomb_arming_time;     /* 0..15 (assault) */
	short bomb_fuse_time;       /* 0..15 (assault) */
};

/* The settings of Oddball. It defaults to marker mode 0, which marks loose balls and enemy carriers.
   Mode 1 marks only loose balls. Modes 2 and 3 suppress these ball markers. */
struct s_game_variant_ball_settings
{
	dword flags;                /* 3 bits */
	short ball_count;           /* 0..3 */
	short carrier_damage;       /* 0..1, where 0 gives the carrier extra damage */
	short carrier_speed;        /* 0..2 for 75%, 100% and 125% of normal speed */
	short marker_mode;          /* 0..3 */
};

/* King of the Hill and Juggernaut share these settings. mode_parameter is the number of seconds between moves
   of the hill (0..0x7fff), or the speed of the juggernaut (0..2 for 75%, 100% and 150% of normal speed). */
struct s_game_variant_king_settings
{
	dword flags;                /* 5 bits (king), 7 bits (juggernaut) */
	short mode_parameter;
};

/* The settings of Territories: how many there are, and the seconds that it takes to neutralize one held by an
   enemy and to capture it. */
struct s_game_variant_territories_settings
{
	short territory_count;      /* 1..8 */
	short neutralization_time;  /* 1..0x7fff */
	short capture_time;         /* 1..0x7fff */
};

/* Saved files and network sessions keep the same variant. Common rules precede the settings for
   the selected engine. The vehicle and weapon choices use zero for the map's own equipment. */
struct s_game_variant
{
	word flags;  /* only bit 0 can be set. New variants clear it. What it marks is unknown. */
	byte unknown02;
	char preset_text_index;  /* NONE for no preset description */
	wchar_t name[k_variant_name_capacity];
	long engine_type;  /* e_match_engine */
	union
	{
		dword rule_flags;  /* e_variant_rule_bit */
		struct
		{
			dword teams_enabled : 1;
			dword motion_sensor_enabled : 1;
			dword camouflage_enabled : 1;
			dword map_reset_enabled : 1;
			dword tiebreaker_enabled : 1;
			dword allows_no_team : 1;
			dword allows_team_switching : 1;
			dword remaining_rule_flags : 25;  /* bits 7 through 31, starting with friendly fire */
		};
	};
	long round_limit;  /* 0..3 play 1, 2, 4 or 6 rounds. 4..6 end at 2, 3 or 4 wins. */
	long score_limit;  /* 0 disables the score target */
	long round_time_limit;  /* seconds, 0 for an untimed round */
	/* Menu index 0x0e, default 0. Its effect on play is unknown.
	   The network can encode 0..3, but validation accepts only 0..2. */
	long menu_setting_0e;
	byte unknown5c[0x74 - 0x5c];
	long menu_setting_0f;  /* menu index 0x0f, 0 through 16, default 16. Its effect on play is unknown. */
	long living_player_limit;  /* per side, 0 disables the limit */
	long starting_lives;  /* per round, 0 for unlimited lives */
	long respawn_time;  /* seconds */
	long suicide_penalty_time;  /* extra seconds before respawn */
	long shield_mode;  /* normal, none or triple */
	byte unknown8c[0xa4 - 0x8c];
	long team_scoring;  /* 0 adds points. 1 and 2 raise the score to the lowest or highest player score. */
	long team_respawn_mode;  /* with a teammate, in waves or individually */
	long betrayal_penalty_time;  /* extra seconds before respawn */
	long reserved_zero;  /* validation rejects any nonzero value */
	long team_limit;  /* Limits how many teams the game fills in, from 1 to 8. Zero allows eight. Teams players choose stay in play. */
	byte unknownb8[0xcc - 0xb8];
	/* Both vehicle and weapon respawn rates use 0 for normal, 1 for never, 2 for half the
	   usual delay and 3 for twice the delay.
	   The map assigns each vehicle placement a kind from 1 through 7. That number selects
	   which of the seven vehicle choices applies to the placement. The highest value of a choice means
	   no vehicle. It is 7 for kinds 1 and 2, 4 for kinds 3 to 5 and 6 for kinds 6 and 7. */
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
	/* Both starting weapons are an e_starting_weapon_setting, or _variant_map_weapon. */
	char primary_starting_weapon;
	char secondary_starting_weapon;
	byte unknownd8[k_game_variant_engine_settings_offset - 0xd8];
	union
	{
		dword engine_flags;
		s_game_variant_flag_settings flag;
		s_game_variant_ball_settings ball;
		s_game_variant_king_settings king;
		s_game_variant_territories_settings territories;
		byte engine_settings[k_game_variant_size - k_game_variant_engine_settings_offset];
	};
};

CHECK_SIZE(s_game_variant, k_game_variant_size);
CHECK_OFFSET(s_game_variant, engine_type, k_game_variant_engine_offset);
CHECK_OFFSET(s_game_variant, rule_flags, k_game_variant_rule_flags_offset);
CHECK_OFFSET(s_game_variant, engine_settings, k_game_variant_engine_settings_offset);
CHECK_OFFSET(s_game_variant, ball.ball_count, k_game_variant_mode_parameter_offset);
CHECK_OFFSET(s_game_variant, territories.capture_time, k_game_variant_mode_parameter_offset);
CHECK_OFFSET(s_game_variant, king.mode_parameter, k_game_variant_mode_parameter_offset);

/* Fills and returns variant using an e_variant_defaults index, including the localized default name.
   To match the original code, callers use this wrapper for an out-of-line call and
   variant_defaults_initialize below for inline expansion. */
s_game_variant *__stdcall game_variant_initialize_defaults(s_game_variant *variant, long defaults_index);

/* Returns true if the variant passes validation without any correction.
   Checks a copy and leaves the supplied variant unchanged. */
bool game_variant_is_valid(s_game_variant *variant);

/* Fills and returns variant with the default rules and name selected by an e_variant_defaults index.
   Defaults, saved files and engines each number game types differently. */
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
	if (g_globals_tag && g_globals_tag->multiplayer_globals_tag_index != NONE)
	{
		s_multiplayer_globals_element *elements =
			((s_multiplayer_globals *)g_tag_instances[g_globals_tag->multiplayer_globals_tag_index & k_tag_index_mask].bytes)->universal;

		if (elements->string_list_tag_index != NONE)
		{
			localized_text_copy(elements->string_list_tag_index, string_handle, name);
		}
	}
	wcsncpy(result.name, name, k_variant_name_limit);
	result.name[k_variant_name_limit] = 0;
	result.engine_type = engine;
	result.preset_text_index = NONE;

	// The last three defaults use teams. Other modes start with individual scoring.
	bool teams_by_default = defaults_index >= _variant_defaults_capture_the_flag &&
		defaults_index <= _variant_defaults_territories;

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
	result.menu_setting_0e = 0;
	result.menu_setting_0f = k_variant_setting_0f_limit;
	result.living_player_limit = k_variant_player_limit;
	result.starting_lives = _variant_unlimited_lives;
	result.respawn_time =
		defaults_index >= _variant_defaults_capture_the_flag &&
		defaults_index <= _variant_defaults_territories ?
			k_variant_default_team_respawn_seconds : k_variant_default_respawn_seconds;
	result.suicide_penalty_time =
		defaults_index >= _variant_defaults_capture_the_flag &&
		defaults_index <= _variant_defaults_territories ?
			k_variant_default_team_respawn_seconds : k_variant_default_respawn_seconds;
	result.shield_mode = _variant_normal_shields;
	result.team_scoring = _variant_add_team_points;
	result.team_respawn_mode = _variant_individual_respawn;
	result.betrayal_penalty_time = k_variant_default_betrayal_seconds;
	result.reserved_zero = 0;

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

/* Returns true if the variant passes every check without changing a byte.
   Checks the name terminator, engine, flags and setting ranges. Capture the Flag and Assault require
   teams and Juggernaut forbids them. If any byte needs correction, restores Slayer defaults and returns false. */
bool __fastcall game_variant_validate_or_reset(s_game_variant *variant);

#endif
