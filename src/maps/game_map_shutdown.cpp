// @flags /O2 /Gr
/* Unloads the current map: ends the game that runs on it and gives back the map's resources and memory.
   What there is to release depends on g_main_map_state. */

#include "base_definitions.h"
#include "globals.h"
#include "physical_memory_bounds.h"
#include "game_map_shutdown.h"
#include "simulation_world_and_updates.h"
#include "simulation_view_records.h"
#include "player_lifecycle.h"
#include "main_map_resources.h"
#include "scenario_structure_change.h"
#include "game_map_end.h"
#include "structure_location.h"
#include "texture_cache_bitmaps.h"

// Unloads the current map, ending the running game and releasing the map's resources and memory.
// Without a map it releases just the texture cache of the interface, if there is one.
// A simulation or map restart keeps the simulation views for the next game.
// Each view connects the simulation to another machine.
// @retail 0x18eb80
void main_unload_current_map(void)
{
	if (g_current_game && g_current_game->is_running)
	{
		if (g_simulation_initialized && ((c_simulation_world_state *)g_simulation_shared_game)->view_creation_enabled &&
			!g_simulation_restarting && !g_main_map_restart_in_progress)
		{
			c_simulation_world_state *world = (c_simulation_world_state *)g_simulation_shared_game;
			simulation_world_dispose_views((c_simulation_world_state *)g_simulation_shared_game);
			world->view_creation_enabled = false;
		}
		structure_change(NONE, true);
		game_map_end();
	}

	// Only a loaded map owns a scenario. The interface can have a texture cache alone.
	// Lowering heap_depth pops the heap of either one and releases all its allocations at once.
	switch (g_main_map_state)
	{
	case _main_map_no_heap:
		return;
	case _main_map_caches_active:
		main_map_unload_caches();
		scenario_release_and_structure();
		break;
	// This state has the same cleanup, though no map loader selects it.
	case _main_map_unused_with_caches:
		main_map_unload_caches();
		scenario_release_and_structure();
		break;
	case _main_map_texture_cache_only:
		texture_cache_dispose_from_old_map();
		g_physical_memory_stages.heap_depth--;
		g_main_map_state = _main_map_no_heap;
		return;
	default:
		__assume(0);
	}
	g_physical_memory_stages.heap_depth--;
	g_main_map_state = _main_map_no_heap;
}
