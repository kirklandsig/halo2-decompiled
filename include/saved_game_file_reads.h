/* Reads built-in saves from the cache and waits for the job thread to read and verify stored saves. */

#ifndef SAVED_GAME_FILE_READS_H
#define SAVED_GAME_FILE_READS_H

/* Reads size bytes into buffer. Disk reads require a location with a recognized language. Returns false if the
   read cannot start or fails, recording the task error in the latter case. */
bool __fastcall saved_game_file_read_blocking(long file_index, void *buffer, long size);

#endif
