/* Reads built-in saves from the cache and waits for the job thread to read and verify stored saves. */

#ifndef SAVED_GAME_FILE_READS_H
#define SAVED_GAME_FILE_READS_H

/* Reads data_size_bytes into buffer and returns true if the read and any required signature check succeed.
   Keeps sound playing while waiting. A disk read checks the signature immediately after those bytes.
   It cannot start if the save's location has language NONE. The directory scan leaves it at NONE when the
   save's name has no known type prefix. Returns false if the read cannot start or fails. A wrong signature
   is such a failure but leaves the bytes in buffer. Only when a task fails does this function set
   g_saved_game_storage_globals.last_error. */
bool __fastcall saved_game_file_read_blocking(long file_index, void *buffer, long data_size_bytes);

#endif
