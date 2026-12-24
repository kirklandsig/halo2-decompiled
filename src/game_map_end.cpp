// @flags /O2 /Gr
/* Leaving a map: every subsystem is told that the game is over, in the reverse of the order in which the
   subsystems start. */

#include "game_subsystem_callbacks.h"
#include "globals.h"

/* an entry of g_game_subsystem_callback_table, seen from its map end callback on */
struct s_subsystem_map_end_entry
{
	void (*on_map_end)(void);
	dword field_4[8];
};

// Marks the game as no longer running and calls the map end callback of every subsystem that has one, last
// to first. flag, which game_map_begin sets, is cleared only after all of them. The table is walked by
// address to match the original's code.
// @retail 0x137d00
void game_map_end(void)
{
	g_current_game_options->is_running = 0;
	s_subsystem_map_end_entry const *entry = &(*(s_subsystem_map_end_entry const (*)[68])((byte const *)g_game_subsystem_callback_table + 0xc))[67];
	do
	{
		if (entry->on_map_end)
			entry->on_map_end();
		entry--;
	}
	while ((long)entry >= (long)(*(s_subsystem_map_end_entry const (*)[68])((byte const *)g_game_subsystem_callback_table + 0xc)));
	g_current_game_options->flag = 0;
}
