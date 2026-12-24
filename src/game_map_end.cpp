// @flags /O2 /Gr
/* GAME_MAP_END.CPP: leaving a game: the subsystems' game-dispose
   callbacks, last to first */

#include "game_subsystem_callbacks.h"
#include "globals.h"

struct s_subsystem_map_end_entry
{
	void (*field_0)(void);
	dword field_4[8];
};


// Marks the game as over and calls the leave map function of every subsystem, last to first.
// @retail 0x137d00
void game_map_end(void)
{
	g_current_game_options->flag1120 = 0;
	s_subsystem_map_end_entry const *entry = &(*(s_subsystem_map_end_entry const (*)[68])((byte const *)g_game_subsystem_callback_table + 0xc))[67];
	do
	{
		if (entry->field_0)
			entry->field_0();
		entry--;
	}
	while ((long)entry >= (long)(*(s_subsystem_map_end_entry const (*)[68])((byte const *)g_game_subsystem_callback_table + 0xc)));
	g_current_game_options->flag = 0;
}
