/* port/runtime/drives_test.cpp: Tests how the runtime handles drive failures
   and what it keeps or removes from earlier runs at startup (drives.c).
   Start at main to see which test each mode runs. In a_start, follow
   the checks on map copies, saved games and locks on drive folders.

   The tests use the game's own file and save calls. This program checks
   what they return and what they leave on disk. test.py reads the messages
   on standard error. drives_line_checks in output_checks.py checks what
   the runtime tells the player.

   output_checks.py makes these folders under HALO2_PORT_ROOT before the run:
   "full", whose files are links to a device that is always full, "forbidden",
   which the test user may not write in, "held", with a link into a folder
   the user cannot enter, and "failing", with a file that fails on a read.
   In the default Linux run test.py adds "unlisted", which this user may not list.

   HALO2_PORT_TEST_MODE:
   - unset or empty: the game starts with working folders, then the test
     tries the drive failures in the_reasons;
   - small: the start with the folder of n: on a disk too small for its
     copies of the maps; small-both: with the folders of z: and n: there;
   - second: the start while another copy has the folder of z: the program
     ends with status 2; second-saves, second-maps: the same with the folder
     of u: and n: respectively;
   - one-folder: z:, n: and u: in one folder, which is no second copy;
   - keep: the start with HALO2_PORT_KEEP_COPIES set;
   - ending: the start while another copy that holds the folder of z: is
     still ending. The program waits for it and goes on;
   - look: with HALO2_PORT_DATA_CHECK set the look is made before main;
   - room, room-now, room-forbidden, room-away, room-many: the game asks for
     the console's page for making room for its saves, which ends the program:
     with less room on the disk of u: than it wants, with enough of it, with
     a folder it may not write in, with one that is not there and cannot be
     made, and as it does when it has as many saves as it can list. */

#include "test.h"
#include "test_root.h"
#include "host_paths.h"

extern "C" char *__cdecl getenv(const char *name);
extern "C" void __stdcall OutputDebugStringA(const char *text);
extern "C" int __cdecl fflush(void *stream);
extern "C" int __cdecl atexit(void (__cdecl *function)(void));
#ifdef __ELF__
extern "C" int __cdecl open(const char *path, int flags, ...);
extern "C" int __cdecl flock(int file, int how);
extern "C" int __cdecl close(int file);
#else
#define chmod port_host_chmod
extern "C" int __cdecl _sopen(const char *path, int flags, int sharing, ...);
extern "C" int __cdecl _close(int file);
#endif
extern "C" int __cdecl chmod(const char *path, unsigned int mode);

static char g_root[600];
static bool g_player_told, g_watch_trials;
static char g_trial[1100];

/* The linker's --wrap option (/WRAP on Windows) sends the runtime's calls of
   port_player_say_end and unlink (port_host_unlink on Windows) to the
   __wrap_ functions below. Each notes something for the test, then makes
   the real call. The first notes that the player has been told why the
   program ends. The second checks, while g_watch_trials is set, that two
   write trials in a row use different file names. */
extern "C" void __cdecl __real_port_player_say_end(const char *prefix, const char *text);
extern "C" void __cdecl __wrap_port_player_say_end(const char *prefix, const char *text)
{
	g_player_told = true;
	__real_port_player_say_end(prefix, text);
}

static void __cdecl second_ended()
{
	TEST_CHECK("XMountSecondaryUtilityDrive", "the warning reaches the player before exit", g_player_told);
}

#ifdef __ELF__
#define HOST_UNLINK(prefix) prefix##unlink
#else
#define HOST_UNLINK(prefix) prefix##port_host_unlink
#endif
extern "C" char *__cdecl strstr(const char *text, const char *part);
extern "C" int __cdecl HOST_UNLINK(__real_)(const char *path);
extern "C" int __cdecl HOST_UNLINK(__wrap_)(const char *path)
{
	if (g_watch_trials && strstr(path, "/port~trial-"))
	{
		if (*g_trial)
			TEST_CHECK("XMountSecondaryUtilityDrive", "two trials can run side by side", !test_same(g_trial, path));
		test_copy(g_trial, path);
	}
	return HOST_UNLINK(__real_)(path);
}

