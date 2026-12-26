// @flags /O2 /Gr
/* The startup entry in g_game_subsystem_callback_table prepares movie playback to use game memory. */

#include "base_definitions.h"
#include "globals.h"
#include <string.h>
#include "bink_initialization.h"
#include "movie_player.h"

int __stdcall BinkSetMemory(void *(__stdcall *allocate)(unsigned long), void (__stdcall *free)(void *));

// Clears the movie player state, registers the game's memory callbacks with Bink and enables playback.
// bink_playback_open_movie borrows memory for these callbacks from the texture cache.
// @retail 0x155ea0
void bink_playback_register_memory_callbacks(void)
{
	memset(&g_movie_player_state, 0, sizeof(g_movie_player_state));
	BinkSetMemory(bink_memory_allocate, bink_memory_free);
	g_movie_player_state.initialized = true;
}
