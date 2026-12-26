// @flags /O2 /Ob1 /Gr
/* The shared save lock records the thread that holds it and the file being renamed.
   Only a different thread can update that file's location while the lock is held.
   The lock blocks location updates for every other file. */

#include "base_definitions.h"
#include "saved_game_storage.h"
#include <xtl.h>
#include "saved_game_file_lock.h"
#include "sound_playback.h"

/* Sound keeps playing during the wait. The copy task sets the returned flag to true to unlock the file. */
// @retail 0x217370
void __stdcall saved_game_file_acquire_lock(long file_index, bool **lock_free_out)
{
	dword thread = GetCurrentThreadId();
	// The copy task can release the lock between polls.
	s_saved_game_file_lock volatile *waiting = &g_saved_game_storage_globals.file_lock;
	if (!waiting->free)
	{
		while (!waiting->free)
		{
			SwitchToThread();
			sound_system_update_while_waiting();
		}
	}
	g_saved_game_storage_globals.file_lock.thread = thread;
	g_saved_game_storage_globals.file_lock.free = false;
	g_saved_game_storage_globals.file_lock.file_index = file_index;
	*lock_free_out = &g_saved_game_storage_globals.file_lock.free;
}
