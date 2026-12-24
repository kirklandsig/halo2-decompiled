// @flags /O2 /arch:SSE /Gr
/* What the game state does when a map or a structure BSP begins: it fills in the header that every save
   carries. Also the way out of a bad save: after some quick reverts the older of the two saves is used. */

#include "base_definitions.h"
#include "map_tags_and_load_progress.h"
#include "game_state_memory.h"
#include "globals.h"
#include <xtl.h>
#include <string.h>

#define ARENA (game_state_globals.arena)

/* the version of the build, by which a save of another build is recognized */
extern char const g_game_state_build_version[];

PRIVATE void csstrncpy(char *destination, char const *source, long size)
{
	strncpy(destination, source, size);
	destination[size - 1] = 0;
}

/* Makes the memory of the game state writable. Its last 0x40000 bytes, the part for the graphics device, are
   write-combined. */
static __forceinline void game_state_protect_memory(byte *base_address)
{
	XPhysicalProtect(base_address, 0x3be000, PAGE_READWRITE);
	XPhysicalProtect(base_address + 0x3be000, 0x40000, PAGE_READWRITE | PAGE_WRITECOMBINE);
}

/* Forgets the saves of the last map and fills in the header for the new one: the layout checksum, address and
   version that a save must share, the map's name and identifier, and the options of the game. */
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
	/* the options start 8 bytes into the game globals */
	memcpy(ARENA->session_options, (byte *)g_current_game_options + 8, sizeof(ARENA->session_options));
	game_state_globals.was_loaded_from_profile = false;
}

/* Notes the loaded structure BSP in the header, so that loading the save can bring it back first. */
// @retail 0x123d20
void game_state_bsp_begin(void)
{
	ARENA->loaded_level_part = g_scenario_loaded_structure;
}

/* Called when the countdown to a revert starts. Counts the reverts made within 8 seconds of game time after
   the last save, as long as there is an older save. At the fifth, the older save takes the place of the
   last one. A revert after a longer time, or without an older save, sets the count back to 0. */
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