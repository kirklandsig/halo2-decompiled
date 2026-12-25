/* Built-in saves come from the cache. */

#ifndef SAVED_GAME_FILE_READS_H
#define SAVED_GAME_FILE_READS_H

/* Waits for a saved file read to finish, records any task error and returns whether it succeeded. */
bool __fastcall saved_game_file_read_blocking(long file_index, void *buffer, long size);

#endif