/* Tries to lock a drive's folder as another copy of the game would.
   Returns true if it acquires the lock. The caller can release it by
   closing *lock. Linux locks the folder itself. Windows opens a file
   in it that nobody else may open. */
static bool other_copy_takes(const char *drive, int *lock)
{
	char folder[1100];
	port_host_path(drive, folder, sizeof(folder));
#ifdef __ELF__
#ifdef __arm__
	*lock = open(folder, 0x4000 /* a folder */);
#else
	*lock = open(folder, 0x10000 /* a folder */);
#endif
	if (*lock >= 0 && flock(*lock, 2 | 4 /* alone, no wait */) == 0)
		return true;
	close(*lock);
	return false;
#else
	test_copy(folder + test_length(folder), "/port~saves.lock");
	*lock = _sopen(folder, 0x8000 | 0x100 | 0x40 | 2 /* bytes, made, goes at the close, both ways */, 0x10 /* no one else */, 0600);
	return *lock >= 0;
#endif
}

/* puts a drive on a folder under the root, made or not */
static void put(const char *variable, const char *name)
{
	char path[700];
	test_copy(path, g_root);
	test_copy(path + test_length(path), "/");
	test_copy(path + test_length(path), name);
	setenv(variable, path, 1);
}

/* Returns true if the search finds no file from the startup write test
   or if the search cannot start. Startup tries to write in each folder
   and must remove the file afterward. */
static bool is_empty_of_trials(const char *names)
{
	WIN32_FIND_DATA found;
	HANDLE find = FindFirstFileA(names, &found);
	bool empty = true;
	if (find == INVALID_HANDLE_VALUE)
		return true;
	do
		if (found.cFileName[4] == '~' && found.cFileName[5] == 't') /* port~trial-PID-NUMBER.tmp */
			empty = false;
	while (FindNextFileA(find, &found));
	CloseHandle(find);
	return empty;
}

/* another copy that ends a second from now */
static DWORD WINAPI end_other_copy(void *lock)
{
	Sleep(1000);
#ifdef __ELF__
	close(*(int *)lock);
#else
	_close(*(int *)lock);
#endif
	return 0;
}

static bool is_there(const char *path)
{
	return GetFileAttributesA(path) != 0xFFFFFFFF;
}

/* what an earlier start may have left on the utility drives: the copy of the
   menu's map, which loses only its header unless keep mode is set, and
   files that stay whatever the start does */
static const char g_menu_copy[] = "n:\\cache002.map";
enum { MENU_COPY_HEADER = 0x800, MENU_COPY_SIZE = 0x1800 };
static const char *const g_others[] = {"z:\\cache000.map", "z:\\cache001.map", "z:\\cache002.map", "z:\\preferences.dat",
	"n:\\cache000.map", "n:\\cache003.map", "n:\\cache004.map", "n:\\cache005.map", "n:\\savegame0.bin", "n:\\my notes.txt"};

/* copies with a header: of the same map as in the player's folder,
   of one that has another date there now, and of one that is not there */
enum { HEADER_PATH = 0x20, HEADER_USED = 0x14c, HEADER_DATE = 0x178 };
enum { HEADER_TERMINATORS = 2 }; /* put_header ends both the signature and the map path with zero. */
static const struct
{
	const char *copy, *map;
	bool map_exists, different_date, keep_header;
	const char *check;
} g_map_copy_cases[] = {
	{"n:\\cache003.map", "d:\\maps\\Same.map", true, false, true, "a copy of the player's own map stays"},
	{"n:\\cache004.map", "d:\\maps\\other.map", true, true, false, "a copy of another map than the player has now loses its header"},
	{"z:\\cache001.map", "d:\\maps\\none.map", false, false, true, "a copy whose map is not there stays"}};

