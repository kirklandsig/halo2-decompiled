// @flags /O2 /Gr
// Both passes give every module the same load flags.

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
