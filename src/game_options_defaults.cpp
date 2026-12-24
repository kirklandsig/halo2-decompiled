// @flags /O2 /Gr
/* The options of a game: their default values, and putting them into effect when a map begins. */

#include "base_definitions.h"
#include "globals.h"
#include "game_variant_validation.h"
#include <string.h>

/* The options of a game, 0x1118 bytes. state is 1 for a campaign, 2 for a multiplayer game and 3 for the main
   menu. challenge_level is the difficulty. */
struct s_game_options
{
	long state;
	byte simulation_mode;
	byte network_session_kind;
	short ticks_per_second;
	byte random_id[8];
	dword initial_random_state;
	long campaign_id;
	long map_id;
	byte unknown1c[0x124 - 0x1c];
	bool unknown124;
	byte unknown125[0x128 - 0x125];
	byte unknown128;
	byte unknown129;
	short challenge_level;
	byte unknown12c[0x134 - 0x12c];
	s_game_variant variant;
	byte unknown_end[0x1118 - 0x134 - sizeof(s_game_variant)];
};

/* the game globals (g_current_game_options), which hold the options from offset 8 on */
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

bool game_variant_validate_or_reset(s_game_variant *variant);
void transport_get_random_bytes(long count, byte *buffer);

/* the default of unknown128; nothing sets it, so it is always 0 */
byte g_510c49;

extern short g_video_refresh_rate;

#define GAME_GLOBALS ((s_game_globals_options_view *)g_current_game_options)

// Puts the options into effect: copies them into the game globals, corrects the variant of a multiplayer
// game, seeds the random numbers that must be the same on every machine, and clears what the last game left
// behind. The pointer to the parameter matches the original's code.
// @retail 0x137dd0
void game_options_apply(s_game_options const *options)
{
	s_game_options const *const *options_reference = &options;

	GAME_GLOBALS->options = **options_reference;
	GAME_GLOBALS->options.unknown124 = false;
	if (GAME_GLOBALS->options.state == 2 || g_current_game_options->engine_index)
	{
		game_variant_validate_or_reset(&GAME_GLOBALS->options.variant);
	}
	g_random_seeds->deterministic_seed = GAME_GLOBALS->options.initial_random_state;
	GAME_GLOBALS->is_revert_pending = false;
	GAME_GLOBALS->has_finish_countdown_started = false;
	GAME_GLOBALS->focus_type = 0;
	GAME_GLOBALS->active_ragdoll_count = 0;
}

// Fills in the options of a campaign game at difficulty 1, without a network session and with no campaign
// or map chosen yet. The game ticks at half the refresh rate of the display: 30 times a second at 60 Hz and
// 25 at 50 Hz. The random seed is the same number each time, but the random id is new.
// @retail 0x138110
void game_options_set_defaults(s_game_options *options)
{
	long ticks;

	memset(options, 0, sizeof(*options));
	options->state = 1;
	options->unknown128 = g_510c49;
	options->simulation_mode = 1;
	options->network_session_kind = 0;
	/* Read through a const pointer to match the original's code. */
	ticks = *(short const *)&g_video_refresh_rate;
	if (ticks <= 0)
		ticks = 60;
	options->challenge_level = 1;
	options->ticks_per_second = (short)(ticks / 2);
	options->campaign_id = NONE;
	options->map_id = NONE;
	transport_get_random_bytes(sizeof(options->random_id), options->random_id);
	options->initial_random_state = 0x78a8;
}
