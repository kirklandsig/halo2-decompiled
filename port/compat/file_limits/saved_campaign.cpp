// The saved campaign of a profile on its way back into the game. The file can change while the game reads it, or come
// without the signature that fits.
// @with src/game_state_profile_file.cpp

#include "../../../src/game_state_memory.cpp"
#include "../../../include/settings_and_options_screens.h"
#include "../network_limits/limits.h"

enum { SAVED = 0x07070707, CHANGED = 0x09090909, IN_THE_GAME = 0x03030303 };

static dword game[k_game_state_size / sizeof(dword)];
static s_arena_header header;
static long reads, loads, checkpoints, resets, told;
static long good_reads;                         /* so many reads bring the saved game, those after it another one */
static bool is_signed;                          /* whether the saved game has its signature */
static s_current_game running;

s_current_game *g_current_game = &running;
s_main_globals main_globals;
s_game_state_cache g_game_state_cache;
s_game_time_globals *g_game_time_globals;
game_module_proc g_game_state_module_callback_table[k_game_state_module_callback_count];
s_connection_counter g_main_time_last_frame_vblank_count;

static void __stdcall nothing(dword) {}
bool __stdcall version_is_compatible(char const *) { return true; }
bool __stdcall session_options_are_valid(s_game_options const *) { return true; }
bool __stdcall session_options_match(s_game_options const *, s_game_options const *) { return true; }
bool __stdcall structure_change(short, bool) { return true; }
void game_state_modules_call_before_load(dword) { loads++; }
void game_state_modules_call_after_load(dword) {}
void network_session_manager_reset(void) { resets++; }
void game_state_cache_write(short) { checkpoints++; }
void game_state_cache_lock_release(void *, long) {}
void async_wait_until_done(bool volatile *, bool) {}
extern "C" void __cdecl port_game_note(char const *) { told++; }

/* Simulates a read and returns true to say that the task starts. The task finishes here. It succeeds only if the
   read still gets the saved game and the game has its signature. The file has a header followed by copies of one
   number. After good_reads reads, that number changes. */
bool __stdcall saved_game_auxiliary_read_begin(long, void *head, long head_size, void *body, long body_size,
	s_saved_game_file_task_view *task)
{
	bool is_saved = reads++ < good_reads;

	if (head)
		memcpy(head, &header, head_size);
	if (body)
	{
		for (long i = 0; i < body_size / (long)sizeof(dword); i++)
			((dword *)body)[i] = is_saved ? SAVED : CHANGED;
		if (!head_size)
			memcpy(body, &header, sizeof(header));
	}
	task->succeeded = is_saved && is_signed;
	task->done = true;
	return true;
}

/* Goes on with a saved game in a level that has just begun. */
static void load(long good_read_count, bool has_signature)
{
	for (dword i = 0; i < NUMBEROF(game); i++)
		game[i] = IN_THE_GAME;
	memset(&header, 0, sizeof(header));
	strcpy(header.map_name, "scenarios\\a\\level");
	header.base_address = (long)game;
	memcpy(game, &header, sizeof(header));
	reads = loads = checkpoints = resets = told = 0;
	good_reads = good_read_count;
	is_signed = has_signature;
	running.is_running = true;
	g_game_state_globals.base_address = (byte *)game;
	g_game_state_globals.arena = (s_arena_header *)game;
	g_game_state_globals.was_loaded_from_profile = false;
	game_state_load_from_profile(0);
}

/* Whether everything behind the header is this. */
static bool all_is(dword value)
{
	for (dword i = sizeof(s_arena_header) / sizeof(dword); i < NUMBEROF(game); i++)
	{
		if (game[i] != value)
			return false;
	}
	return true;
}

static void port_test(void)
{
	static s_game_time_globals time;

	g_game_time_globals = &time;
	for (long i = 0; i < k_game_state_module_callback_count; i++)
		g_game_state_module_callback_table[i] = nothing;
	load(100, true);
	limit_check(all_is(SAVED) && loads == 1 && checkpoints == 1 && g_game_state_globals.was_loaded_from_profile && !told,
		"a saved campaign comes back, and the game makes a checkpoint of it");
	load(100, false);
	limit_check(all_is(IN_THE_GAME) && !loads && !checkpoints && !resets && !g_game_state_globals.was_loaded_from_profile,
		"one without its signature leaves the level as it is");
	load(1, true);
	limit_check(!all_is(CHANGED), "what comes into the game is what was checked");
	limit_check(all_is(SAVED) && loads == 1, "a file that changes behind that does not matter");
	load(0, true);
	limit_check(all_is(IN_THE_GAME) && !loads && told, "one that cannot be read is told");
}
