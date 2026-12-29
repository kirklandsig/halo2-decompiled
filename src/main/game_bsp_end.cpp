// @flags /O2 /Gr

#include "game_subsystem_callbacks.h"
#include "globals.h"
#include "game_bsp_end.h"

// Ends play in the current section of the level (the structure BSP).
// Notifies the game subsystems in reverse startup order.
// The outgoing structure stays current until the last callback returns.
// @retail 0x137da0
void game_bsp_end()
{
	for (long i = k_game_subsystem_count - 1; i >= 0; i--)
	{
		if (g_game_subsystem_callback_table[i].bsp_end)
			g_game_subsystem_callback_table[i].bsp_end();
	}
	g_current_game->active_bsp_index = NONE;
}
