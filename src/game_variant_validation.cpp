// @flags /O2 /Gr
/* Supplies game variant defaults and checks variants from saved files and network sessions.
   On failure, game_variant_validate_or_reset replaces the whole variant with Slayer defaults.
   game_variant_is_valid checks a copy and leaves the caller's variant intact. */

#include "saved_game_variant_types.h"
#include "base_definitions.h"
#include <string.h>
#include "game_variant_validation.h"
#include "value_limits.h"

enum
{
	// Round limits are choices. Values 0 through 3 count rounds played and 4 through 6 count wins.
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
	k_variant_max_pickup_palette = 0x13,
	k_variant_max_starting_weapon = 0x14,
	k_variant_max_speed = 2,
	k_variant_max_carrier_damage = 1,
	k_variant_max_marker_mode = 3,
	k_variant_max_objective_mode = 2,
	k_variant_max_balls = 3,
	k_variant_max_territories = 8
};

// Fills and returns the variant with the defaults for the selected game type.
// The original calls this wrapper out of line but inlines variant_defaults_initialize inside it.
__declspec(noinline) s_game_variant *__stdcall game_variant_initialize_defaults(s_game_variant *variant, long defaults_index);

// Fills a variant with the default name, engine and settings for the selected game type.
// @retail 0x19d220
s_game_variant *__stdcall game_variant_initialize_defaults(s_game_variant *variant, long defaults_index)
{
	return variant_defaults_initialize(variant, defaults_index);
}

/* These clamp a setting into its range in place. */
static inline void pin_value(long *value, long lower, long upper)
{
	*value = PIN(*value, lower, upper);
}

static inline void pin_value(short *value, long lower, long upper)
{
	*value = PIN(*value, lower, upper);
}

static inline void pin_value(char *value, long lower, long upper)
{
	*value = PIN(*value, lower, upper);
}

// Clears unsupported flags and clamps the shared Capture the Flag and Assault settings in place.
// Only Assault checks the bomb timers, separately in game_variant_validate_or_reset.
static __forceinline void flag_settings_verify(s_game_variant_flag_settings *settings)
{
	settings->flags &= k_variant_flag_mode_mask;
	pin_value(&settings->reset_time, 0, k_variant_max_seconds);
	pin_value(&settings->carrier_speed, 0, k_variant_max_speed);
	pin_value(&settings->carrier_damage, 0, k_variant_max_carrier_damage);
	pin_value(&settings->marker_mode, 0, k_variant_max_marker_mode);
	pin_value(&settings->objective_mode, 0, k_variant_max_objective_mode);
}

/* Clears unsupported flags and clamps the shared field to the range for this game type.
   The field holds seconds between hill moves in King of the Hill and a speed setting in Juggernaut. */
static __forceinline void king_settings_verify(s_game_variant_king_settings *settings, dword flags_mask, long maximum)
{
	settings->flags &= flags_mask;
	pin_value(&settings->mode_parameter, 0, maximum);
}

/* Returns true if the variant passes every check without changing a byte.
   Checks the name terminator, engine, flags and setting ranges. Capture the Flag and Assault
   require teams. Juggernaut forbids them. If any check changes even one byte, the function
   replaces the whole variant with Slayer defaults and returns false. */