/* Replace a console file and return true if the entire buffer was written. */
static bool write_console_file(const char *path, const char *bytes, DWORD size)
{
	DWORD count = 0;
	HANDLE file = test_open(path, GENERIC_WRITE, CREATE_ALWAYS);
	const bool good = file != INVALID_HANDLE_VALUE && WriteFile(file, bytes, size, &count, NULL) && count == size;
	CloseHandle(file);
	return good;
}

static bool put_header(const char *path, const char *map, char used, char date)
{
	static char bytes[MENU_COPY_SIZE];
	test_fill(bytes, 'b', sizeof(bytes));
	test_copy(bytes, "daeh");
	test_copy(bytes + HEADER_PATH, map);
	bytes[HEADER_USED] = used;
	bytes[HEADER_DATE] = date;
	return write_console_file(path, bytes, sizeof(bytes));
}

static void an_earlier_start()
{
	static char copy[MENU_COPY_SIZE];
	char path[1100];
	test_fill(copy, 'm', sizeof(copy));
	bool good = write_console_file(g_menu_copy, copy, sizeof(copy));
	port_host_path(g_menu_copy, path, sizeof(path));
	good = chmod(path, 0400) == 0 && good; /* as from a backup */
	for (unsigned i = 0; i < sizeof(g_others) / sizeof(g_others[0]); i++)
		good = write_console_file(g_others[i], "left", 4) && good;
	CreateDirectoryA("d:\\maps", NULL);
	for (const auto &sample : g_map_copy_cases)
	{
		good = put_header(sample.copy, sample.map, 'u', 'd') && good;
		if (sample.map_exists)
			good = put_header(sample.map, "", 0, sample.different_date ? 'e' : 'd') && good;
	}
	TEST_CHECK("XMountSecondaryUtilityDrive", "(an earlier start's files are there)", good);
}

static void check_map_copies_and_other_files(bool keep)
{
	static char copy[MENU_COPY_SIZE + 1];
	unsigned stay = 0, zeros = 0, kept = 0;
	DWORD count = 0;
	HANDLE file = test_open(g_menu_copy, GENERIC_READ, OPEN_EXISTING);
	ReadFile(file, copy, sizeof(copy), &count, NULL);
	CloseHandle(file);
	for (unsigned i = 0; i < count; i++)
	{
		zeros += i < MENU_COPY_HEADER && copy[i] == 0;
		kept += copy[i] == 'm';
	}
	for (unsigned i = 0; i < sizeof(g_others) / sizeof(g_others[0]); i++)
		stay += is_there(g_others[i]);
	if (keep)
		TEST_CHECK("XMountSecondaryUtilityDrive", "keeps the copy of the menu's map where a setting asks for it",
			count == MENU_COPY_SIZE && kept == MENU_COPY_SIZE);
	else
		/* The first unexpected slot length makes the game delete the later slots. */
		TEST_CHECK("XMountSecondaryUtilityDrive", "takes the header off the copy of the menu's map, and leaves its length",
			count == MENU_COPY_SIZE && zeros == MENU_COPY_HEADER && kept == MENU_COPY_SIZE - MENU_COPY_HEADER);
	for (const auto &sample : g_map_copy_cases)
	{
		file = test_open(sample.copy, GENERIC_READ, OPEN_EXISTING);
		ReadFile(file, copy, sizeof(copy), &count, NULL);
		CloseHandle(file);
		zeros = 0;
		for (unsigned at = 0; at < MENU_COPY_HEADER; at++)
			zeros += copy[at] == 0;
		TEST_CHECK("XMountSecondaryUtilityDrive", sample.check, count == MENU_COPY_SIZE && copy[MENU_COPY_HEADER] == 'b' &&
			(sample.keep_header ? copy[0] == 'd' && copy[HEADER_USED] == 'u' && zeros == HEADER_TERMINATORS : zeros == MENU_COPY_HEADER));
	}
	TEST_CHECK("XMountSecondaryUtilityDrive", "leaves the first drive's files, and the second one's others",
		stay == sizeof(g_others) / sizeof(g_others[0]));
}

/* Checks which of the saved games on u: the start has taken away and which
   it has left. make_drives_folders in output_checks.py makes them before
   the start and says what each number stands for. */
