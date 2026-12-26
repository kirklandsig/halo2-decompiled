// @flags /O2 /Gr

#include "base_definitions.h"
#include "globals.h"
#include "game_variant_validation.h"
#include "game_options_defaults.h"
#include "transport_random.h"
#include "main_frame_timing.h"
#include "game_loop.h"
#include <string.h>

enum
{
	k_fallback_refresh_rate_hz = 60,
	k_refreshes_per_game_tick = 2,
	k_initial_random_seed = 0x78a8,
	k_game_without_network_session = 0
};

struct s_game_options
{
	long game_type;
	byte simulation_mode;
	byte network_session_kind;  // A session stores its e_network_session_type plus one here.
	short ticks_per_second;
	byte random_id[8];
	dword initial_random_state;
	long campaign_id;
	long map_id;
	byte unknown1c[0x124 - 0x1c];
	bool unknown124;
	byte unknown125[0x128 - 0x125];
	byte script_flag_570;  // Script command 570 reads this as g_current_game->flag130.
	byte unknown129;
	short difficulty;
	byte unknown12c[0x134 - 0x12c];
	s_game_variant variant;
	byte unknown_end[0x1118 - 0x134 - sizeof(s_game_variant)];
};

CHECK_SIZE(s_game_options, 0x1118);
CHECK_OFFSET(s_game_options, difficulty, 0x12a);
CHECK_OFFSET(s_game_options, script_flag_570, 0x128);

// The options are copied into the running game in one block.
struct s_game_globals_options_view
{
	byte unknown00[8];
	s_game_options options;
	byte unknown1120;
	bool is_revert_pending;
	byte unknown1122[0x1128 - 0x1122];
	bool has_finish_countdown_started;
	byte unknown1129[0x1130 - 0x1129];
	long active_ragdoll_count;
	byte unknown1134[0x11fa - 0x1134];
	short focus_type;
};
CHECK_OFFSET(s_game_globals_options_view, options.script_flag_570, 0x130);

// The script flag defaults to zero. Nothing writes this byte.
byte g_510c49;

#define GAME_GLOBALS ((s_game_globals_options_view *)g_current_game)

// Copies the options, seeds the random numbers shared by all machines and resets flags and counters.
// Checks the variant for multiplayer games and whenever engine_index is nonzero.
// The pointer to the parameter matches the original's code.
// @retail 0x137dd0
void game_options_apply(s_game_options const *options)
{
	s_game_options const *const *options_reference = &options;

	GAME_GLOBALS->options = **options_reference;
	GAME_GLOBALS->options.unknown124 = false;
	if (GAME_GLOBALS->options.game_type == _game_state_multiplayer || g_current_game->engine_index)
	{
		game_variant_validate_or_reset(&GAME_GLOBALS->options.variant);
	}
	g_random_seeds->deterministic_seed = GAME_GLOBALS->options.initial_random_state;
	GAME_GLOBALS->is_revert_pending = false;
	GAME_GLOBALS->has_finish_countdown_started = false;
	GAME_GLOBALS->focus_type = _game_focus_none;
	GAME_GLOBALS->active_ragdoll_count = 0;
}

// Fills in the options of a campaign game at normal difficulty, without a network session and with no campaign
// or map chosen yet. The tick rate is half the display refresh rate (30 at 60 Hz, 25 at 50 Hz).
// A nonpositive refresh rate defaults to 60 Hz. The random seed stays fixed, but the random id is new.
// @retail 0x138110
void game_options_set_defaults(s_game_options *options)
{
	long refresh_rate;

	memset(options, 0, sizeof(*options));
	options->game_type = _game_state_campaign;
	options->script_flag_570 = g_510c49;
	options->simulation_mode = _simulation_local;
	options->network_session_kind = k_game_without_network_session;
	/* Read through a const pointer to match the original's code. */
	refresh_rate = *(short const *)&g_video_refresh_rate;
	if (refresh_rate <= 0)
		refresh_rate = k_fallback_refresh_rate_hz;
	options->difficulty = _game_difficulty_normal;
	options->ticks_per_second = (short)(refresh_rate / k_refreshes_per_game_tick);
	options->campaign_id = NONE;
	options->map_id = NONE;
	transport_get_random_bytes(sizeof(options->random_id), options->random_id);
	options->initial_random_state = k_initial_random_seed;
}
