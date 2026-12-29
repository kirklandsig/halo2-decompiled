// @flags /O2 /Gr

#include "game_subsystem_callbacks.h"
#include "globals.h"
#include <float.h>
#include "game_map_begin.h"
#include "game_startup.h"
#include "game_options_defaults.h"

// Prepares the game for a loaded map by applying its options and calling each subsystem's map_begin callback.
// Subsystems see the new options while the map is still marked as initializing.
// @retail 0x137ca0
void __stdcall game_map_begin(s_game_options const *options)
{
	_control87(k_game_x87_control, k_game_x87_control_mask);
	g_current_game->is_initializing_map = 1;
	game_options_apply(options);
	for (dword i = 0; i < k_game_subsystem_count; i++)
	{
		if (g_game_subsystem_callback_table[i].map_begin)
			g_game_subsystem_callback_table[i].map_begin();
	}
	g_current_game->is_initializing_map = 0;
	g_current_game->map_active = 1;
}