static void the_saves()
{
	TEST_CHECK("XMountSecondaryUtilityDrive", "takes away a save with a name and no file, and one with neither",
		!is_there("u:\\00000001") && !is_there("u:\\00000002"));
	TEST_CHECK("XMountSecondaryUtilityDrive", "takes away an old save with a file of zeros, and a new name's copy of a campaign",
		!is_there("u:\\0000000A") && !is_there("u:\\0000000B"));
	TEST_CHECK("XMountSecondaryUtilityDrive", "leaves a campaign that no other save has",
		is_there("u:\\0000000C\\savename.port") && is_there("u:\\0000000C\\auxilary.bin"));
	TEST_CHECK("XMountSecondaryUtilityDrive", "leaves a save with a file as it was",
		is_there("u:\\00000003\\savename.port") && is_there("u:\\00000003\\profile"));
	TEST_CHECK("XMountSecondaryUtilityDrive", "leaves a save that another program may be making just now",
		is_there("u:\\00000004\\savename.port"));
	TEST_CHECK("XMountSecondaryUtilityDrive", "leaves a save whose files may still be on their way from another PC",
		is_there("u:\\00000006\\savename.port") && is_there("u:\\00000007\\profile"));
	TEST_CHECK("XMountSecondaryUtilityDrive", "takes away an old save with a picture and empty files alone",
		!is_there("u:\\00000008"));
	TEST_CHECK("XMountSecondaryUtilityDrive", "leaves an old one with a byte in one of its files",
		is_there("u:\\00000009\\savename.port") && is_there("u:\\00000009\\profile") && is_there("u:\\00000009\\other"));
	TEST_CHECK("XMountSecondaryUtilityDrive", "leaves what is no save's folder",
		is_there("u:\\Halo\\savename.port") && is_there("u:\\00000005"));
}

/* Checks that a missing map and a folder that already exists give the
   usual errors. Neither failure should produce a drive warning. */
static void no_fault_of_a_disk()
{
	TEST_CHECK("CreateFileA", "a missing map fails as a missing file", test_open("d:\\none.map", GENERIC_READ, OPEN_EXISTING) ==
		INVALID_HANDLE_VALUE && GetLastError() == ERROR_FILE_NOT_FOUND);
	CreateDirectoryA("z:\\twice", NULL);
	TEST_CHECK("CreateDirectoryA", "a folder that exists fails", CreateDirectoryA("z:\\twice", NULL) == 0);
}

/* a full disk: a copy of a map, a saved game */
static void a_full_disk()
{
	char block[64];
	DWORD count;
	HANDLE file;
	test_fill(block, 7, sizeof(block));
	put("HALO2_PORT_DRIVE_N", "full");
	file = test_open("n:\\cache004.map", GENERIC_READ | GENERIC_WRITE, OPEN_EXISTING);
	TEST_CHECK("CreateFileA", "opens a file on a full disk", file != INVALID_HANDLE_VALUE);
	SetLastError(ERROR_SUCCESS);
	TEST_CHECK("WriteFile", "fails on a full disk, with a reason and no bytes counted",
		WriteFile(file, block, sizeof(block), &count, NULL) == 0 && count == 0 && GetLastError() != ERROR_SUCCESS);
	TEST_CHECK("WriteFile", "fails again there", WriteFile(file, block, sizeof(block), &count, NULL) == 0 && count == 0);
	CloseHandle(file);
	put("HALO2_PORT_DRIVE_U", "full");
	file = test_open("u:\\profile", GENERIC_WRITE, OPEN_EXISTING);
	TEST_CHECK("WriteFile", "fails for a profile on a full disk", WriteFile(file, block, sizeof(block), &count, NULL) == 0);
	CloseHandle(file);
}

