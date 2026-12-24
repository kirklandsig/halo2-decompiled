// @flags /O2 /Gr
/* The start of movie playback, one of the callbacks that g_game_subsystem_callback_table runs when the game
   starts. */

#include "base_definitions.h"
#include "globals.h"
#include <string.h>

void *__stdcall bink_memory_allocate(unsigned long size);
void __stdcall bink_memory_free(void *block);
int __stdcall BinkSetMemory(void *(__stdcall *allocate)(unsigned long), void (__stdcall *free)(void *));

// Clears the playback state, has the movie library allocate through the game's functions and allows playback.
// @retail 0x155ea0
void bink_playback_register_memory_callbacks(void)
{
	memset(&g_movie_player_state, 0, sizeof(g_movie_player_state));
	BinkSetMemory(bink_memory_allocate, bink_memory_free);
	g_movie_player_state.initialized = true;
}
