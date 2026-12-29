/* During a rename, only a different thread can update the locked file's location.
   The shared lock blocks location updates for every other file. */

#ifndef SAVED_GAME_FILE_LOCK_H
#define SAVED_GAME_FILE_LOCK_H

/* Waits for the shared lock while keeping sound playing. Records this thread and file and returns the address of
   the free flag through lock_free_out. The copy task sets it to true to release the lock. */
void __stdcall saved_game_file_acquire_lock(long file_index, bool **lock_free_out);

#endif
