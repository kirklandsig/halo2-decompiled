// @flags /O2 /Ob1 /arch:SSE /Gr
// A map change ends the current game and starts the next map at its chosen structure BSP
// (the section of the map whose geometry is loaded). A restart reuses the loaded map.
// If startup fails, the game tries to return to the main menu.

#include "base_definitions.h"
#include "globals.h"
#include "main_globals.h"
#include <string.h>

#include "main_map_transitions.h"
#include "player_lifecycle.h"
#include "main_requests.h"
#include "main_map_resources.h"
#include "profile_selection_callbacks.h"
#include "game_map_shutdown.h"
#include "window_manager_events.h"
#include "player_creation.h"
#include "scenario_structure_change.h"
#include "game_bsp_end.h"
#include "game_map_end.h"
#include "game_map_begin.h"
#include "game_players_setup.h"
#include "scenario_object_placement.h"
#include "dynamic_lights.h"
#include "game_engine_shared_rules.h"
#include "game_loop.h"
#include "squad_management.h"
#include "map_resource_startup.h"
#include "game_option_records.h"
#include "campaign_startup.h"
#include "window_manager.h"
#include "simulation_view_records.h"

// The union keeps the alignment of the saved options to match the original's code.
struct s_map_restart_options
{
	union
	{
		s_game_options start_options;
		double alignment;
	};
};

/* cleared after each pending map change, and read by nothing */
long g_main_map_change_unused;
bool g_main_map_failure_recovery_active;

// Starts a game on the loaded map and returns true if the game starts.
// The game sets up objects, lights and players before it activates the starting BSP.
// Then it allows the simulation to open views, each of which connects it to another machine.
// It also starts the multiplayer rules if a game engine is active.
// If d:\launch.txt names a script with a thread, the game calls hs_thread_wake on the first matching thread.
// If the starting BSP fails to load, the game ends the map and returns false.
// @retail 0x18f000
bool main_start_loaded_map(s_game_options const *options)
{
	bool started = false;
	game_map_begin(options);
	object_placement_spawn_map_objects(false);
	lights_create_from_scenario(g_current_game->game_mode);
	game_add_players_from_options();
	short starting_bsp = options->starting_bsp_index;
	if (structure_change(starting_bsp, true))
	{
		g_current_game->is_running = true;
		if (g_simulation_initialized && !((c_simulation_world_state *)g_simulation_shared_game)->view_creation_enabled)
			((c_simulation_world_state *)g_simulation_shared_game)->view_creation_enabled = true;
		game_engine_start_game();
		game_launch_file_wake_script();
		// Campaign and multiplayer games spawn squads here unless this machine is a distributed client.
		long simulation_mode = g_current_game->simulation_mode;
		long game_mode = g_current_game->game_mode;
		if (simulation_mode != _simulation_distributed_client &&
			(game_mode == _game_mode_campaign_level || game_mode == _game_mode_multiplayer))
			squad_spawn_on_map_start();
		started = true;
	}
	else
		game_map_end();
	return started;
}

#pragma inline_depth(0)
// Unloads the map that failed and tries the menu map once. If that map also fails, the game stays in the
// unloaded state and reports a load error instead of trying the menu again.
// @retail 0x18efa0
void main_recover_from_map_failure(void)
{
	s_game_options menu_options;
	main_unload_current_map();
	if (!g_main_map_failure_recovery_active)
	{
		g_main_map_failure_recovery_active = true;
		main_menu_build_game_options(&menu_options, _menu_open_reason_none);
		main_change_map(&menu_options);
		g_main_map_failure_recovery_active = false;
	}
	else
	{
		main_map_enter_unloaded_state();
		main_request_map_unload();
	}
}
#pragma inline_depth(255)

#pragma inline_depth(0)
// Changes maps and returns true if the requested map starts or the caller asks only for an unload.
// The game unloads the current map and discards pending requests for it. Null options request
// an unload only. A failed load or startup returns false even if recovery opens the menu.
// @retail 0x18e8b0
bool __stdcall main_change_map(s_game_options const *requested_options)
{
	bool succeeded = false;
	// The indirect read after unloading matches the original's code.
	s_game_options const *const *options_reference = &requested_options;
	main_unload_current_map();
	s_game_options const *options = *(s_game_options const *volatile *)options_reference;
	main_globals.switch_structure_bsp = false;
	main_globals.reset_map = false;
	main_globals.revert_pending = false;
	main_globals.player_revert_pending = false;
	main_globals.save_map = false;
	main_globals.quit_game = false;
	game_memory_switch_stage(options);
	if (!options)
	{
		main_map_enter_unloaded_state();
		succeeded = true;
		goto done;
	}
	memset(g_input_globals.gamepad_states, 0, sizeof(g_input_globals.gamepad_states));
	if (main_load_from_options(options) && main_start_loaded_map(options))
	{
		if (options->game_mode == _game_mode_campaign_level)
			campaign_on_map_started(options);
		else if (options->game_mode == _game_mode_main_menu && !main_play_intro_movie())
			window_manager_open_initial_screen(options->menu_reason);
		succeeded = true;
		goto done;
	}
	else
		main_recover_from_map_failure();
done:
	return succeeded;
}
#pragma inline_depth(255)

// Starts the loaded map again from its beginning. The restart flag preserves the players and simulation.
// The running game keeps a copy of its start options from game_mode through the player roster.
// If the starting BSP is still loaded, the game ends its use but keeps its data in memory.
// Otherwise the game unloads the current BSP first.
// If the map does not start again, recovery tries the main menu.
// @retail 0x18e700
void main_restart_current_map(void)
{
	s_map_restart_options restart_options;
	g_main_map_restart_in_progress = true;
	players_prepare_for_map_reset();
	restart_options.start_options = *(s_game_options *)&g_current_game->game_mode;
	if (restart_options.start_options.starting_bsp_index == g_scenario_loaded_structure)
		game_bsp_end();
	else
		structure_change(NONE, true);
	game_map_end();
	memset(g_input_globals.gamepad_states, 0, sizeof(g_input_globals.gamepad_states));
	bool started = main_start_loaded_map(&restart_options.start_options);
	g_main_map_restart_in_progress = false;
	if (!started)
		main_recover_from_map_failure();
}

// Handles the pending map load or unload and clears the request.
// Connection error dialogs delay both operations. Only a load waits for saved game requests.
// An unload does nothing if only the texture cache is active.
// Clearing the request also cancels an unload requested during the load.
// @retail 0x18e810
void main_perform_pending_map_change(void)
{
	bool change_ready = g_main_map_change_pending;
	if (g_main_map_change_pending && !g_main_map_unload_requested && g_saved_game_request_count > 0)
		change_ready = false;
	if (!window_manager_has_lost_connection_dialog() && change_ready)
	{
		if (g_main_map_unload_requested)
		{
			if (g_main_map_state != _main_map_texture_cache_only)
			{
				main_unload_current_map();
				main_globals.switch_structure_bsp = false;
				main_globals.reset_map = false;
				main_globals.revert_pending = false;
				main_globals.player_revert_pending = false;
				main_globals.save_map = false;
				main_globals.quit_game = false;
				game_memory_switch_stage(NULL);
				main_map_enter_unloaded_state();
			}
		}
		else
			main_change_map(&g_main_pending_game_options);
		g_main_map_change_pending = false;
		g_main_map_unload_requested = false;
		g_main_map_change_unused = 0;
	}
}
