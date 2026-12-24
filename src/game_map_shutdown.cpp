#include "base_definitions.h"
#include "globals.h"
// @flags /O2 /Gr
#include "launch_stack_storage.h"

class c_simulation_world_state;
struct s_simulation_map_end_view
{
    byte field_0[0x2f];
    bool is_map_active;
};
extern byte g_simulation_restarting;
extern bool g_main_map_restart_in_progress;
extern long g_main_map_state;
void __stdcall simulation_world_dispose_views(c_simulation_world_state *arg_0);
bool __stdcall structure_change(short arg_0, bool arg_1);
void game_map_end(void);
void main_map_unload_caches(void);
void scenario_release_and_structure(void);
void texture_cache_dispose_from_old_map(void);

// Ends a running game and frees the loaded scenario or empty texture cache before releasing its memory stage.
// @retail 0x18eb80
void main_unload_current_map(void)
{
    if (g_current_game_options && g_current_game_options->is_running)
    {
        if (g_simulation_initialized && ((s_simulation_map_end_view *)g_simulation_shared_game)->is_map_active && !g_simulation_restarting && !g_main_map_restart_in_progress)
        {
            s_simulation_map_end_view *local_0 = (s_simulation_map_end_view *)g_simulation_shared_game;
            simulation_world_dispose_views((c_simulation_world_state *)g_simulation_shared_game);
            local_0->is_map_active = false;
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
