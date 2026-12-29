/* The PC version reads a saved game into a separate buffer. It replaces the running game only
   after reading the entire game state. That is less than a whole checkpoint file, which reserves
   more space than the state uses.
   On the console a failed read can leave parts of both games in memory.
   game_state_memory.cpp includes this header where it needs it, once in the program. */

#ifndef GAME_STATE_READ_BACK_H
#define GAME_STATE_READ_BACK_H

#if GAME_BUILD

#include "async.h"
#include "async_file_tasks.h"
#include "game_state_cache.h"
#include "globals.h"
#include "level_limits.h"
#include "main_globals.h"
#include "saved_game_catalog.h"
#include "settings_and_options_screens.h"

static dword g_state_read_back[k_game_state_size / sizeof(dword)];

/* Reads the checkpoint into g_state_read_back and returns true if the slot holds a complete
   checkpoint and the read supplies the full game state. Supply a slot index from zero through
   k_checkpoint_slot_count - 1. A read that never begins counts as no bytes. */
static bool game_state_cache_read_beside(short slot)
{
	dword bytes_read = 0;
	bool volatile done;

	if (g_game_state_cache.borrowed_memory)
		game_state_cache_borrowed_memory_release((void *)g_game_state_cache.borrowed_memory, 0);
	if (!g_game_state_cache.slot_valid[slot])
		return false;
	async_read_queue_task(g_game_state_cache.files[slot], g_state_read_back, g_game_state_cache.size, 0,
		_async_category_saved_state, k_async_priority_waited_for, &bytes_read, &done);
	while (!done)
		SwitchToThread();
	return bytes_read == g_game_state_cache.size;
}

/* Puts the state that was read in the place of the running game. */
static void game_state_take_read_back()
{
	memcpy(g_game_state_globals.base_address, g_state_read_back, k_game_state_size);
}

/* Reads the selected checkpoint and returns true if one of five attempts reads the whole state
   with a matching header. Otherwise the port logs the reason and shows a message when enabled.
   The game requests the main menu and the function returns false.
   The console retries as long as the header in memory differs. A failed read can leave a matching
   header in place and end the retries. */
static bool game_state_checkpoint_read_back(s_saved_state_header const *saved_header)
{
	enum { k_checkpoint_read_attempts = 5 };

	for (long attempt = 0; attempt < k_checkpoint_read_attempts; attempt++)
	{
		if (game_state_cache_read_beside(g_game_state_globals.slot) &&
			game_state_headers_match(saved_header, (s_saved_state_header const *)g_state_read_back))
			return true;
	}
	port_level_tell_why("the last checkpoint could not be read back. The disk with the game's saves and settings may be full "
		"or failing: look at it, then choose the level in the menu again");
	main_menu_request(_menu_open_reason_none);
	return false;
}

/* Reads the profile's saved campaign and returns true if the full read and signature check succeed.
   A missing part of the file makes the read fail. The function copies the header even on failure.
   Use it only when the function returns true. */
static bool game_state_profile_read_back(long profile_index, s_saved_state_header *header)
{
	s_saved_game_file_task_view task;
	bool is_read = saved_game_auxiliary_read_begin(profile_index, NULL, 0, g_state_read_back, k_game_state_size, &task);

	if (is_read)
	{
		async_wait_until_done(&task.done, true);
		is_read = task.succeeded;
	}
	*header = *(s_saved_state_header const *)g_state_read_back;
	if (!is_read)
		port_game_note("the saved campaign cannot be read, so the level starts from its beginning");
	return is_read;
}

/* Asks for the level's start if the game has left the part that the level starts in. Call it when a saved campaign does
   not fit the level after all: its file can have changed since the save. The starting part can still be loaded.
   A switch can also leave the game in the saved part or with no part loaded while the player remains at the start. */
static void level_start_again_if_part_changed()
{
	if (g_current_game && g_current_game->is_running && g_scenario_loaded_structure != g_current_game->starting_bsp_index)
	{
		port_game_note("the saved campaign does not fit this level's file, so the level starts from its beginning");
		main_globals.reset_map = true;
	}
}

/* Reads a core file into g_state_read_back and returns true if it reads the whole game state.
   A short read or any other read failure requests the main menu and returns false. */
static bool core_file_read_or_leave(char const *name)
{
	if (game_state_core_read(name, g_state_read_back, k_game_state_size))
		return true;
	port_game_note("a core file ends early, so the game goes back to the main menu");
	main_menu_request(_menu_open_reason_none);
	return false;
}

#endif

#endif