/* a folder that may not be written in: a copy of a map, a profile */
static void a_forbidden_folder()
{
	char path[100];
	put("HALO2_PORT_DRIVE_N", "forbidden");
	TEST_CHECK("CreateFileA", "fails as access denied where nothing may be written",
		test_open("n:\\cache005.map", GENERIC_WRITE, OPEN_ALWAYS) == INVALID_HANDLE_VALUE &&
		GetLastError() == ERROR_ACCESS_DENIED);
	put("HALO2_PORT_DRIVE_U", "forbidden");
	TEST_CHECK("XCreateSaveGame", "fails where nothing may be written",
		XCreateSaveGame("u:\\", L"Player", CREATE_NEW, 0, path, sizeof(path)) != ERROR_SUCCESS);
	/* one file only: others can be made beside it */
	put("HALO2_PORT_DRIVE_N", "held");
	TEST_CHECK("CreateFileA", "fails for a file that is held", test_open("n:\\cache003.map", GENERIC_WRITE, OPEN_EXISTING) ==
		INVALID_HANDLE_VALUE);
}

#ifdef __ELF__
/* a folder that the user has no right to list: to the game it has no saves.
   Not under Wine, which says of such a folder that it is not there, where
   Windows says that the right is missing */
static void an_unlisted_folder()
{
	XGAME_FIND_DATA found;
	put("HALO2_PORT_DRIVE_U", "unlisted");
	TEST_CHECK("XFindFirstSaveGame", "finds no save in a folder that cannot be listed",
		XFindFirstSaveGame("u:\\", &found) == INVALID_HANDLE_VALUE && GetLastError() == ERROR_FILE_NOT_FOUND);
}
#endif

/* Tests a disk read that fails before it returns any bytes.
   The file links to the program's own memory. The read starts at address 0. */
static void a_failing_disk()
{
	char block[64];
	DWORD count;
	HANDLE file;
	put("HALO2_PORT_DRIVE_D", "failing");
	file = test_open("d:\\a.map", GENERIC_READ, OPEN_EXISTING);
	TEST_CHECK("ReadFile", "fails on a disk that fails, with no bytes counted",
		file != INVALID_HANDLE_VALUE && ReadFile(file, block, sizeof(block), &count, NULL) == 0 && count == 0);
	CloseHandle(file);
}

/* the player's folder on a drive that is unplugged: it was there and has gone */
static void the_players_folder_goes()
{
	HANDLE file;
	put("HALO2_PORT_DRIVE_D", "copy");
	/* The OutputDebugStringA call below writes a line of the test's own.
	   drives_line_checks expects it before any line of the runtime's about
	   this folder: a folder that was never there gets no warning. */
	TEST_CHECK("CreateFileA", "a folder a setting names for d: is not made",
		test_open("d:\\a.map", GENERIC_READ, OPEN_EXISTING) == INVALID_HANDLE_VALUE &&
		GetLastError() == ERROR_PATH_NOT_FOUND && !is_there("p:\\copy"));
	OutputDebugStringA("port runtime: drives: -- the folder is there now\n");
	CreateDirectoryA("p:\\copy", NULL);
	file = test_open("p:\\copy\\a.map", GENERIC_WRITE, CREATE_NEW);
	CloseHandle(file);
	file = test_open("d:\\a.map", GENERIC_READ, OPEN_EXISTING);
	TEST_CHECK("CreateFileA", "opens the player's file", file != INVALID_HANDLE_VALUE);
	CloseHandle(file);
	DeleteFileA("p:\\copy\\a.map");
	RemoveDirectoryA("p:\\copy");
	TEST_CHECK("CreateFileA", "fails once the player's folder has gone", test_open("d:\\a.map", GENERIC_READ, OPEN_EXISTING) ==
		INVALID_HANDLE_VALUE && GetLastError() == ERROR_PATH_NOT_FOUND && !is_there("p:\\copy"));
}

