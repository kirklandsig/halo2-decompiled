// @flags /O2 /Gr
/* The end of play in a structure bsp, one of the parts that a map is loaded in: tells every subsystem of the
   game that it is about to go away. game_bsp_begin.cpp holds the counterpart. */

#include "game_subsystem_callbacks.h"
#include "globals.h"
#include "game_bsp_end.h"

// Calls the bsp_end function of every subsystem, last to first, so that they end in the opposite order of
// their start. Then the game has no current structure bsp.
// @retail 0x137da0
void game_bsp_end()
{
    for (long i = 67; i >= 0; i--)
    {
        if (g_game_subsystem_callback_table[i].bsp_end)
            g_game_subsystem_callback_table[i].bsp_end();
    }
    g_current_game->active_bsp_index = NONE;
}
