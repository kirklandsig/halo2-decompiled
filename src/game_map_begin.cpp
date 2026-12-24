// @flags /O2 /Gr
/* GAME_MAP_BEGIN.CPP: entering a game: the floating-point control word,
   the game options, then the subsystems' game-initialize callbacks */

#include "game_subsystem_callbacks.h"
#include "globals.h"
#include <float.h>

struct s_game_options;

void game_options_apply(s_game_options const *options);

struct s_subsystem_map_begin_entry
{
	void (*on_map_begin)(void);
	dword field_4[8];
};


// Stores the game options and calls the new map function of every subsystem.
// @retail 0x137ca0
void __stdcall game_map_begin(s_game_options const *options)
{
	_control87(0x9001f, 0xfffff);
	g_current_game_options->is_initializing_map = 1;
	game_options_apply(options);
	for (dword i = 0; i < 68; i++)
	{
		if ((*(s_subsystem_map_begin_entry const (*)[68])((byte const *)g_game_subsystem_callback_table + 8))[i].on_map_begin)
			(*(s_subsystem_map_begin_entry const (*)[68])((byte const *)g_game_subsystem_callback_table + 8))[i].on_map_begin();
	}
	g_current_game_options->is_initializing_map = 0;
	g_current_game_options->flag = 1;
}