/* and one of the game's own drives, which the runtime makes once and not again */
static void another_folder_goes()
{
	HANDLE file;
	put("HALO2_PORT_DRIVE_U", "stick");
	file = test_open("u:\\profile", GENERIC_WRITE, CREATE_NEW);
	TEST_CHECK("CreateFileA", "a folder for another drive is made", file != INVALID_HANDLE_VALUE && is_there("p:\\stick\\profile"));
	CloseHandle(file);
	DeleteFileA("u:\\profile");
	RemoveDirectoryA("p:\\stick");
	TEST_CHECK("CreateFileA", "a folder that has gone is not made again", test_open("u:\\profile", GENERIC_WRITE, CREATE_NEW) ==
		INVALID_HANDLE_VALUE && !is_there("p:\\stick"));
	CreateDirectoryA("p:\\stick", NULL);
	file = test_open("u:\\profile", GENERIC_WRITE, CREATE_NEW);
	TEST_CHECK("CreateFileA", "goes on once it is back", file != INVALID_HANDLE_VALUE);
	CloseHandle(file);
}

/* Drive failures after a successful startup. */
static void the_reasons()
{
	no_fault_of_a_disk();
	a_full_disk();
	a_forbidden_folder();
#ifdef __ELF__
	an_unlisted_folder();
#endif
	a_failing_disk();
	the_players_folder_goes();
	another_folder_goes();
}

/* the start's lock is the program's own, so a save's making does not wait
   for it */
static void the_own_lock()
{
	char path[100];
	DWORD from = GetTickCount();
	TEST_CHECK("XCreateSaveGame", "makes a save in the folder the program itself has", XCreateSaveGame("u:\\", L"Own lock", CREATE_NEW, 0,
		path, sizeof(path)) == ERROR_SUCCESS);
	XDeleteSaveGame("u:\\", L"Own lock");
	TEST_CHECK("XDeleteSaveGame", "takes it away again, and neither waits", !is_there(path) && GetTickCount() - from < 1000);
}

static void __cdecl room_ended()
{
	printf("PASS XLaunchNewImage the page for making room ends the program\n");
}

/* Requests the dashboard page for making room for saves, as
   xbox_open_system_menu does in src/main/xbox_image_launch.cpp.
   The request gives the drive and the number of 16 KB blocks needed.
   When the game has as many saves as it can list, it leaves both
   parameters at zero. */
static void ask_for_room(const char *mode)
{
	static LAUNCH_DATA data;
	LD_LAUNCH_DASHBOARD *dashboard = (LD_LAUNCH_DASHBOARD *)&data;
	ULARGE_INTEGER available, total, free_bytes;
	const bool known = (GetDiskFreeSpaceExA("u:\\", &available, &total, &free_bytes) != 0) != test_same(mode, "room-away");
	DWORD blocks = 1, count;
	char path[100];
	const bool can_save = !test_same(mode, "room-forbidden") && !test_same(mode, "room-away");
	/* Where the test can save, two saves hold 300,000 bytes of profile data in all. */
	for (int i = 0; i < 2 && can_save; i++)
	{
		static char bytes[150000];
		TEST_CHECK("XCreateSaveGame", "(a save is made)",
			XCreateSaveGame("u:\\", i ? L"One" : L"Two", CREATE_NEW, 0, path, sizeof(path)) == ERROR_SUCCESS);
		test_copy(path + test_length(path), "profile");
		HANDLE file = test_open(path, GENERIC_WRITE, CREATE_NEW);
		TEST_CHECK("WriteFile", "(and its file)", WriteFile(file, bytes, sizeof(bytes), &count, NULL) && count == sizeof(bytes));
		CloseHandle(file);
	}
	if (test_same(mode, "room"))
		blocks = (DWORD)(available.QuadPart >> 14) + 100;
	dashboard->dwReason = XLD_LAUNCH_DASHBOARD_MEMORY;
	if (!test_same(mode, "room-many"))
	{
		dashboard->dwParameter1 = 'u';
		dashboard->dwParameter2 = blocks;
	}
	printf("%s GetDiskFreeSpaceExA (the disk's room is known)\nBLOCKS %lu\n", known ? "PASS" : "FAIL", (unsigned long)blocks);
	atexit(room_ended);
	printf("done %s\n", test_failures ? "with failures" : "ok");
	XLaunchNewImage(NULL, &data);
	printf("FAIL XLaunchNewImage the page for making room returned\n");
}

