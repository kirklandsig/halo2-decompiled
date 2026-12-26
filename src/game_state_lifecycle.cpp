// @flags /O2 /arch:SSE /Gr
// Sets up the save header when a map begins and updates it when a structure BSP begins.
// A new map forgets both checkpoints. Repeated quick reverts select the older checkpoint.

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
	XPhysicalProtect(base_address, k_game_state_cpu_bytes, PAGE_READWRITE);
	XPhysicalProtect(base_address + k_game_state_cpu_bytes, k_game_state_video_bytes, PAGE_READWRITE | PAGE_WRITECOMBINE);
}

// Forgets both checkpoints from the last map and fills in the save header for the new one.
// The header records the memory layout, build, map and game options needed to check a save on load.
// @retail 0x123c20
void game_state_map_begin(void)
{
	game_state_protect_memory(game_state_globals.base_address);

	game_state_globals.has_started_map = true;
	game_state_globals.has_selected_save = false;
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
   slots have been selected, even if a write failed. The fifth selects the older save. Starting a countdown
   at 8 seconds or later or without a previous save resets the count. */
// @retail 0x123ed0
void game_state_count_quick_reverts(void)
{
	if (game_state_globals.has_selected_save && game_state_globals.has_previous_save)
	{
		dword ticks_since_save = g_game_time_globals->game_time - game_state_globals.time;

		if ((real)ticks_since_save * g_game_time_globals->seconds_per_tick < k_quick_revert_seconds)
		{
			if (++game_state_globals.counter >= k_quick_reverts_before_switch)
			{
				// Retire the newer checkpoint so the next revert cannot switch back to it.
				game_state_globals.slot = (game_state_globals.slot + 1) % (long)k_checkpoint_slot_count;
				game_state_globals.has_selected_save = true;
				game_state_globals.has_previous_save = false;
			}
			return;
		}
	}
	game_state_globals.counter = 0;
}
