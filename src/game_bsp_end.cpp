// @flags /O2 /Gr
/* GAME_BSP_END.CPP: runs every subsystem's +0x14 callback, last to
   first, then clears the current index */

#include "game_subsystem_callbacks.h"
#include "globals.h"

// Calls the leave structure bsp function of every subsystem, last to first, and forgets the bsp index.
// @retail 0x137da0
void game_bsp_end()
{
    for (long i = 67; i >= 0; i--)
    {
        if (g_game_subsystem_callback_table[i].field_14)
            g_game_subsystem_callback_table[i].field_14();
    }
    g_current_game_options->index = NONE;
}
