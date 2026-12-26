// @flags /O2 /arch:SSE /Gr
/* What the game state does when a map or a structure BSP begins: it fills in the header that every save
   carries. Also the way out of a bad save: after some quick reverts the older of the two saves is used. */

#include "base_definitions.h"
#include "map_tags_and_load_progress.h"
#include "game_state_memory.h"
#include "globals.h"
#include <xtl.h>
#include <string.h>
#include "game_state_lifecycle.h"

enum { k_quick_reverts_before_switch = 5 };
#define k_quick_revert_seconds 8.0f
#define ARENA (game_state_globals.arena)

/* the version of the build, by which a save of another build is recognized */
extern char const g_game_state_build_version[];

PRIVATE void csstrncpy(char *destination, char const *source, long size)
{
	strncpy(destination, source, size);
	destination[size - 1] = 0;
}

// Enable write combining only for the graphics device.
static __forceinline void game_state_protect_memory(byte *base_address)
{
	XPhysicalProtect(base_address, k_game_state_cpu_bytes, PAGE_READWRITE);
	XPhysicalProtect(base_address + k_game_state_cpu_bytes, k_game_state_video_bytes, PAGE_READWRITE | PAGE_WRITECOMBINE);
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
	memset(ARENA, 0, (long)sizeof(*ARENA));
	ARENA->checksum = game_state_globals.allocation_size_checksum;
	ARENA->base_address = (long)game_state_globals.base_address;
	csstrncpy(ARENA->map_name, cache_file_globals.header.current_map.map_name, sizeof(ARENA->map_name));
	csstrncpy(ARENA->version, g_game_state_build_version, sizeof(ARENA->version));
	ARENA->map_identifier = cache_file_globals.header.current_map.map_identifier;
	memcpy(ARENA->session_options, &g_current_game->game_type, sizeof(ARENA->session_options));
	game_state_globals.was_loaded_from_profile = false;
}

/* Notes the loaded structure BSP in the header, so that loading the save can bring it back first. */
// @retail 0x123d20
void game_state_bsp_begin(void)
{
	ARENA->loaded_level_part = g_scenario_loaded_structure;
}

/* Counts revert countdowns that start less than 8 seconds of game time after the last save while both
   saves are available. The fifth selects the older save. Starting a countdown at 8 seconds or later or
   without both saves resets the count. */
// @retail 0x123ed0
void game_state_count_quick_reverts(void)
{
	if (game_state_globals.has_valid_save && game_state_globals.has_previous_save)
	{
		dword elapsed = g_game_time_globals->game_time - game_state_globals.time;

		if ((real)elapsed * g_game_time_globals->seconds_per_tick < k_quick_revert_seconds)
		{
			if (++game_state_globals.counter >= k_quick_reverts_before_switch)
			{
				game_state_globals.slot = (game_state_globals.slot + 1) % (long)k_checkpoint_slot_count;
				game_state_globals.has_valid_save = true;
				game_state_globals.has_previous_save = false;
			}
			return;
		}
	}
	game_state_globals.counter = 0;
}
