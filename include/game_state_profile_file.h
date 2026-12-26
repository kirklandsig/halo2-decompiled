/* Reading and writing the game state in a player profile. Sizes are in bytes and total_size includes the header. */

#ifndef GAME_STATE_PROFILE_FILE_H
#define GAME_STATE_PROFILE_FILE_H

struct s_saved_game_header;
struct s_saved_game_read;

/* Returns whether the header read started. Check task for completion and success. */
bool __fastcall game_state_profile_begin_header_read(
	long profile_index, s_saved_game_header *header, s_saved_game_read *task);

/* Waits for the header alone and returns false if the read fails to start or complete successfully. */
bool __fastcall game_state_profile_read_header(
	long profile_index, void *header, long header_size, long total_size);

/* Reads a whole saved game state and waits for it. The caller is not told whether it succeeded. */
void __fastcall game_state_profile_read(long profile_index, void *state, long size);

/* Writes a game state to a profile and waits for it. A NULL state reserves space for the state and its
   signature, leaving a file that is already large enough alone. */
bool __fastcall game_state_profile_write(
	long profile_index, void const *state, long header_size, long total_size);

/* Makes sure that a profile has the file for its game state at full size, so that a later save fits. */
bool __fastcall game_state_profile_reserve_file(long profile_index);

#endif
