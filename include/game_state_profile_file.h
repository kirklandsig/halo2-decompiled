/* Reading and writing the signed game state in a player profile. Sizes are in bytes.
   total_size includes the header and body, excluding the signature that follows them. */

#ifndef GAME_STATE_PROFILE_FILE_H
#define GAME_STATE_PROFILE_FILE_H

struct s_saved_game_header;
struct s_saved_game_file_task_view;

/* Starts a read for the campaign menu. Returns false if it could not start.
   Wait for task->done before checking task->succeeded. */
bool __fastcall game_state_profile_begin_header_read(
	long profile_index, s_saved_game_header *header, s_saved_game_file_task_view *task);

/* Both header reads keep only the header but read the body to check the signature.
   This one waits and returns false if the read fails to start or finish successfully. */
bool __fastcall game_state_profile_read_header(
	long profile_index, void *header, long header_size, long total_size);

/* Reads the whole saved game state and waits for completion. The port returns true only if the read
   succeeds and the signature matches. The console returns no status. Neither undoes writes to state
   if the signature check fails. */
#if GAME_BUILD
bool __fastcall game_state_profile_read(long profile_index, void *state, long size);
#else
void __fastcall game_state_profile_read(long profile_index, void *state, long size);
#endif

/* Writes a game state to a profile and waits for it. A NULL state reserves space for the state and its
   signature, leaving a file that is already large enough alone. */
bool __fastcall game_state_profile_write(
	long profile_index, void const *state, long header_size, long total_size);

/* Makes sure that a profile has the file for its game state at full size, so that a later save fits. */
bool __fastcall game_state_profile_reserve_file(long profile_index);

#endif
