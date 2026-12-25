// @flags /O2 /Gr
/* The two passes over the module callbacks of the game state, one before a load and one after it. The table
   and the bits of the flags are in game_state_module_callbacks.cpp. */

#include "base_definitions.h"
#include "globals.h"
#include "game_state_modules.h"

// Runs the callbacks 5 to 9 of the table, which get the game ready for its state to be overwritten.
// @retail 0x199520
void game_state_modules_call_before_load(dword flags)
{
	game_module_proc *proc = &g_game_state_module_callback_table[5];
	long count;

	for (count = 5; count != 0; count--)
	{
		(*proc)(flags);
		proc++;
	}
}

// Runs the callbacks 10 to 29 of the table, which bring everything outside the game state in line with it.
// @retail 0x199540
void game_state_modules_call_after_load(dword flags)
{
	game_module_proc *proc = &g_game_state_module_callback_table[10];
	long count;

	for (count = 20; count != 0; count--)
	{
		(*proc)(flags);
		proc++;
	}
}
