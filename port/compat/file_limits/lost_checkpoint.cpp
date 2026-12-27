// A checkpoint and a core file on their way back into the game, from a disk that fails: the file stops halfway, or brings
// something else than what was written.
// @with src/game_state_cache.cpp

#include "../../../src/game_state_memory.cpp"
#include "../network_limits/limits.h"

enum { ON_DISK = 0x07070707, IN_THE_GAME = 0x03030303, HALF = k_game_state_size / 2 };

static dword game[k_game_state_size / sizeof(dword)];
static s_arena_header on_disk;                  /* the header that the file holds */
static dword readable;                          /* so many of the file's bytes can be read */
static long bad_reads;                          /* so many reads bring another header first */
static long menus, loads, told;
static s_current_game running;

s_current_game *g_current_game = &running;
s_main_globals main_globals;

bool __stdcall version_is_compatible(char const *) { return true; }
bool __stdcall session_options_are_valid(s_game_options const *) { return true; }
bool __stdcall session_options_match(s_game_options const *, s_game_options const *) { return true; }
bool __stdcall structure_change(short, bool) { return true; }
void game_state_modules_call_before_load(dword) { loads++; }
void game_state_modules_call_after_load(dword) {}
void network_session_manager_reset(void) {}
void __stdcall main_menu_request(long) { menus++; }
extern "C" void __cdecl port_game_note(char const *) { told++; }
void file_path_append_name(char *, char const *) {}
void file_path_string_cut_last_part(char *) {}
char *__cdecl csprintf_1024(char *buffer, char const *, ...) { return buffer; }

/* Copies up to readable bytes into memory and returns the number copied. The file has a header followed by bytes
   whose value is seven. For the first bad_reads reads, the copy has the wrong map identifier. */
static dword bytes_from_disk(void *memory, dword size)
{
	dword count = size < readable ? size : readable;

	for (dword i = 0; i < count / sizeof(dword); i++)
		((dword *)memory)[i] = ON_DISK;
	memcpy(memory, &on_disk, count < sizeof(on_disk) ? count : sizeof(on_disk));
	if (bad_reads > 0)
	{
		bad_reads--;
		((s_arena_header *)memory)->map_identifier++;
	}
	return count;
}

long async_read_queue_task(s_file_handle, void *buffer, dword size, dword, long, long, dword *bytes_read, bool volatile *done)
{
	*bytes_read = bytes_from_disk(buffer, size);
	*done = true;
	return 0;
}

bool file_ref_open(s_file_location *, dword, dword *) { return true; }
bool file_ref_close(s_file_location *) { return true; }
bool file_ref_read(s_file_location *, dword size, void *buffer, bool) { return bytes_from_disk(buffer, size) == size; }

/* The game as it runs before a load, with a disk that is well. */
static void begin(void)
{
	s_arena_header *header = (s_arena_header *)game;

	for (dword i = 0; i < NUMBEROF(game); i++)
		game[i] = IN_THE_GAME;
	memset(header, 0, sizeof(*header));
	strcpy(header->map_name, "scenarios\\a\\level");
	header->base_address = (long)game;
	on_disk = *header;
	readable = k_game_state_size;
	bad_reads = menus = loads = told = 0;
	running.is_running = true;
	main_globals.reset_map = false;
	g_game_state_globals.base_address = (byte *)game;
	g_game_state_globals.arena = header;
	g_game_state_globals.has_selected_save = true;
	g_game_state_globals.saved_headers[0] = *header;
	g_game_state_cache.memory = (dword)game;
	g_game_state_cache.size = k_game_state_size;
	g_game_state_cache.slot_valid[0] = true;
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

static bool is_loaded(void) { return loads == 1 && menus == 0 && !main_globals.reset_map && all_is(ON_DISK); }
static bool goes_to_the_menu(void) { return loads == 0 && menus == 1 && told == 1 && !main_globals.reset_map && all_is(IN_THE_GAME); }

static void port_test(void)
{
	limit_seconds(5);

	begin();
	game_state_restore_selected_save(0);
	limit_check(is_loaded(), "a checkpoint comes back");

	begin();
	bad_reads = 2;
	game_state_restore_selected_save(0);
	limit_check(is_loaded(), "a checkpoint that only the third read brings comes back");

	begin();
	game_state_restore_from_core_file("core");
	limit_check(is_loaded(), "a core file comes back");

	begin();
	readable = HALF;
	game_state_restore_selected_save(0);
	limit_check(goes_to_the_menu(), "half a checkpoint leads to the menu and leaves the running game whole");

	begin();
	readable = HALF;
	game_state_restore_from_core_file("core");
	limit_check(goes_to_the_menu(), "so does half a core file");

	begin();
	bad_reads = 1000000000;
	game_state_restore_selected_save(0);
	limit_check(goes_to_the_menu(), "a checkpoint that no read brings leads to the menu");
}
