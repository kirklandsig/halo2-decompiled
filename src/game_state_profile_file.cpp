// @flags /O2 /Ob1 /Gr
/* Reading and writing the game state that a player profile keeps for its campaign: 0x3fe000 bytes, of which
   the first 0x1288 are the header. */

#include "base_definitions.h"
#include "game_state_memory.h"

struct s_saved_game_header;
struct s_saved_game_read;
bool __stdcall saved_game_auxiliary_read_begin(long file_index, void *header, long header_size, void *body, long body_size, s_saved_game_read *task);

// Starts to read the header of a saved game state and does not wait; task tells when it is done.
// @retail 0x124360
bool game_state_profile_begin_header_read(long profile_index, s_saved_game_header *header, s_saved_game_read *task)
{
	return saved_game_auxiliary_read_begin(profile_index, header, 0x1288, NULL, 0x3fe000 - 0x1288, task);
}

/* the state of a read or write that runs in the background (s_saved_game_read) */
struct s_game_state_file_task
{
	bool volatile done;
	byte field_1;
	bool success;
	byte field_3[0x10c - 3];
};

void async_wait_until_done(bool volatile *done, bool idle);
bool __stdcall saved_game_auxiliary_write_begin(long file_index, void const *header, long header_size, void const *body, long body_size, s_saved_game_read *task);

// Reads the header of a saved game state and waits for it. total_size is the size of the whole state.
// @retail 0x124790
bool game_state_profile_read_header(long profile_index, void *header, long header_size, long total_size)
{
	bool succeeded = false;
	s_game_state_file_task task;
	/* Read through a pointer to match the original's code. */
	void *const *header_reference = &header;
	if (saved_game_auxiliary_read_begin(profile_index, *header_reference, header_size, NULL, total_size - header_size, (s_saved_game_read *)&task))
	{
		async_wait_until_done(&task.done, true);
		succeeded = task.success;
	}
	return succeeded;
}

// Reads a whole saved game state and waits for it. The caller is not told whether it succeeded.
// @retail 0x124800
void game_state_profile_read(long profile_index, void *state, long size)
{
	s_game_state_file_task task;
	if (saved_game_auxiliary_read_begin(profile_index, NULL, 0, state, size, (s_saved_game_read *)&task))
		async_wait_until_done(&task.done, true);
}

// Writes a game state to a profile and waits for it. A NULL state reserves space for the state and its
// signature, leaving a file that is already large enough alone.
// @retail 0x124840
bool game_state_profile_write(long profile_index, void const *state, long header_size, long total_size)
{
	bool succeeded = false;
	s_game_state_file_task task;
	void const *body = buffer_after_header(state, header_size);
	/* Read through a pointer to match the original's code. */
	long const *profile_index_reference = &profile_index;
	if (saved_game_auxiliary_write_begin(*profile_index_reference, state, header_size, body, total_size - header_size, (s_saved_game_read *)&task))
	{
		async_wait_until_done(&task.done, true);
		succeeded = task.success;
	}
	return succeeded;
}

// Makes sure that a profile has the file for its game state at full size, so that a later save fits.
// @retail 0x124770
bool game_state_profile_reserve_file(long profile_index)
{
	return game_state_profile_write(profile_index, NULL, 0x1288, 0x3fe000);
}
