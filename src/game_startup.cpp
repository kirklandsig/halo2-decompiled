// @flags /O2 /Gr

#include "base_definitions.h"
#include "globals.h"
#include "game_state_globals_block.h"
#include "crc.h"
#include "game_subsystem_callbacks.h"
#include <string.h>
#include <float.h>
#include "game_startup.h"
#include "game_state_memory.h"

// Starts the game's subsystems in table order before the main loop runs its first frame.
// Allocates the game globals in the saved state and includes their size in the layout checksum.
// @retail 0x137c20
void game_start_subsystems(void)
{
	game_state_allocate_storage();
	long globals_size = sizeof(s_current_game);
	byte *storage = game_state_globals.base_address + game_state_globals.cpu_allocation_size;
	game_state_globals.cpu_allocation_size += globals_size;
	crc32_add_bytes(&game_state_globals.allocation_size_checksum, &globals_size, sizeof(globals_size));
	memset(storage, 0, sizeof(s_current_game));
	g_current_game = (s_current_game *)storage;
	g_current_game->active_bsp_index = NONE;

	_control87(k_game_x87_control, k_game_x87_control_mask);
	for (dword i = 0; i < k_game_subsystem_count; i++)
		g_game_subsystem_callback_table[i].initialize();
}