/* the start while another copy has a drive's folder: it ends the program. test.py looks for the lines before that */
static int a_second_copy(const char *mode)
{
	int lock = -1;
	bool have = other_copy_takes(test_same(mode, "second") ? "z:\\" : test_same(mode, "second-saves") ? "u:\\" : "n:\\", &lock);
	TEST_CHECK("XMountSecondaryUtilityDrive", "(another copy's lock is taken)", have);
	printf("done %s\n", test_failures ? "with failures" : "ok");
	fflush(NULL);
	if (have)
	{
		atexit(second_ended);
		XMountSecondaryUtilityDrive();
	}
	printf("FAIL XMountSecondaryUtilityDrive ends a second copy of the game\n");
	return 1;
}

static void beside_an_ending_copy()
{
	static int lock = -1;
	DWORD from = GetTickCount();
	TEST_CHECK("XMountSecondaryUtilityDrive", "(another copy's lock is taken)", other_copy_takes("z:\\", &lock));
	CloseHandle(CreateThread(NULL, 0x4000, end_other_copy, &lock, 0, NULL));
	XMountSecondaryUtilityDrive();
	TEST_CHECK("XMountSecondaryUtilityDrive", "waits for a copy that is still ending", GetTickCount() - from >= 900);
}

static void only_a_look()
{
	char folder[1024];
	int lock = -1;
	/* (a look at the maps when no copy is named) */
	TEST_CHECK("XMountSecondaryUtilityDrive", "a program that only looks makes no folder for a drive",
		port_host_path("d:\\maps", folder, sizeof(folder)) == 0 && !is_there("p:\\d"));
	TEST_CHECK("XMountSecondaryUtilityDrive", "the look before main leaves the folder free", other_copy_takes("z:\\", &lock));
}

/* Checks that startup locks the drive folders, removes its test files
   and lets the game use its own saves. All modes here except one-folder
   check earlier saves. The default and keep modes also check map copies.
   Only the default mode goes on to test drive warnings. */
static void a_start(const char *mode)
{
	const bool keep = test_same(mode, "keep"), after_another = keep || test_same(mode, "");
	int lock = -1;
	if (after_another)
		an_earlier_start();
	g_watch_trials = test_same(mode, "one-folder");
	XMountSecondaryUtilityDrive();
	g_watch_trials = false;
	if (after_another)
		check_map_copies_and_other_files(keep);
	TEST_CHECK("XMountSecondaryUtilityDrive", "returns, and has the copies' folders for itself",
		!other_copy_takes("z:\\", &lock) && !other_copy_takes("n:\\", &lock));
	TEST_CHECK("XMountSecondaryUtilityDrive", "and the saved games' folder", !other_copy_takes("u:\\", &lock));
	XMountSecondaryUtilityDrive();
	TEST_CHECK("XMountSecondaryUtilityDrive", "may be called again, and leaves no file of its own",
		is_empty_of_trials("z:\\*") && is_empty_of_trials("n:\\*") && is_empty_of_trials("u:\\*"));
	the_own_lock();
	if (!test_same(mode, "one-folder"))
		the_saves();
	if (test_same(mode, ""))
		the_reasons();
}

int main()
{
	test_own_root();
	const char *mode = getenv("HALO2_PORT_TEST_MODE");
	if (!mode)
		mode = "";
	test_copy(g_root, getenv("HALO2_PORT_ROOT"));
	setenv("HALO2_PORT_DRIVE_P", g_root, 1); /* the root itself, to look at what is there */
	if (test_same(mode, "look"))
		TEST_CHECK("XMountSecondaryUtilityDrive", "the look before main makes no folder",
			!is_there("p:\\z") && !is_there("p:\\n"));
	printf("ROOT %s\n", g_root);
	if (test_same(mode, "second") || test_same(mode, "second-saves") || test_same(mode, "second-maps"))
		return a_second_copy(mode);
	if (strncmp(mode, "room", 4) == 0)
	{
		XMountSecondaryUtilityDrive();
		ask_for_room(mode);
		return 1;
	}
	if (test_same(mode, "ending"))
		beside_an_ending_copy();
	else if (test_same(mode, "look"))
		only_a_look();
	else
		a_start(mode);
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