// @retail 0x19d650
bool game_variant_validate_or_reset(s_game_variant *variant)
{
	bool valid = true;
	s_game_variant original = *variant;

	// Check the saved header and rules before interpreting the mode-specific fields.
	variant->flags &= k_variant_header_flag_mask;
	variant->name[k_variant_name_limit] = 0;
	variant->rule_flags &= k_variant_rule_mask;
	variant->round_limit = PIN(variant->round_limit, 0, k_variant_max_round_limit);
	pin_value(&variant->score_limit, 0, k_variant_max_score);
	pin_value(&variant->round_time_limit, 0, k_variant_max_seconds);
	pin_value(&variant->menu_setting_0e, 0, k_variant_setting_0e_limit);
	pin_value(&variant->menu_setting_0f, 0, k_variant_setting_0f_limit);
	pin_value(&variant->living_player_limit, 0, k_variant_player_limit);
	pin_value(&variant->starting_lives, 0, k_variant_max_lives);
	pin_value(&variant->respawn_time, 0, k_variant_max_seconds);
	pin_value(&variant->suicide_penalty_time, 0, k_variant_max_seconds);
	pin_value(&variant->shield_mode, 0, k_variant_max_shield_mode);
	pin_value(&variant->team_scoring, 0, k_variant_max_team_scoring);
	pin_value(&variant->team_respawn_mode, 0, k_variant_max_team_respawn_mode);
	pin_value(&variant->betrayal_penalty_time, 0, k_variant_max_seconds);
	variant->reserved_zero = 0;
	variant->team_limit = PIN(variant->team_limit, 0, k_variant_team_limit);

	// Vehicle placement slots offer different numbers of replacements.
	pin_value(&variant->vehicle_respawn_rate, 0, k_variant_max_respawn_rate);
	pin_value(&variant->first_vehicle_choice, 0, k_variant_max_vehicle_choice_1_2);
	pin_value(&variant->second_vehicle_choice, 0, k_variant_max_vehicle_choice_1_2);
	pin_value(&variant->third_vehicle_choice, 0, k_variant_max_vehicle_choice_3_5);
	pin_value(&variant->fourth_vehicle_choice, 0, k_variant_max_vehicle_choice_3_5);
	pin_value(&variant->fifth_vehicle_choice, 0, k_variant_max_vehicle_choice_3_5);
	pin_value(&variant->sixth_vehicle_choice, 0, k_variant_max_vehicle_choice_6_7);
	pin_value(&variant->seventh_vehicle_choice, 0, k_variant_max_vehicle_choice_6_7);
	pin_value(&variant->map_pickup_palette, 0, k_variant_max_pickup_palette);
	pin_value(&variant->weapon_respawn_rate, 0, k_variant_max_respawn_rate);
	pin_value(&variant->primary_starting_weapon, 0, k_variant_max_starting_weapon);
	pin_value(&variant->secondary_starting_weapon, 0, k_variant_max_starting_weapon);

	// Read the union only if the original engine number was in range.
	pin_value(&variant->engine_type, _match_engine_capture_the_flag, _match_engine_assault);
	if (variant->engine_type == original.engine_type)
	{
		switch (variant->engine_type)
		{
		case _match_engine_assault:
			pin_value(&variant->flag.bomb_arming_time, 0, k_variant_max_bomb_seconds);
			pin_value(&variant->flag.bomb_fuse_time, 0, k_variant_max_bomb_seconds);
			// Fall through to check the rules shared with Capture the Flag.
		case _match_engine_capture_the_flag:
			variant->rule_flags |= k_variant_teams_flag;
			flag_settings_verify(&variant->flag);
			break;
		case _match_engine_slayer:
			variant->engine_flags &= k_variant_slayer_mask;
			break;
		case _match_engine_oddball:
			variant->ball.flags &= k_variant_ball_mask;
			pin_value(&variant->ball.ball_count, 0, k_variant_max_balls);
			pin_value(&variant->ball.carrier_damage, 0, k_variant_max_carrier_damage);
			pin_value(&variant->ball.carrier_speed, 0, k_variant_max_speed);
			pin_value(&variant->ball.marker_mode, 0, k_variant_max_marker_mode);
			break;
		case _match_engine_king_of_the_hill:
			king_settings_verify(&variant->king, k_variant_hill_mask, k_variant_max_seconds);
			break;
		case _match_engine_juggernaut:
			variant->rule_flags &= ~k_variant_teams_flag;
			king_settings_verify(&variant->king, k_variant_juggernaut_mask, k_variant_max_speed);
			break;
		case _match_engine_territories:
			pin_value(&variant->territories.territory_count, 1, k_variant_max_territories);
			pin_value(&variant->territories.neutralization_time, 1, k_variant_max_seconds);
			pin_value(&variant->territories.capture_time, 1, k_variant_max_seconds);
			break;
		default:
			/* Types 5 and 6 are invalid. Changing the type makes the comparison below fail. */
			variant->engine_type = _match_engine_invalid;
			break;
		}
	}

	// Reject the whole variant if any setting needed correction.
	if (memcmp(&original, variant, sizeof(original)) != 0)
	{
		variant_defaults_initialize(variant, _variant_defaults_slayer);
		valid = false;
	}
	return valid;
}

/* Returns true if the variant passes validation without any correction.
   Checks a copy so that a failed check leaves the caller's variant intact. */
// @retail 0x19d620
bool game_variant_is_valid(s_game_variant *variant)
{
	s_game_variant copy = *variant;

	return game_variant_validate_or_reset(&copy);
}
