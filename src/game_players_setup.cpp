// @flags /O2 /Gr
/* Setting up the machines and players of a game from its options when a map starts. */

#include "base_definitions.h"
#include "layout_checks.h"
#include "globals.h"
#include "game_players_setup.h"
#include "player_lifecycle.h"
#include "game_options_players.h"
#include "player_creation.h"
#include "simulation_session_tracking.h"
#include "player_hints.h"
#include "game_state_module_callbacks.h"

// The game options start at game_type in the running game.
struct s_game_globals_players_view
{
	byte unknown00[offsetof(s_current_game, game_type)];
	s_player_settings_snapshot options;
};

CHECK_OFFSET(s_game_globals_players_view, options.players, offsetof(s_current_game, players));

#define GAME_GLOBALS ((s_game_globals_players_view *)g_current_game)

// A map restart keeps the players and skips setup. Otherwise this sets the machines, creates the players
// and loads hint progress from local profiles. It rebuilds the watcher's player list after creation only
// if the simulation is initialized and is not loading a saved state.
// @retail 0x137e40
void game_add_from_options(void)
{
	if (g_main_map_restart_in_progress)
		return;
	s_player_settings_snapshot *options = &GAME_GLOBALS->options;
	players_set_machines(options->machine_valid_mask, options->machines);
	if (options->has_local_machine)
		players_set_local_machine(&options->local_machine);
	else
		players_set_local_machine(0);

	// A player who left still has an active record to reserve the slot.
	for (long slot = 0; slot < k_variant_player_limit; slot++)
	{
		if (options->players[slot].active)
			player_create(slot, (s_player_creation_record const *)&options->players[slot]);
	}

	if (g_simulation_initialized && !g_simulation_loading_game_state)
		simulation_watcher_rebuild_players((s_simulation_world_owner *)g_simulation_session_tracker);
	player_hint_state_load_profiles();
}
