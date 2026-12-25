// @flags /O2 /Gr
/* The start of play in a structure bsp, one of the parts that a map is loaded in: tells every subsystem of
   the game that a new one is in place. game_bsp_end.cpp holds the counterpart. */

#include "game_subsystem_callbacks.h"
#include "globals.h"
#include <string.h>
#include "game_bsp_begin.h"

// Clears the three cluster masks of the game options (visible, locally visible and active), notes the loaded
// structure bsp as the current one and calls the bsp_begin function of every subsystem, first to last.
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
