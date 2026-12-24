// @flags /O2 /Gr
/* GAME_OPTIONS_DEFAULTS.CPP: the game options (0x1118 bytes, kept at +8 of the
   game globals g_current_game_options): their defaults and starting a game with them */

#include "base_definitions.h"
#include "globals.h"
#include "game_variant_validation.h"
#include <string.h>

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

/* the game globals as this file sees them */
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

byte g_510c49;
/* main_frame_timing.cpp */
extern short g_video_refresh_rate;

#define GAME_GLOBALS ((s_game_globals_options_view *)g_current_game_options)

// Copies the options into the game globals, corrects the variant, sets the random seed and resets counts.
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

// Fills game options with the defaults of a campaign game: difficulty, tick rate, random id and seed.
// @retail 0x138110
void game_options_set_defaults(s_game_options *options)
{
	long ticks;

	memset(options, 0, sizeof(*options));
	options->state = 1;
	options->unknown128 = g_510c49;
	options->simulation_mode = 1;
	options->network_session_kind = 0;
	/* read through a const pointer: retail reads the tick rate after the stores above */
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
