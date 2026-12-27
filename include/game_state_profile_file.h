/* Reading and writing the signed game state in a player profile. Sizes are in bytes.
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

/* Reads the whole saved game state and, on the port, returns true only if the read succeeds
   and the signature matches. Both builds wait for completion. The console returns no status.
   Neither build undoes writes to state if the signature check fails. */
#if GAME_BUILD
bool __fastcall game_state_profile_read(long profile_index, void *state, long size);
#else
void __fastcall game_state_profile_read(long profile_index, void *state, long size);
#endif

/* Writes a game state to a profile, waits and returns true if the write or reservation succeeds.
   A NULL state reserves space for the state and its signature. A file that is already large enough
   stays unchanged. */
bool __fastcall game_state_profile_write(
	long profile_index, void const *state, long header_size, long total_size);

/* Reserves space in the profile for a later save and returns true if the file already has
   enough space or the reservation succeeds. The space includes the state and its signature. */
bool __fastcall game_state_profile_reserve_file(long profile_index);

#endif
