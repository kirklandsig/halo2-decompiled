/* Reads built-in saves from the cache and waits for the job thread to read and verify stored saves. */

#ifndef SAVED_GAME_FILE_READS_H
#define SAVED_GAME_FILE_READS_H

/* Reads data_size_bytes into buffer and returns true if the read and any required signature check succeed.
   Keeps sound playing while waiting. Disk reads require a recognized language and check the signature
   immediately after those bytes. Returns false if the read cannot start or fails. A wrong signature
   is such a failure but leaves the bytes in buffer. Only a failed task sets last_error. */
bool __fastcall saved_game_file_read_blocking(long file_index, void *buffer, long data_size_bytes);

#endif
