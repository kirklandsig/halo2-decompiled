// @flags /O2 /Gr
/* The two passes over the module callbacks of the game state, one before a load and one after it. The table
   is in game_state_module_callbacks.cpp and the flag bits are in game_state_modules.h. */

#include "base_definitions.h"
#include "globals.h"
#include "game_state_modules.h"

// @retail 0x199520
void game_state_modules_call_before_load(dword flags)
{
	game_module_proc *proc = &g_game_state_module_callback_table[k_first_before_load_callback];
	long count;

	for (count = k_first_after_load_callback - k_first_before_load_callback; count != 0; count--)
	{
		(*proc)(flags);
		proc++;
	}
}

// @retail 0x199540
void game_state_modules_call_after_load(dword flags)
{
	game_module_proc *proc = &g_game_state_module_callback_table[k_first_after_load_callback];
	long count;

	for (count = k_game_state_module_callback_count - k_first_after_load_callback; count != 0; count--)
	{
		(*proc)(flags);
		proc++;
	}
}
