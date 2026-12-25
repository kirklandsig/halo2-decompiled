// @flags /O2 /Gr
/* Entering a game: a map has been loaded, and every subsystem gets ready for it. game_map_end is the
   opposite. */

#include "game_subsystem_callbacks.h"
#include "globals.h"
#include <float.h>
#include "game_map_begin.h"
#include "game_options_defaults.h"

struct s_game_options;

/* An entry of g_game_subsystem_callback_table, seen from its third callback, the one for the start of a
   map. The casts below are written this way to match the original's code. */
struct s_subsystem_map_begin_entry
{
	void (*on_map_begin)(void);
	dword field_4[8];
};

// Sets the floating-point unit to 53-bit precision with rounding to nearest and exceptions masked.
// Keeps is_initializing_map set while applying options and calling each registered map start callback.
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
