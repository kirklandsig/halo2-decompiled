// @flags /O2 /Gr
/* Supplies game variant defaults and checks variants from saved files and network sessions.
   A failed check resets the entire variant to Slayer defaults. */

#include "saved_game_variant_types.h"
#include "base_definitions.h"
#include <string.h>
#include <wchar.h>
#include "globals.h"
#include "game_variant_validation.h"

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

__declspec(noinline) s_game_variant *__stdcall game_variant_initialize_defaults(s_game_variant *variant, long type);

// Fills a variant with the default name, engine and settings for the selected game type.
// @retail 0x19d220
s_game_variant *__stdcall game_variant_initialize_defaults(s_game_variant *variant, long type)
{
	return variant_defaults_initialize(variant, type);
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

/* Clamps the settings that capture the flag and assault share; the bomb times are left to the caller. */
static __forceinline void flag_settings_verify(s_game_variant_flag_settings *settings)
{
	settings->flags &= 0xff;
	pin_value(&settings->reset_time, 0, 0x7fff);
	pin_value(&settings->carrier_speed, 0, 2);
	pin_value(&settings->carrier_damage, 0, 1);
	pin_value(&settings->marker_mode, 0, 3);
	pin_value(&settings->objective_mode, 0, 2);
}

/* Clamps the settings of king of the hill or juggernaut, which differ in their flags and their maximum. */
static __forceinline void king_settings_verify(s_game_variant_king_settings *settings, dword flags_mask, long maximum)
{
	settings->flags &= flags_mask;
	pin_value(&settings->mode_parameter, 0, maximum);
}

/* Checks the name terminator, flags and setting ranges. Capture the Flag and Assault require teams,
   and Juggernaut forbids them. If any check changes even one byte, the function replaces the whole
   variant with Slayer defaults and returns false. */
// @retail 0x19d650
bool game_variant_validate_or_reset(s_game_variant *variant)
{
	bool valid = true;
	s_game_variant original = *variant;

	variant->flags &= 1;
	variant->name[0x1f] = 0;
	variant->rule_flags &= 0x7fff;
	variant->round_limit = PIN(variant->round_limit, 0, 6);
	pin_value(&variant->score_limit, 0, 0x7fff);
	pin_value(&variant->round_time_limit, 0, 0x7fff);
	pin_value(&variant->unknown58, 0, 2);
	pin_value(&variant->unknown74, 0, 0x10);
	pin_value(&variant->living_player_limit, 0, 0x10);
	pin_value(&variant->starting_lives, 0, 0x7fff);
	pin_value(&variant->respawn_time, 0, 0x7fff);
	pin_value(&variant->suicide_penalty_time, 0, 0x7fff);
	pin_value(&variant->shield_mode, 0, 2);
	pin_value(&variant->team_scoring, 0, 2);
	pin_value(&variant->team_respawn_mode, 0, 2);
	pin_value(&variant->betrayal_penalty_time, 0, 0x7fff);
	variant->unknownb0 = 0;
	variant->team_limit = PIN(variant->team_limit, 0, 8);
	pin_value(&variant->vehicle_respawn_rate, 0, 3);
	pin_value(&variant->first_vehicle_choice, 0, 7);
	pin_value(&variant->second_vehicle_choice, 0, 7);
	pin_value(&variant->third_vehicle_choice, 0, 4);
	pin_value(&variant->fourth_vehicle_choice, 0, 4);
	pin_value(&variant->fifth_vehicle_choice, 0, 4);
	pin_value(&variant->sixth_vehicle_choice, 0, 6);
	pin_value(&variant->seventh_vehicle_choice, 0, 6);
	pin_value(&variant->map_pickup_palette, 0, 0x13);
	pin_value(&variant->weapon_respawn_rate, 0, 3);
	pin_value(&variant->primary_starting_weapon, 0, 0x14);
	pin_value(&variant->secondary_starting_weapon, 0, 0x14);
	pin_value(&variant->engine_type, _match_engine_capture_the_flag, _match_engine_assault);
	if (variant->engine_type == original.engine_type)
	{
		switch (variant->engine_type)
		{
		case _match_engine_assault:
			pin_value(&variant->flag.bomb_arming_time, 0, 0xf);
			pin_value(&variant->flag.bomb_fuse_time, 0, 0xf);
		case _match_engine_capture_the_flag:
			variant->rule_flags |= 1;
			flag_settings_verify(&variant->flag);
			break;
		case _match_engine_slayer:
			variant->engine_flags &= 7;
			break;
		case _match_engine_oddball:
			variant->ball.flags &= 7;
			pin_value(&variant->ball.ball_count, 0, 3);
			pin_value(&variant->ball.carrier_damage, 0, 1);
			pin_value(&variant->ball.carrier_speed, 0, 2);
			pin_value(&variant->ball.marker_mode, 0, 3);
			break;
		case _match_engine_king_of_the_hill:
			king_settings_verify(&variant->king, 0x1f, 0x7fff);
			break;
		case _match_engine_juggernaut:
			variant->rule_flags &= ~1;
			king_settings_verify(&variant->king, 0x7f, 2);
			break;
		case _match_engine_territories:
			pin_value(&variant->territories.territory_count, 1, 8);
			pin_value(&variant->territories.neutralization_time, 1, 0x7fff);
			pin_value(&variant->territories.capture_time, 1, 0x7fff);
			break;
		default:
			/* Types 5 and 6 are invalid. Changing the type makes the comparison below fail. */
			variant->engine_type = _match_engine_invalid;
			break;
		}
	}
	if (memcmp(&original, variant, sizeof(original)) != 0)
	{
		variant_defaults_initialize(variant, _variant_defaults_slayer);
		valid = false;
	}
	return valid;
}

/* Checks a copy so that a failed check leaves the caller's variant intact. */
// @retail 0x19d620
bool game_variant_is_valid(s_game_variant *variant)
{
	s_game_variant copy = *variant;

	return game_variant_validate_or_reset(&copy);
}
