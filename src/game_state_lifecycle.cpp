// @flags /O2 /arch:SSE /Gr
/* GAME_STATE_LIFECYCLE.CPP: the game state's new-map and new-structure-bsp
   callbacks (its entry in the subsystem table at game_engine_start_game), which fill in the
   header at the start of the game state, and the count of reverts made soon
   after a save, which falls back to the older of the two saves. */

#include "base_definitions.h"
#include "map_tags_and_load_progress.h"
#include "game_state_memory.h"
#include "globals.h"
#include <xtl.h>
#include <string.h>

#define ARENA (game_state_globals.arena)
/* The saved game takes the map value and path from the loaded cache header. */

/* the build's version string, kept in the game state header */
extern char const g_game_state_build_version[];

PRIVATE void csstrncpy(char *destination, char const *source, long size)
{
	strncpy(destination, source, size);
	destination[size - 1] = 0;
}

/* makes the game state's memory writable, its last 0x40000 bytes
   write-combined */
static __forceinline void game_state_protect_memory(byte *base_address)
{
	XPhysicalProtect(base_address, 0x3be000, PAGE_READWRITE);
	XPhysicalProtect(base_address + 0x3be000, 0x40000, PAGE_READWRITE | PAGE_WRITECOMBINE);
}

/* clears the game state's saves and fills in its header for the new map */
// @retail 0x123c20
void game_state_map_begin(void)
{
	game_state_protect_memory(game_state_globals.base_address);

	game_state_globals.flag1 = true;
	game_state_globals.has_valid_save = false;
	game_state_globals.has_previous_save = false;
	memset(game_state_globals.saved_headers, 0, sizeof(game_state_globals.saved_headers));

	game_state_globals.game_time = NONE;
	memset(ARENA, 0, 0x1288);
	ARENA->checksum = game_state_globals.allocation_size_checksum;
	ARENA->base_address = (long)game_state_globals.base_address;
	csstrncpy(ARENA->map_name, cache_file_globals.header.current_map.map_name, sizeof(ARENA->map_name));
	csstrncpy(ARENA->version, g_game_state_build_version, sizeof(ARENA->version));
	ARENA->map_identifier = cache_file_globals.header.current_map.map_identifier;
	/* the session options at +8 of the game options */
	memcpy(ARENA->session_options, (byte *)g_current_game_options + 8, sizeof(ARENA->session_options));
	game_state_globals.was_loaded_from_profile = false;
}

/* keeps g_scenario_loaded_structure in the game state header for the new structure bsp */
// @retail 0x123d20
void game_state_bsp_begin(void)
{
	ARENA->loaded_level_part = g_scenario_loaded_structure;
}

/* called as a revert starts: counts reverts made within 8 seconds of the
   last save while an older save exists; at the fifth it falls back to the
   older save */
// @retail 0x123ed0
void game_state_rollback_done(void)
{
	if (game_state_globals.has_valid_save && game_state_globals.has_previous_save)
	{
		dword elapsed = g_game_time_globals->game_time - game_state_globals.time;

		if ((real)elapsed * g_game_time_globals->rate < 8.0f)
		{
			if (++game_state_globals.counter >= 5)
			{
				game_state_globals.slot = (game_state_globals.slot + 1) % 2;
				game_state_globals.has_valid_save = true;
				game_state_globals.has_previous_save = false;
			}
			return;
		}
	}
	game_state_globals.counter = 0;
}