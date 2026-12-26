/* Reads built-in saves from the cache and waits for the job thread to read and verify stored saves. */

#ifndef SAVED_GAME_FILE_READS_H
#define SAVED_GAME_FILE_READS_H

/* Reads data_size_bytes into buffer. Disk reads require a recognized language and check the signature
   immediately after those bytes. Keeps sound playing while waiting. Returns false if the read cannot start
   or fails. Only a failed task sets last_error. */
bool __fastcall saved_game_file_read_blocking(long file_index, void *buffer, long data_size_bytes);

#endif
