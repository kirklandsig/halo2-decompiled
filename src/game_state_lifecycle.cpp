// @flags /O2 /arch:SSE /Gr
// Sets up the save header when a map begins and updates it when a section of the map (a structure BSP) begins.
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
/* The save header of the running game (s_saved_state_header). It stands at the start of the game state and is saved
   with it. */
#define SAVE_HEADER (g_game_state_globals.header)

extern char const g_game_state_build_version[];

/* Copies up to size - 1 characters of a string and always ends the copy with a zero. */
PRIVATE void string_copy_bounded(char *destination, char const *source, long size)
{
	strncpy(destination, source, size);
	destination[size - 1] = 0;
}

/* Makes the memory of the game state writable. Its last k_game_state_video_bytes, the part for the graphics
   device, are write-combined, so that the processor can send several writes together. */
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
	game_state_protect_memory(g_game_state_globals.base_address);

	g_game_state_globals.has_started_map = true;
	g_game_state_globals.has_selected_save = false;
	g_game_state_globals.has_previous_save = false;
	memset(g_game_state_globals.saved_headers, 0, sizeof(g_game_state_globals.saved_headers));

	g_game_state_globals.last_loaded_tick = NONE;
	memset(SAVE_HEADER, 0, (long)sizeof(*SAVE_HEADER));
	SAVE_HEADER->checksum = g_game_state_globals.allocation_size_checksum;
	SAVE_HEADER->base_address = (long)g_game_state_globals.base_address;
	string_copy_bounded(SAVE_HEADER->map_name, cache_file_globals.header.current_map.map_name, sizeof(SAVE_HEADER->map_name));
	string_copy_bounded(SAVE_HEADER->version, g_game_state_build_version, sizeof(SAVE_HEADER->version));
	SAVE_HEADER->map_identifier = cache_file_globals.header.current_map.map_identifier;
	memcpy(SAVE_HEADER->session_options, &g_current_game->game_mode, sizeof(SAVE_HEADER->session_options));
	g_game_state_globals.was_loaded_from_profile = false;
}

/* Notes the loaded structure BSP in the header, so that loading the save can bring it back first. */
// @retail 0x123d20
void game_state_bsp_begin(void)
{
	SAVE_HEADER->loaded_level_part = g_scenario_loaded_structure;
}

/* Switches to the older checkpoint after five quick reverts in a row. Runs when the countdown to a return to
   the last checkpoint starts (game_revert_countdown_set). Counts the countdowns that start less than 8 seconds
   of game time after the last save while both slots have been selected, even if a write failed. The fifth
   selects the older save. Starting a countdown at 8 seconds or later or without a previous save resets the
   count. */
// @retail 0x123ed0
void game_state_count_quick_reverts(void)
{
	if (g_game_state_globals.has_selected_save && g_game_state_globals.has_previous_save)
	{
		dword ticks_since_save = g_game_time_globals->game_time - g_game_state_globals.last_save_tick;

		if ((real)ticks_since_save * g_game_time_globals->seconds_per_tick < k_quick_revert_seconds)
		{
			if (++g_game_state_globals.quick_revert_count >= k_quick_reverts_before_switch)
			{
				// Retire the newer checkpoint so the next revert cannot switch back to it.
				g_game_state_globals.slot = (g_game_state_globals.slot + 1) % (long)k_checkpoint_slot_count;
				g_game_state_globals.has_selected_save = true;
				g_game_state_globals.has_previous_save = false;
			}
			return;
		}
	}
	g_game_state_globals.quick_revert_count = 0;
}
