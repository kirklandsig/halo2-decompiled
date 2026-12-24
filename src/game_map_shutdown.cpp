#include "base_definitions.h"
#include "globals.h"
// @flags /O2 /Gr
#include "launch_stack_storage.h"

class c_simulation_world_state;
struct s_simulation_map_end_view
{
    byte field_0[0x2f];
    bool field_2f;
};
extern byte g_4cf77a;
extern bool g_4ed39c;
extern long g_4ed294;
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
    if (g_4e6948 && g_4e6948->flag1120)
    {
        if (g_4cf770 && ((s_simulation_map_end_view *)g_4cf77c)->field_2f && !g_4cf77a && !g_4ed39c)
        {
            s_simulation_map_end_view *local_0 = (s_simulation_map_end_view *)g_4cf77c;
            simulation_world_dispose_views((c_simulation_world_state *)g_4cf77c);
            local_0->field_2f = false;
        }
        structure_change(NONE, true);
        game_map_end();
    }
    switch (g_4ed294)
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
        g_4e6420--;
        g_4ed294 = 0;
        return;
    default:
        __assume(0);
    }
    g_4e6420--;
    g_4ed294 = 0;
}
