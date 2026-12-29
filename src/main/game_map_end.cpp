// @flags /O2 /Gr

#include "game_subsystem_callbacks.h"
#include "globals.h"
#include "game_map_end.h"

// The cursor points to a map_end callback. Its size is the distance to the next row's map_end callback.
struct s_map_end_cursor
{
	t_subsystem_callback map_end;
	byte skip[sizeof(s_subsystem_callbacks) - sizeof(t_subsystem_callback)];
};
CHECK_SIZE(s_map_end_cursor, sizeof(s_subsystem_callbacks));

// Stops the game and calls the subsystems' map_end callbacks in reverse startup order.
// The map stays active until all subsystems have finished with it.
// The table is walked by address to match the original's code.
// @retail 0x137d00
void game_map_end(void)
{
	g_current_game->is_running = 0;
	s_map_end_cursor const *entry =
		(s_map_end_cursor const *)&g_game_subsystem_callback_table[k_game_subsystem_count - 1].map_end;
	do
	{
		if (entry->map_end)
			entry->map_end();
		entry--;
	}
	while ((long)entry >= (long)&g_game_subsystem_callback_table[0].map_end);
	g_current_game->map_active = 0;
}
