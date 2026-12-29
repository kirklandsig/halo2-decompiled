// @flags /O2 /Ob1 /Gr
// Read or write the profile's signed game state. A header-only request still reads the body to verify the signature.

#include "base_definitions.h"
#include "game_state_memory.h"
#include "game_state_profile_file.h"
#include "saved_game_catalog.h"
#include "settings_and_options_screens.h"
#include "async.h"

// Starts a header read without waiting and returns true if the read is queued.
// Wait for task->done before checking task->succeeded.
// @retail 0x124360
bool game_state_profile_begin_header_read(long profile_index, s_saved_game_header *header, s_saved_game_file_task_view *task)
{
	return saved_game_auxiliary_read_begin(profile_index, header, (long)sizeof(s_saved_state_header),
		NULL, k_game_state_size - (long)sizeof(s_saved_state_header), task);
}

// Reads the saved game header, waits and returns true if the read and signature check succeed.
// total_size is the size of the whole state.
// @retail 0x124790
bool game_state_profile_read_header(long profile_index, void *header, long header_size, long total_size)
{
	bool succeeded = false;
	s_saved_game_file_task_view task;
	/* Read through a pointer to match the original's code. */
	void *const *header_reference = &header;
	if (saved_game_auxiliary_read_begin(profile_index, *header_reference, header_size, NULL, total_size - header_size, &task))
	{
		async_wait_until_done(&task.done, true);
		succeeded = task.succeeded;
	}
	return succeeded;
}

// Reads the whole saved game state and waits for completion. It does not say whether that went well, and a wrong
// signature leaves in state what has been read. The PC version asks game_state_profile_read_back
// (game_state_read_back.h).
// @retail 0x124800
void game_state_profile_read(long profile_index, void *state, long size)
{
	s_saved_game_file_task_view task;
	if (saved_game_auxiliary_read_begin(profile_index, NULL, 0, state, size, &task))
		async_wait_until_done(&task.done, true);
}

// Writes a game state to a profile, waits and returns true if the write or reservation succeeds.
// A NULL state only reserves space for the state and its signature. The file stays unchanged if the size
// check confirms enough space. A failed size check still leads to an attempt to clear the header.
// A state that is not NULL is written whatever the size of the file.
// @retail 0x124840
bool game_state_profile_write(long profile_index, void const *state, long header_size, long total_size)
{
	bool succeeded = false;
	s_saved_game_file_task_view task;
	void const *body = buffer_after_header(state, header_size);
	/* Read through a pointer to match the original's code. */
	long const *profile_index_reference = &profile_index;
	if (saved_game_auxiliary_write_begin(*profile_index_reference, state, header_size,
		body, total_size - header_size, &task))
	{
		async_wait_until_done(&task.done, true);
		succeeded = task.succeeded;
	}
	return succeeded;
}

// Reserves space in the profile for a later save and returns true if the file already has
// enough space or the reservation succeeds. The space includes the state and its signature.
// @retail 0x124770
bool game_state_profile_reserve_file(long profile_index)
{
	return game_state_profile_write(profile_index, NULL, (long)sizeof(s_saved_state_header), k_game_state_size);
}
