// @flags /O2 /Ob1 /Gr
#include "base_definitions.h"
#include "game_state_memory.h"

struct s_saved_game_header;
struct s_saved_game_read;
bool __stdcall saved_game_auxiliary_read_begin(long arg_5, void *arg_0, long arg_1, void *arg_2, long arg_3, s_saved_game_read *arg_4);

// Starts reading the header of the game state saved in a profile, without waiting for it.
// @retail 0x124360
bool game_state_profile_begin_header_read(long arg_2, s_saved_game_header *arg_0, s_saved_game_read *arg_1)
{
	return saved_game_auxiliary_read_begin(arg_2, arg_0, 0x1288, NULL, 0x3fe000 - 0x1288, arg_1);
}

struct s_game_state_file_task
{
	bool volatile field_0;
	byte field_1;
	bool field_2;
	byte field_3[0x10c - 3];
};

void async_wait_until_done(bool volatile *arg_0, bool arg_1);
bool __stdcall saved_game_auxiliary_write_begin(long arg_0, void const *arg_1, long arg_2, void const *arg_3, long arg_4, s_saved_game_read *arg_5);

// Reads the header of the game state saved in a profile and waits; true when it succeeded.
// @retail 0x124790
bool game_state_profile_read_header(long arg_0, void *arg_1, long arg_2, long arg_3)
{
	bool local_0 = false;
	s_game_state_file_task local_1;
	void *const *local_2 = &arg_1;
	if (saved_game_auxiliary_read_begin(arg_0, *local_2, arg_2, NULL, arg_3 - arg_2, (s_saved_game_read *)&local_1))
	{
		async_wait_until_done(&local_1.field_0, true);
		local_0 = local_1.field_2;
	}
	return local_0;
}

// Reads the whole game state saved in a profile into memory and waits for it.
// @retail 0x124800
void game_state_profile_read(long arg_0, void *arg_1, long arg_2)
{
	s_game_state_file_task local_0;
	if (saved_game_auxiliary_read_begin(arg_0, NULL, 0, arg_1, arg_2, (s_saved_game_read *)&local_0))
		async_wait_until_done(&local_0.field_0, true);
}

// Writes the game state to the file of a profile and waits; true when it succeeded.
// @retail 0x124840
bool game_state_profile_write(long arg_0, void const *arg_1, long arg_2, long arg_3)
{
	bool local_0 = false;
	s_game_state_file_task local_1;
	void const *local_2 = buffer_after_header(arg_1, arg_2);
	long const *local_3 = &arg_0;
	if (saved_game_auxiliary_write_begin(*local_3, arg_1, arg_2, local_2, arg_3 - arg_2, (s_saved_game_read *)&local_1))
	{
		async_wait_until_done(&local_1.field_0, true);
		local_0 = local_1.field_2;
	}
	return local_0;
}

// Makes sure the game state file of a profile exists at its full size, so that a save will fit.
// @retail 0x124770
bool game_state_profile_reserve_file(long arg_0)
{
	return game_state_profile_write(arg_0, NULL, 0x1288, 0x3fe000);
}
