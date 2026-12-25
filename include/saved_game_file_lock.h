/* The shared save lock records the thread that holds it and the file being renamed. */

#ifndef SAVED_GAME_FILE_LOCK_H
#define SAVED_GAME_FILE_LOCK_H

/* Sound keeps playing during the wait. The copy task sets the returned flag to true to unlock the file. */
void __stdcall saved_game_file_acquire_lock(long file_index, bool **lock);

#endif
