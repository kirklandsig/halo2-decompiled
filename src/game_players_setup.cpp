// @flags /O2 /Gr
/* Setting up the machines and players of a game from its options when a map starts. */

#include "base_definitions.h"
#include "layout_checks.h"
#include "globals.h"
#include "game_option_records.h"
#include "game_players_setup.h"
#include "player_lifecycle.h"
#include "game_options_players.h"
#include "player_creation.h"
#include "simulation_session_tracking.h"
#include "player_hints.h"
#include "game_state_module_callbacks.h"

/* the options that the game in progress keeps */
#define CURRENT_OPTIONS ((s_game_options *)&g_current_game->game_mode)

// Sets the machines and creates the players from the game's options, and loads hint progress from local profiles.
// A map restart keeps the players and skips all this. The simulation watcher, which follows the players of the
// network session, gets a new player list only if the simulation is initialized and is not loading a saved state.
// @retail 0x137e40
void game_add_players_from_options(void)
{
	if (g_main_map_restart_in_progress)
		return;
	s_game_options *options = CURRENT_OPTIONS;
	players_set_machines(options->machine_mask, options->machines);
	if (options->local_machine_valid)
		players_set_local_machine(&options->local_machine);
	else
		players_set_local_machine(0);

	// A player who left still has an active record to reserve the slot.
	for (long slot = 0; slot < k_variant_player_limit; slot++)
	{
		if (options->players[slot].active)
			player_create(slot, &options->players[slot]);
	}

	if (g_simulation_initialized && !g_simulation_loading_game_state)
		simulation_watcher_rebuild_players((s_simulation_world_owner *)g_simulation_session_tracker);
	player_hint_state_load_profiles();
}
