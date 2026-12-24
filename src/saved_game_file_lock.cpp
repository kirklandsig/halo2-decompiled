// @flags /O2 /Ob1 /Gr
/* SAVED_GAME_FILE_LOCK.CPP: taking the saved-game file lock (in the subsystem's
   state, include/saved_game_storage.h) */

#include "base_definitions.h"
#include "saved_game_storage.h"
#include <xtl.h>

void sound_system_update_while_waiting(void);

/* waits until the lock is free, takes it for this thread and the given file,
   and hands out the lock (its free flag, as src/saved_game_file_writes.cpp declares it) */
// @retail 0x217370
void __stdcall saved_game_file_acquire_lock(long file_index, bool **lock)
{
	dword thread = GetCurrentThreadId();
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
	*lock = &g_saved_game_storage_globals.file_lock.free;
}
