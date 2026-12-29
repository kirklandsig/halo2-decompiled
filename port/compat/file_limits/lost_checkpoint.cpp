// Check that the game restores a checkpoint or a core file and retries a checkpoint with the wrong header.
// If all checkpoint reads are short or have the wrong header, or the full core read fails,
// the game must send the player to the menu and leave the running game's body intact.
// After a checkpoint the player also hears why.
// After a core file only the log says it.
// @with src/saves/game_state_cache.cpp

#include "../../../src/saves/game_state_memory.cpp"
#include "../network_limits/limits.h"
#include "game_state_test.h"

enum { ON_DISK = 0x07070707, HALF = k_game_state_size / 2, READS_BEYOND_TIMEOUT = 1000000000 };

static s_saved_state_header on_disk;                  /* the header that the file holds */
static dword readable;                          /* so many of the file's bytes can be read */
static long bad_reads;                          /* so many reads bring another header first */
static long menus;

void network_session_manager_reset(void) {}
void __stdcall main_menu_request(long) { menus++; }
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
		((s_saved_state_header *)memory)->map_identifier++;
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

/* Start with a complete checkpoint that matches the running level. */
static void begin(void)
{
	on_disk = *begin_level();
	readable = k_game_state_size;
	bad_reads = menus = 0;
	main_globals.reset_map = false;
	g_game_state_globals.has_selected_save = true;
	g_game_state_globals.saved_headers[0] = on_disk;
	g_game_state_cache.memory = (dword)game;
	g_game_state_cache.size = k_game_state_size;
	g_game_state_cache.slot_valid[0] = true;
}

static bool is_loaded(void)
{
	return loads == 1 && menus == 0 && !main_globals.reset_map && body_is_filled_with(ON_DISK);
}

static bool goes_to_the_menu(void)
{
	return loads == 0 && menus == 1 && !main_globals.reset_map && body_is_filled_with(IN_THE_GAME);
}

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
	limit_check(goes_to_the_menu() && player_told == 1, "half a checkpoint leads to the menu and leaves the running game whole");

	begin();
	readable = HALF;
	game_state_restore_from_core_file("core");
	limit_check(goes_to_the_menu() && reports == 1, "so does half a core file");

	begin();
	/* Without GAME_BUILD the game retries until the header matches or the test times out. */
	bad_reads = READS_BEYOND_TIMEOUT;
	game_state_restore_selected_save(0);
	limit_check(goes_to_the_menu() && player_told == 1, "a checkpoint that no read brings leads to the menu");
}
