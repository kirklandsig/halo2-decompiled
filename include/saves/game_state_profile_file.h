/* Reading and writing the signed game state in a player profile. profile_index is the file index of the
   profile (saved_game_storage.h), not a player slot. Sizes are in bytes.
   total_size includes the header and body, excluding the signature that follows them. */

#ifndef GAME_STATE_PROFILE_FILE_H
#define GAME_STATE_PROFILE_FILE_H

struct s_saved_game_header;
struct s_saved_game_file_task_view;

/* Starts a header read for the campaign menu and returns true if the read is queued.
   Returns false if the read cannot start. Wait for task->done before checking task->succeeded. */
bool __fastcall game_state_profile_begin_header_read(
	long profile_index, s_saved_game_header *header, s_saved_game_file_task_view *task);

/* Reads the header, waits and returns true if the read and signature check succeed.
   Both header reads keep only the header but read the body to check the signature.
   This one returns false if the read cannot start or fails before completion. */
bool __fastcall game_state_profile_read_header(
	long profile_index, void *header, long header_size, long total_size);

/* Reads the whole saved game state and waits for completion. It does not say whether that went well, and a wrong
   signature leaves in state what has been read. The PC version asks game_state_profile_read_back
   (game_state_read_back.h). */
void __fastcall game_state_profile_read(long profile_index, void *state, long size);

/* Writes a game state to a profile, waits and returns true if the write or reservation succeeds.
   A NULL state only reserves space for the state and its signature. The file stays unchanged if the size
   check confirms enough space. A failed size check still leads to an attempt to clear the header.
   A state that is not NULL is written whatever the size of the file. */
bool __fastcall game_state_profile_write(
	long profile_index, void const *state, long header_size, long total_size);

/* Reserves space in the profile for a later save and returns true if the file already has
   enough space or the reservation succeeds. The space includes the state and its signature. */
bool __fastcall game_state_profile_reserve_file(long profile_index);

#endif
