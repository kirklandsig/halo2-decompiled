// @flags /O2 /Ob1 /Gr
/* Takes the one lock that all renames of saves share. It records the file being renamed and the thread that
   asked. While it is held, only a different thread, the worker that copies the save, can update that file's
   location. The lock blocks location updates for every other file. */

#include "base_definitions.h"
#include "saved_game_storage.h"
#include <xtl.h>
#include "saved_game_file_lock.h"
#include "sound_playback.h"

/* Waits until the lock is free, takes it for this thread and file and writes the address of its free flag to
   lock_free_out. Sound keeps playing during the wait. The copy task sets the flag to true to release the lock. */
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
