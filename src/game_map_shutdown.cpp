// @flags /O2 /Gr
/* Unloading the current map: ends the game that runs on it, frees what was loaded for it and gives its memory
   back. */

#include "base_definitions.h"
#include "globals.h"
#include "launch_stack_storage.h"

class c_simulation_world_state;

/* the start of the simulation world; is_map_active is set by main_start_loaded_map */
struct s_simulation_map_end_view
{
    byte field_0[0x2f];
    bool is_map_active;
};

extern byte g_simulation_restarting;
extern bool g_main_map_restart_in_progress;
extern long g_main_map_state;
void __stdcall simulation_world_dispose_views(c_simulation_world_state *world);
bool __stdcall structure_change(short bsp_index, bool unload_previous);
void game_map_end(void);
void main_map_unload_caches(void);
void scenario_release_and_structure(void);
void texture_cache_dispose_from_old_map(void);

// Ends the running game, if there is one, and unloads the map. The simulation keeps its views when it or the
// map only restarts. g_main_map_state tells what there is to free: 0 nothing, 2 and 4 a loaded map with its
// caches, 5 only the texture cache that is used while no map is loaded. No code sets state 4, and the other
// states must not occur here.
// @retail 0x18eb80
void main_unload_current_map(void)
{
    if (g_current_game_options && g_current_game_options->is_running)
    {
        if (g_simulation_initialized && ((s_simulation_map_end_view *)g_simulation_shared_game)->is_map_active && !g_simulation_restarting && !g_main_map_restart_in_progress)
        {
            s_simulation_map_end_view *world = (s_simulation_map_end_view *)g_simulation_shared_game;
            simulation_world_dispose_views((c_simulation_world_state *)g_simulation_shared_game);
            world->is_map_active = false;
        }
        structure_change(NONE, true);
        game_map_end();
    }
    switch (g_main_map_state)
    {
    case 0:
        return;
    case 2:
        main_map_unload_caches();
        scenario_release_and_structure();
        break;
    case 4:
        main_map_unload_caches();
        scenario_release_and_structure();
        break;
    case 5:
        texture_cache_dispose_from_old_map();
        g_physical_memory_stages.heap_depth--;
        g_main_map_state = 0;
        return;
    default:
        __assume(0);
    }
    g_physical_memory_stages.heap_depth--;
    g_main_map_state = 0;
}
