// @flags /O2 /Gr
/* The options of a game: their default values, and putting them into effect when a map begins. */

#include "base_definitions.h"
#include "globals.h"
#include "game_variant_validation.h"
#include "game_option_records.h"
#include "game_options_defaults.h"
#include "transport_random.h"
#include "main_frame_timing.h"
#include "game_loop.h"
#include <string.h>

enum
{
	k_refreshes_per_game_tick = 2,
	k_initial_random_seed = 0x78a8,
	k_game_without_network_session = 0
};

// The script flag defaults to zero. Nothing writes this byte.
byte g_default_script_flag_570;

/* the options that the game in progress keeps */
#define CURRENT_OPTIONS ((s_game_options *)&g_current_game->game_mode)

// Copies the options, seeds the random numbers shared by all machines and resets flags and counters.
// Check the variant after the copy, since engine_index belongs to the incoming options.
// Multiplayer games always get this check. Other games get it when engine_index is nonzero.
// The pointer to the parameter matches the original's code.
// @retail 0x137dd0
void game_options_apply(s_game_options const *options)
{
	s_game_options const *const *options_reference = &options;

	*CURRENT_OPTIONS = **options_reference;
	CURRENT_OPTIONS->unused_option_flag = false;
	if (CURRENT_OPTIONS->game_mode == _game_mode_multiplayer || g_current_game->engine_index)
	{
		game_variant_validate_or_reset((s_game_variant *)CURRENT_OPTIONS->multiplayer_rules);
	}
	g_random_seeds->deterministic_seed = CURRENT_OPTIONS->initial_random_state;
	g_current_game->is_reverting = false;
	g_current_game->finish_countdown_started = false;
	g_current_game->focus_type = _game_focus_none;
	g_current_game->active_ragdoll_count = 0;
}

// Fills in the options of a campaign game at normal difficulty, without a network session and with no campaign
// or map chosen yet. The tick rate is half the display refresh rate (30 at 60 Hz, 25 at 50 Hz).
// A nonpositive refresh rate defaults to 60 Hz. The random seed stays fixed, but the id of the game is new.
// @retail 0x138110
void game_options_set_defaults(s_game_options *options)
{
	long refresh_rate;

	memset(options, 0, sizeof(*options));
	options->game_mode = _game_mode_campaign_level;
	options->script_flag_570 = g_default_script_flag_570;
	options->simulation_mode = _simulation_local;
	options->network_session_type_plus_one = k_game_without_network_session;
	/* Read through a const pointer to match the original's code. */
	refresh_rate = *(short const *)&g_video_refresh_rate;
	if (refresh_rate <= 0)
		refresh_rate = k_default_video_refresh_rate;
	options->selected_difficulty = _game_difficulty_normal;
	options->ticks_per_second = (short)(refresh_rate / k_refreshes_per_game_tick);
	options->campaign_id = NONE;
	options->map_id = NONE;
	transport_get_random_bytes(sizeof(options->game_id), options->game_id);
	options->initial_random_state = k_initial_random_seed;
}
