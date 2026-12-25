// @flags /O2 /Gr
/* Unloading the current map ends the running game and frees the map resources and memory. */

#include "base_definitions.h"
#include "globals.h"
#include "launch_stack_storage.h"
#include "game_map_shutdown.h"
#include "simulation_world_and_updates.h"
#include "player_lifecycle.h"
#include "main_map_resources.h"
#include "scenario_structure_change.h"
#include "game_map_end.h"
#include "structure_location.h"
#include "texture_cache_bitmaps.h"

class c_simulation_world_state;

/* the start of the simulation world; is_map_active is set by main_start_loaded_map */
struct s_simulation_map_end_view
{
    byte field_0[0x2f];
    bool is_map_active;
};

// A simulation or map restart skips disposal of the simulation views. For g_main_map_state, 0 skips further
// cleanup, 2 and 4 release the map and caches, and 5 releases the texture cache used without a map.
// No code sets state 4. Other states must not reach the switch.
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
