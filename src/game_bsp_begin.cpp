// @flags /O2 /Gr
/* GAME_BSP_BEGIN.CPP: clears three 0x40-byte blocks of the game globals,
   stores the current index, then runs every subsystem's +0x10 callback */

#include "game_subsystem_callbacks.h"
#include "globals.h"
#include <string.h>

// Clears the cluster masks and calls the new structure bsp function of every subsystem.
// @retail 0x137d40
void game_bsp_begin()
{
    s_game_options_view *g = g_current_game_options;
    memset((byte *)g + 0x1138, 0, 0x40);
    memset((byte *)g + 0x1178, 0, 0x40);
    memset((byte *)g + 0x11b8, 0, 0x40);
    g->index = g_scenario_loaded_structure;
    for (dword i = 0; i < 68; i++)
    {
        if (g_game_subsystem_callback_table[i].bsp_begin)
            g_game_subsystem_callback_table[i].bsp_begin();
    }
}
