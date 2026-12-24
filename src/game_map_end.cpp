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

#define g_440de4 (*(s_subsystem_map_end_entry const (*)[68])((byte const *)g_440dd8 + 0xc))

// Marks the game as over and calls the leave map function of every subsystem, last to first.
// @retail 0x137d00
void game_map_end(void)
{
	g_4e6948->flag1120 = 0;
	s_subsystem_map_end_entry const *entry = &g_440de4[67];
	do
	{
		if (entry->field_0)
			entry->field_0();
		entry--;
	}
	while ((long)entry >= (long)g_440de4);
	g_4e6948->flag = 0;
}
