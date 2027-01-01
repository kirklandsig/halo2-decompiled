/* port/runtime/console_test.cpp: tests of the console calls through the
   game's declarations: the settings (language_from_console_setting's languages,
   console_get_region's regions, video_settings_read's video standard), launch data
   (launch_data_check_demo) and launching (xbox_image_launch.cpp), sections
   (sound_effects_load_image), the floating-point state (exposure_histogram_read_back), saved games
   (saved_game_file_allocate_disk_slot, saved_game_storage_list_files, saved_game_storage_count_directories) and
   save signatures (saved_preferences.cpp, saved_game_file_tasks.cpp). The last check leaves through the dashboard, which
   ends the program, with launch data for the online menu as
   xbox_open_system_menu fills it; the runtime's line about it on the standard
   error is output_checks.py's to check.

   Start at main for the order of the tests. The tests on u: create, list,
   delete and order saves. Those on w: run out of open files or have two
   threads ask for the same save. Those on v: check incomplete saves, file
   locks, name lengths and a simulated second copy of the game.
   Several tests on v: use the save that the preceding test leaves behind. */

#include "test.h"
#include "test_root.h"
#include "campaign_players.h"
#include "split_screen_detail.h"
#include "game_notes.h"

/* setenv is test.h's */
extern "C" int __cdecl atexit(void (__cdecl *function)(void));

#ifndef __ELF__
extern "C" void *__cdecl port_host_dlopen(const char *name, int flags);
extern "C" void *__cdecl port_host_dlsym(void *library, const char *name);
#endif

/* the game declares this itself (profile_selection_callbacks.cpp) */
extern "C" unsigned long __stdcall XGetAutoLogonFlag(void);
extern "C" void __stdcall OutputDebugStringA(const char *text);

static void __cdecl dashboard_reached(void)
{
	printf("PASS XLaunchNewImage NULL (the dashboard) ends the program\n");
}

static bool same_wide(const WCHAR *a, const WCHAR *b)
{
	while (*a && *a == *b)
	{
		a++;
		b++;
	}
	return *a == *b;
}

static bool ends_with_backslash(const char *text)
{
	unsigned long length = test_length(text);
	return length && text[length - 1] == '\\';
}

static bool starts_with(const char *text, const char *prefix)
{
	while (*prefix)
		if (*text++ != *prefix++)
			return false;
	return true;
}

/* Checks the language the game gets when no environment variable names one.
   Linux defaults to English. Windows normally sets no language variable,
   so the game uses the user's Windows display language if it supports it.
   Otherwise it uses English. test.py includes a run under Wine with a German locale. */
static void host_language_check()
{
#ifdef __ELF__
	TEST_CHECK("XGetLanguage", "English when no variable names a language", XGetLanguage() == 1);
#else
	enum { windows_primary_language_mask = 0x3ff };
	static const struct { unsigned short primary; DWORD console; } languages[] = {
		{0x11, 2}, /* Japanese */
		{0x07, 3}, /* German */
		{0x0c, 4}, /* French */
		{0x0a, 5}, /* Spanish */
		{0x10, 6}, /* Italian */
		{0x12, 7}, /* Korean */
		{0x04, 8}, /* Chinese */
		{0x16, 9}  /* Portuguese */
	};
	unsigned short (__stdcall *of_windows)(void);
	*(void **)&of_windows = port_host_dlsym(port_host_dlopen("kernel32.dll", 2), "GetUserDefaultUILanguage");
	DWORD want = 1; /* English */
	unsigned short number = of_windows ? of_windows() : 0;
	for (const auto &language : languages)
		if ((number & windows_primary_language_mask) == language.primary)
			want = language.console;
	printf("NOTE XGetLanguage: this Windows speaks %04x, the game is told %lu\n", number, XGetLanguage());
	TEST_CHECK("XGetLanguage", "the language of the user's Windows when no variable names one", number && XGetLanguage() == want);
#endif
}

static bool sign(DWORD flags, const char *first, unsigned long first_size, const char *second, unsigned long second_size,
	XCALCSIG_SIGNATURE *signature)
{
	HANDLE handle = XCalculateSignatureBegin(flags);
	if (handle == INVALID_HANDLE_VALUE)
		return false;
	if (XCalculateSignatureUpdate(handle, (const BYTE *)first, first_size) != ERROR_SUCCESS)
		return false;
	if (second_size && XCalculateSignatureUpdate(handle, (const BYTE *)second, second_size) != ERROR_SUCCESS)
		return false;
	return XCalculateSignatureEnd(handle, signature) == ERROR_SUCCESS;
}

/* Counts the names that match the pattern, excluding those beginning with a dot. */
static long count_names(const char *pattern)
{
	WIN32_FIND_DATA found;
	long count = 0;
	HANDLE find = FindFirstFileA(pattern, &found);
	if (find == INVALID_HANDLE_VALUE)
		return 0;
	do
		count += found.cFileName[0] != '.';
	while (FindNextFileA(find, &found));
	CloseHandle(find);
	return count;
}

static const WCHAR first_name[] = {'F', 'i', 'r', 's', 't', 0}, second_name[] = {'S', 'e', 'c', 'o', 'n', 'd', 0};

/* two threads that open one save, or make it, at the same moment */
struct save_call
{
	HANDLE go;
	const WCHAR *name;
	char path[64];
	DWORD result;
};

static unsigned long __stdcall save_thread(void *parameter)
{
	save_call *call = (save_call *)parameter;
	WaitForSingleObject(call->go, INFINITE);
	call->result = XCreateSaveGame("w:\\", call->name, OPEN_ALWAYS, 0, call->path, sizeof(call->path));
	return 0;
}

static void make_empty(const char *path)
{
	CloseHandle(test_open(path, GENERIC_WRITE, CREATE_ALWAYS, 0));
}

/* saves that cannot be made whole, and one made by two threads */
static void saves_half_way()
{
	/* Filling handles.c's table can still leave host files available for a save. */
	enum { runtime_handle_limit = 4096, attempts = 9000 };
	static HANDLE held[attempts];
	char path[64], again[64];
	long made;
	bool refused;
	CreateDirectoryA("w:\\", NULL);
	make_empty("z:\\held.bin");
	TEST_CHECK("XCreateSaveGame", "a directory too long for the caller's buffer: refused, and no save made",
		XCreateSaveGame("w:\\", first_name, CREATE_NEW, 0, path, 6) != ERROR_SUCCESS && count_names("w:\\*") == 0);
	for (long way = 0; way < 2; way++)
	{
		/* with no save there, and then with one of that name there */
		test_few_files(true);
		for (made = 0; made < attempts; made++)
			if ((held[made] = test_open("z:\\held.bin", GENERIC_READ, OPEN_EXISTING, 0)) == INVALID_HANDLE_VALUE)
				break;
		refused = made < attempts && XCreateSaveGame("w:\\", first_name, OPEN_ALWAYS, 0, again, sizeof(again)) != ERROR_SUCCESS;
		for (long i = 0; i < made; i++)
			CloseHandle(held[i]);
		test_few_files(false);
		if (way)
			TEST_CHECK("XCreateSaveGame", "with no room for another open file does not take a save for missing and make a second",
				(refused || made == runtime_handle_limit) && count_names("w:\\*") == 1);
		else
			TEST_CHECK("XCreateSaveGame", "with no room for another open file makes no half of a save",
				(refused || made == runtime_handle_limit) && count_names("w:\\*") == (refused ? 0 : 1) &&
				XCreateSaveGame("w:\\", first_name, OPEN_ALWAYS, 0, path, sizeof(path)) == ERROR_SUCCESS && count_names("w:\\*") == 1);
	}
	bool one = true;
	for (long round = 0; round < 40; round++)
	{
		static save_call calls[2];
		HANDLE threads[2], go = CreateSemaphoreA(NULL, 0, 2, NULL);
		for (long i = 0; i < 2; i++)
		{
			calls[i].go = go;
			calls[i].name = second_name;
			calls[i].result = 1;
			threads[i] = CreateThread(NULL, 0, save_thread, &calls[i], 0, NULL);
		}
		ReleaseSemaphore(go, 2, NULL);
		for (long i = 0; i < 2; i++)
		{
			WaitForSingleObject(threads[i], INFINITE);
			CloseHandle(threads[i]);
		}
		CloseHandle(go);
		one = one && calls[0].result == ERROR_SUCCESS && calls[1].result == ERROR_SUCCESS && test_same(calls[0].path, calls[1].path) &&
			count_names("w:\\*") == 2;
		XDeleteSaveGame("w:\\", second_name);
	}
	TEST_CHECK("XCreateSaveGame", "two threads that ask for one new save get the same one (40 times)", one);
	XDeleteSaveGame("w:\\", first_name);
	TEST_CHECK("XDeleteSaveGame", "leaves nothing of them", count_names("w:\\*") == 0);
	DeleteFileA("z:\\held.bin");
}

/* another program's hold on a file of a save in v: (a virus scanner, a
   backup). Windows has such a hold, taken here with the C library's own
   open. On Linux the test's unlink and rename refuse that name or the
   file loses its permissions. The host path of the drive is the runtime's */
extern "C" char *__cdecl getenv(const char *name);
static char held_path[1200];
#ifdef __ELF__
static bool held_from_delete;
static long flushes;
static int flush_error; /* what the next one fails with */
extern "C" int __cdecl unlinkat(int folder, const char *path, int flags);
extern "C" int __cdecl chmod(const char *path, unsigned int mode);
extern "C" int __cdecl symlink(const char *aim, const char *path);
extern "C" int __cdecl fdatasync(int file);
/* the runtime's calls of these come here: a program's own come before
   the C library's */
extern "C" int __cdecl unlink(const char *path)
{
	if (held_from_delete && test_same(path, held_path))
	{
		host_errno() = 13; /* EACCES */
		return -1;
	}
	return unlinkat(-100 /* the current folder */, path, 0);
}
extern "C" int __cdecl renameat(int from_folder, const char *from, int to_folder, const char *to);
extern "C" int __cdecl rename(const char *from, const char *to)
{
	if (held_from_delete && test_same(from, held_path))
	{
		host_errno() = 13;
		return -1;
	}
	return renameat(-100, from, -100, to);
}
extern "C" int __cdecl fsync(int file)
{
	flushes++;
	if (flush_error)
	{
		host_errno() = flush_error;
		flush_error = 0;
		return -1;
	}
	return fdatasync(file);
}
#else
static int held_file = -1;
extern "C" int __cdecl _sopen(const char *path, int flags, int sharing, ...);
extern "C" int __cdecl _close(int file);
#endif

/* On Linux the test's own read simulates a disk that cannot give a file's bytes. */
#ifdef __ELF__
static int read_error;
#ifdef PORT_ARM64_32
/* The test replaces Linux read itself. Both the vector and a negative
   return value have to reach the host at their full width. */
struct read_piece { unsigned long long data, size; };
extern "C" long long __cdecl readv(int file, const read_piece *pieces, int count);
extern "C" long long __cdecl read(int file, void *data, unsigned long long size)
{
	read_piece piece = {(unsigned long)data, size};
#else
struct read_piece
{
	void *data;
	unsigned long size;
};
extern "C" long __cdecl readv(int file, const read_piece *pieces, int count);
extern "C" long __cdecl read(int file, void *data, unsigned long size)
{
	read_piece piece = {data, size};
#endif
	if (read_error)
	{
		host_errno() = read_error;
		return -1;
	}
	return readv(file, &piece, 1);
}
#endif

/* Holds the file NAME in a folder of v: as another program would, until let_go.
   With FROM_READING the file cannot be read. Without it the file can be read,
   but not deleted or renamed. Returns true if the hold is in place. */
static bool hold_file(const char *folder, const char *name, bool from_reading)
{
	test_copy(held_path, getenv("HALO2_PORT_ROOT"));
	test_copy(held_path + test_length(held_path), "/v/");
	test_copy(held_path + test_length(held_path), folder);
	test_copy(held_path + test_length(held_path), "/");
	test_copy(held_path + test_length(held_path), name);
#ifdef __ELF__
	held_from_delete = !from_reading;
	return !from_reading || chmod(held_path, 0) == 0;
#else
	held_file = _sopen(held_path, 0x8000 /* bytes */, from_reading ? 0x10 /* no one else */ : 0x40 /* all but deletes */);
	return held_file >= 0;
#endif
}

static void let_go()
{
#ifdef __ELF__
	if (!held_from_delete)
		chmod(held_path, 0600);
	held_from_delete = false;
#else
	if (held_file >= 0)
		_close(held_file);
	held_file = -1;
#endif
}

static bool is_there(const char *path)
{
	return GetFileAttributesA(path) != 0xFFFFFFFF;
}

/* Visit each save in search order and return the count, or zero if the search cannot start.
   The caller can still inspect the last save in data after the search closes. */
template <class Visitor> static long visit_saves(const char *drive, XGAME_FIND_DATA *data, Visitor visit)
{
	HANDLE find = XFindFirstSaveGame(drive, data);
	if (find == INVALID_HANDLE_VALUE)
		return 0;
	long count = 0;
	do
	{
		visit(*data, count);
		count++;
	} while (XFindNextSaveGame(find, data));
	XFindClose(find);
	return count;
}

static long count_saves(XGAME_FIND_DATA *data)
{
	return visit_saves("v:\\", data, [](const XGAME_FIND_DATA &, long) {});
}

/* Simulate another copy of the game working on a save on v: by taking
   the same lock the runtime takes. Linux locks the folder itself.
   Windows opens a file in it that nobody else may open.
   other_copy_begins returns true if it gets the lock. other_copy_ends
   releases it, either directly or after a thread sleeps for the requested
   number of milliseconds. */
#ifdef __ELF__
extern "C" int __cdecl open(const char *path, int flags, ...);
extern "C" int __cdecl flock(int file, int how);
extern "C" int __cdecl close(int file);
#endif
static int other_lock;

static bool other_copy_begins()
{
	char path[1100];
	test_copy(path, getenv("HALO2_PORT_ROOT"));
	test_copy(path + test_length(path), "/v");
#ifdef __ELF__
#ifdef __arm__
	other_lock = open(path, 0x4000 /* a folder */);
#else
	other_lock = open(path, 0x10000 /* a folder */);
#endif
	return other_lock >= 0 && flock(other_lock, 2 | 4 /* alone, no wait */) == 0;
#else
	test_copy(path + test_length(path), "/port~saves.lock");
	other_lock = _sopen(path, 0x8000 | 0x100 | 2 /* bytes, made, both ways */, 0x10 /* no one else */, 0600);
	return other_lock >= 0;
#endif
}

static void other_copy_ends()
{
#ifdef __ELF__
	close(other_lock);
#else
	_close(other_lock);
#endif
}

static unsigned long __stdcall other_copy_thread(void *parameter)
{
	Sleep((DWORD)parameter);
	other_copy_ends();
	return 0;
}

/* Return how many milliseconds the supplied call takes while another copy
   holds the save folder lock. A thread releases the lock after 300 ms.
   If the test cannot take the lock, return -1 without making the call. */
static long beside_other_copy(void (*call)())
{
	if (!other_copy_begins())
		return -1;
	HANDLE thread = CreateThread(NULL, 0, other_copy_thread, (void *)300, 0, NULL);
	DWORD start = GetTickCount();
	call();
	long took = (long)(GetTickCount() - start);
	WaitForSingleObject(thread, INFINITE);
	CloseHandle(thread);
	return took;
}

static XGAME_FIND_DATA beside_data;
static DWORD beside_result;
static long beside_count;
static char beside_path[64];

static void make_second()
{
	beside_result = XCreateSaveGame("v:\\", second_name, CREATE_NEW, 0, beside_path, sizeof(beside_path));
}

static void count_all()
{
	beside_count = count_saves(&beside_data);
}

static void delete_second()
{
	XDeleteSaveGame("v:\\", second_name);
}

enum { minimum_release_wait_ms = 250, minimum_timeout_ms = 1900, maximum_timeout_ms = 10000 };

/* Whether a call of so many milliseconds waited until the other copy let the lock go, which it does after 300 ms. One that
   went on at once is shorter, and one that gave up waiting took two seconds. */
static bool waited(long call_ms)
{
	return call_ms >= minimum_release_wait_ms && call_ms < minimum_timeout_ms;
}

/* Checks that creating, listing and deleting saves wait for another copy
   of the game to release the drive folder. Creation proceeds after two
   seconds if the other copy keeps the lock. On Linux, a read error must
   prevent a second save with the same name. */
static void saves_of_two_copies()
{
	char again[64];
	DWORD start;
	long before = count_names("v:\\*"), saves = count_saves(&beside_data), took;
	bool held;
	took = beside_other_copy(make_second);
	TEST_CHECK("XCreateSaveGame", "waits while another copy of the game is at a save", waited(took) &&
		beside_result == ERROR_SUCCESS && is_there(beside_path));
	took = beside_other_copy(count_all);
	TEST_CHECK("XFindFirstSaveGame", "waits too", waited(took) && beside_count == saves + 1);
	took = beside_other_copy(delete_second);
	TEST_CHECK("XDeleteSaveGame", "waits too", waited(took) && count_saves(&beside_data) == saves);
	/* one that was stopped in the middle, and keeps its lock */
	held = other_copy_begins();
	start = GetTickCount();
	make_second();
	took = (long)(GetTickCount() - start);
	other_copy_ends();
	TEST_CHECK("XCreateSaveGame", "goes on after two seconds beside a copy that has stopped",
		held && took >= minimum_timeout_ms && took < maximum_timeout_ms &&
		beside_result == ERROR_SUCCESS && is_there(beside_path));
	TEST_CHECK("XCreateSaveGame", "finds it again", XCreateSaveGame("v:\\", second_name, OPEN_EXISTING, 0, again, sizeof(again)) ==
		ERROR_SUCCESS && test_same(again, beside_path));
#ifdef __ELF__
	saves = count_names("v:\\*");
	read_error = 5; /* EIO */
	start = GetTickCount();
	TEST_CHECK("XCreateSaveGame", "makes no second save of a name when the disk does not give the first's",
		XCreateSaveGame("v:\\", second_name, OPEN_ALWAYS, 0, again, sizeof(again)) != ERROR_SUCCESS &&
		XCreateSaveGame("v:\\", second_name, CREATE_NEW, 0, again, sizeof(again)) != ERROR_SUCCESS &&
		count_names("v:\\*") == saves);
	TEST_CHECK("XCreateSaveGame", "nor waits then for the drives of the maps' copies, which this program has not used",
		GetTickCount() - start < minimum_timeout_ms);
	read_error = 0;
#endif
	count_saves(&beside_data); /* Starting a search clears the record of the failed creation.
	   Otherwise the runtime treats the delete as the game's cleanup
	   after that failure and protects the existing save. */
	XDeleteSaveGame("v:\\", second_name);
	TEST_CHECK("XDeleteSaveGame", "leaves nothing of it, nor of the lock", count_names("v:\\*") == before);
}

/* the four functions that follow are called one after another: the first save made in v: is
   deleted and made again by the second, then deleted by the last */
static XGAME_FIND_DATA found_save;

/* Checks that a search skips saves with a missing or empty name file.
   An interruption before or during the write can leave either kind.
   The next save must use a new folder and leave both folders alone. */
static void saves_met_half_made()
{
	char path[64];
	CreateDirectoryA("v:\\", NULL);
	CreateDirectoryA("v:\\00000001", NULL);
	CreateDirectoryA("v:\\00000002", NULL);
	make_empty("v:\\00000002\\savename.port");
	TEST_CHECK("XFindFirstSaveGame", "takes a half-made save, with no name or an empty one, for none", count_saves(&found_save) == 0);
#ifdef __ELF__
	flushes = 0;
#endif
	const bool made = XCreateSaveGame("v:\\", first_name, CREATE_NEW, 0, path, sizeof(path)) == ERROR_SUCCESS;
#ifdef __ELF__
	/* the file, the save's folder and the folder of all saves */
	TEST_CHECK("XCreateSaveGame", "has the save's name and its folder on the disk when it returns", flushes == 3);
#endif
	TEST_CHECK("XCreateSaveGame", "makes a save beside half-made ones", made && test_same(path, "v:\\00000003\\") &&
		count_saves(&found_save) == 1 && same_wide(found_save.szSaveGameName, first_name));
#ifdef __ELF__
	char again[64];
	/* a full disk that shows only as the name is flushed; and a file system
	   that has no flush */
	flush_error = 28; /* ENOSPC */
	TEST_CHECK("XCreateSaveGame", "fails, and leaves nothing, when the name does not reach the disk",
		XCreateSaveGame("v:\\", second_name, CREATE_NEW, 0, again, sizeof(again)) != ERROR_SUCCESS && !is_there("v:\\00000004"));
	flush_error = 22; /* EINVAL */
	TEST_CHECK("XCreateSaveGame", "makes a save where a file cannot be flushed",
		XCreateSaveGame("v:\\", second_name, CREATE_NEW, 0, again, sizeof(again)) == ERROR_SUCCESS && test_same(again, "v:\\00000004\\"));
	XDeleteSaveGame("v:\\", second_name);
#endif
}

/* Checks two deletes while another program holds a file of the save. If the
   name file is held, the whole save stays. If another file is held, the save
   is gone and its name is free. A delete is seen whole or not at all. */
static void deletes_beside_a_hold()
{
	char path[64], again[64];
	bool held;
	make_empty("v:\\00000003\\savegame.bin");
	held = hold_file("00000003", "savename.port", false);
	OutputDebugStringA("a delete that fails begins\n"); /* (output_checks.py: the player is told why) */
	XDeleteSaveGame("v:\\", first_name);
	OutputDebugStringA("a delete that fails is over\n");
	let_go();
	TEST_CHECK("XDeleteSaveGame", "that cannot take the save's name away leaves the whole save", held &&
		is_there("v:\\00000003\\savegame.bin") &&
		XCreateSaveGame("v:\\", first_name, OPEN_EXISTING, 0, again, sizeof(again)) == ERROR_SUCCESS);
	make_empty("v:\\00000003\\savegame.bin");
	held = hold_file("00000003", "savegame.bin", false);
	XDeleteSaveGame("v:\\", first_name);
	TEST_CHECK("XDeleteSaveGame", "of a save whose other file is held: the save is gone and its name free", held &&
		count_saves(&found_save) == 0 && XCreateSaveGame("v:\\", first_name, CREATE_NEW, 0, path, sizeof(path)) == ERROR_SUCCESS &&
		test_same(path, "v:\\00000004\\"));
	let_go();
}

/* Checks that no second save of a name is made while the first save's name
   cannot be read, since that name may be the one asked for. Other saves still
   open. An unreadable folder that is none of the saves stops no new save. */
static void names_beside_a_hold()
{
	char path[64], again[64];
	bool held = XCreateSaveGame("v:\\", second_name, CREATE_NEW, 0, path, sizeof(path)) == ERROR_SUCCESS &&
		hold_file("00000005", "savename.port", true);
	TEST_CHECK("XCreateSaveGame", "makes no second save of a name while the first's cannot be read", held &&
		XCreateSaveGame("v:\\", second_name, CREATE_NEW, 0, again, sizeof(again)) != ERROR_SUCCESS &&
		XCreateSaveGame("v:\\", second_name, OPEN_ALWAYS, 0, again, sizeof(again)) != ERROR_SUCCESS && !is_there("v:\\00000006"));
	TEST_CHECK("XCreateSaveGame", "and still opens the others",
		XCreateSaveGame("v:\\", first_name, OPEN_EXISTING, 0, again, sizeof(again)) == ERROR_SUCCESS);
	let_go();
	XDeleteSaveGame("v:\\", second_name);
	/* nor does a folder that the game cannot list, as its name is too long, stop a new save */
	CreateDirectoryA("v:\\not one of the saves", NULL);
	make_empty("v:\\not one of the saves\\savename.port");
	held = hold_file("not one of the saves", "savename.port", true);
	TEST_CHECK("XCreateSaveGame", "a folder with too long a name that cannot be read is none of its saves", held &&
		XCreateSaveGame("v:\\", second_name, CREATE_NEW, 0, path, sizeof(path)) == ERROR_SUCCESS);
	let_go();
	XDeleteSaveGame("v:\\", second_name);
#ifdef __ELF__
	/* the disk's own, which nobody may look into */
	CreateDirectoryA("v:\\lost+found", NULL);
	held = hold_file("lost+found", "", true);
	TEST_CHECK("XCreateSaveGame", "nor is the disk's own folder, whose names nobody may ask for", held &&
		XCreateSaveGame("v:\\", second_name, CREATE_NEW, 0, path, sizeof(path)) == ERROR_SUCCESS);
	XDeleteSaveGame("v:\\", second_name);
	TEST_CHECK("XDeleteSaveGame", "and it is in the way of no delete", !is_there(path));
	chmod(held_path, 0700);
	RemoveDirectoryA("v:\\lost+found");
	/* a link that leads to itself, and so nowhere */
	test_copy(strstr(held_path, "lost+found"), "loop");
	held = symlink("loop", held_path) == 0;
	TEST_CHECK("XCreateSaveGame", "nor is a link that leads to itself", held &&
		XCreateSaveGame("v:\\", second_name, CREATE_NEW, 0, path, sizeof(path)) == ERROR_SUCCESS);
	XDeleteSaveGame("v:\\", second_name);
	unlink(held_path);
#endif
}

/* the longest name that a search's record has room for, 129 letters, none
   of them ASCII */
static void longest_name()
{
	static WCHAR longest[132];
	char path[64], again[64];
	for (long i = 0; i < 130; i++)
		longest[i] = (WCHAR)(0x3042 + i % 64);
	TEST_CHECK("XCreateSaveGame", "refuses a name of 130 letters",
		XCreateSaveGame("v:\\", longest, CREATE_NEW, 0, path, sizeof(path)) != ERROR_SUCCESS);
	longest[129] = 0;
	TEST_CHECK("XCreateSaveGame", "takes one of 129, and finds it again",
		XCreateSaveGame("v:\\", longest, CREATE_NEW, 0, path, sizeof(path)) == ERROR_SUCCESS &&
		XCreateSaveGame("v:\\", longest, OPEN_EXISTING, 0, again, sizeof(again)) == ERROR_SUCCESS && test_same(path, again));
	count_saves(&found_save);
	TEST_CHECK("XFindNextSaveGame", "gives it whole", same_wide(found_save.szSaveGameName, longest));
	XDeleteSaveGame("v:\\", longest);
	XDeleteSaveGame("v:\\", first_name);
}

/* Checks that Linux uses the first language the runtime recognizes in LANGUAGE
   and falls back to the locale if none match. The C locale ignores
   the list. A player may use one language on the desktop and another
   country's formats for dates and numbers. */
static void language_list_check()
{
#ifdef __ELF__
	setenv("LC_ALL", "en_GB.UTF-8", 1);
	setenv("LANGUAGE", "de_AT:de:en", 1);
	TEST_CHECK("XGetLanguage", "LANGUAGE goes before the locale (German)", XGetLanguage() == 3);
	setenv("LANGUAGE", "nl:pl::it:de", 1);
	TEST_CHECK("XGetLanguage", "the first of the list the game has (Italian)", XGetLanguage() == 6);
	setenv("LANGUAGE", "nl:sv", 1);
	setenv("LC_ALL", "fr_FR.UTF-8", 1);
	TEST_CHECK("XGetLanguage", "none of the list: the locale's (French)", XGetLanguage() == 4);
	setenv("LANGUAGE", "de", 1);
	setenv("LC_ALL", "C.UTF-8", 1);
	TEST_CHECK("XGetLanguage", "the C locale has no list", XGetLanguage() == 1);
	setenv("LANGUAGE", "", 1);
	setenv("LC_ALL", "kok_IN", 1);
	TEST_CHECK("XGetLanguage", "a language of three letters is not another's two (Konkani, not Korean)", XGetLanguage() == 1);
#endif
}

static void test_language()
{
	setenv("LANGUAGE", "", 1);
	setenv("HALO2_PORT_LANGUAGE", "", 1);
	setenv("LC_ALL", "de_DE.UTF-8", 1);
	TEST_CHECK("XGetLanguage", "follows the host's locale (German is 3)", XGetLanguage() == 3);
	setenv("LC_ALL", "C", 1);
	setenv("LC_MESSAGES", "", 1);
	setenv("LANG", "", 1);
	TEST_CHECK("XGetLanguage", "an unknown locale is English (1)", XGetLanguage() == 1);
	language_list_check();
	setenv("LC_ALL", "", 1);
	host_language_check();
	setenv("LC_ALL", "C", 1);
	setenv("HALO2_PORT_LANGUAGE", "8", 1);
	TEST_CHECK("XGetLanguage", "HALO2_PORT_LANGUAGE chooses one of language_from_console_setting's 1-9", XGetLanguage() == 8);
	setenv("HALO2_PORT_LANGUAGE", "", 1);
}

static void test_video()
{
	TEST_CHECK("XGetVideoStandard", "not the 50 Hz standard (3) by default", XGetVideoStandard() != 3);
	setenv("HALO2_PORT_VIDEO_STANDARD", "3", 1);
	TEST_CHECK("XGetVideoStandard", "HALO2_PORT_VIDEO_STANDARD sets it", XGetVideoStandard() == 3);
	TEST_CHECK("XGetVideoFlags", "no flags by default", XGetVideoFlags() == 0);
	setenv("HALO2_PORT_VIDEO_FLAGS", "0x50", 1);
	TEST_CHECK("XGetVideoFlags", "HALO2_PORT_VIDEO_FLAGS sets them (video_settings_read's 0x10 and 0x40)", XGetVideoFlags() == 0x50);
	setenv("HALO2_PORT_WIDESCREEN", "1", 1);
	TEST_CHECK("XGetVideoFlags", "HALO2_PORT_WIDESCREEN adds the wide picture (video_settings_read's 1)", XGetVideoFlags() == 0x51);
	setenv("HALO2_PORT_WIDESCREEN", "0", 1);
	setenv("HALO2_PORT_VIDEO_FLAGS", "0x51", 1);
	TEST_CHECK("XGetVideoFlags", "which HALO2_PORT_VIDEO_FLAGS cannot: the window would not have its shape", XGetVideoFlags() == 0x50);
}

static void test_region_and_logon()
{
	TEST_CHECK("XGetGameRegion", "North America by default (console_get_region)", XGetGameRegion() == XC_GAME_REGION_NA);
	setenv("HALO2_PORT_GAME_REGION", "4", 1);
	TEST_CHECK("XGetGameRegion", "HALO2_PORT_GAME_REGION sets it", XGetGameRegion() == XC_GAME_REGION_RESTOFWORLD);
	TEST_CHECK("XGetAutoLogonFlag", "no automatic sign-in offline (online_can_sign_in_automatically wants 1)", XGetAutoLogonFlag() == 0);
	setenv("HALO2_PORT_AUTO_LOGON", "1", 1);
	TEST_CHECK("XGetAutoLogonFlag", "HALO2_PORT_AUTO_LOGON sets it", XGetAutoLogonFlag() == 1);
}

/* Tests the default campaign player limit and how HALO2_PORT_CAMPAIGN_PLAYERS overrides it. */
static void test_campaign_players()
{
	TEST_CHECK("port_campaign_players", "a campaign on one screen takes two by default", port_campaign_players() == 2);
	setenv("HALO2_PORT_CAMPAIGN_PLAYERS", "3", 1);
	TEST_CHECK("port_campaign_players", "HALO2_PORT_CAMPAIGN_PLAYERS=3 takes three", port_campaign_players() == 3);
	setenv("HALO2_PORT_CAMPAIGN_PLAYERS", "4", 1);
	TEST_CHECK("port_campaign_players", "and 4 four", port_campaign_players() == 4);
	setenv("HALO2_PORT_CAMPAIGN_PLAYERS", "5", 1);
	TEST_CHECK("port_campaign_players", "more than a screen has room for is the original's two", port_campaign_players() == 2);
	setenv("HALO2_PORT_CAMPAIGN_PLAYERS", "", 1);
}

/* Checks that the split-screen detail setting is off by default
   and can be turned on to request the single-player scale for material and shader detail.
   Each file that uses split_screen_has_full_detail reads the setting on its first call
   (include/rendering/split_screen_detail.h). */
static void test_split_screen_detail()
{
	TEST_CHECK("port_split_screen_full_detail", "a split screen has the console's detail by default", !port_split_screen_full_detail());
	setenv("HALO2_PORT_SPLIT_SCREEN_DETAIL", "1", 1);
	TEST_CHECK("port_split_screen_full_detail", "HALO2_PORT_SPLIT_SCREEN_DETAIL=1 gives it one player's", port_split_screen_full_detail());
	setenv("HALO2_PORT_SPLIT_SCREEN_DETAIL", "0", 1);
	TEST_CHECK("port_split_screen_full_detail", "and 0 the console's", !port_split_screen_full_detail());
}

/* The test sends two texts, the first twice. output_checks.py expects one log line for each. */
static void test_game_notes()
{
	static char const first[] = "a first note of the test's";
	port_game_note(first);
	port_game_note("a second note of the test's");
	port_game_note(first);
}

/* Checks that XGetLaunchInfo fails without launch data and returns
   "XDEMOS" as a title launch when HALO2_PORT_LAUNCH_DATA is "XDEMOS".
   The game reads it in launch_data_check_demo. */
static void test_launch_data()
{
	DWORD type = 99;
	/* static: a frame over 4 KB calls the stack probe, a compiler helper
	   of the C runtime layer, not of this runtime */
	static LAUNCH_DATA data;
	TEST_CHECK("XGetLaunchInfo", "fails when started from nothing", XGetLaunchInfo(&type, &data) != ERROR_SUCCESS);
	setenv("HALO2_PORT_LAUNCH_DATA", "XDEMOS", 1);
	TEST_CHECK("XGetLaunchInfo", "HALO2_PORT_LAUNCH_DATA gives a title's data",
		XGetLaunchInfo(&type, &data) == ERROR_SUCCESS && type == LDT_TITLE && test_same((const char *)&data, "XDEMOS"));
}

static void test_sections()
{
	TEST_CHECK("XLoadSection", "loads a section (not NULL)", XLoadSection("DSPImage") != NULL);
	XFreeSection("DSPImage");
	TEST_CHECK("XFreeSection", "returns", true);
}

#ifdef __arm__
#ifdef PORT_ARM64_32 /* 64-bit code with 4-byte pointers (compat/not_x86/arm64.py) */
#define READ_CONTROL "mrs %0, fpcr"
#define WRITE_CONTROL "msr fpcr, %0"
#else
#define READ_CONTROL "vmrs %0, fpscr"
#define WRITE_CONTROL "vmsr fpscr, %0"
#endif
static void test_float_state()
{
	enum { arm_rounding_mask = 0x00c00000 };
	unsigned int word = 0, changed = 0, after = 0;
	__asm__ __volatile__(READ_CONTROL : "=r"(word));
	XSaveFloatingPointStateForDpc();
	changed = word ^ arm_rounding_mask;
	__asm__ __volatile__(WRITE_CONTROL : : "r"(changed));
	XRestoreFloatingPointStateForDpc();
	__asm__ __volatile__(READ_CONTROL : "=r"(after));
	TEST_CHECK("XSaveFloatingPointStateForDpc", "saves the float unit's control state", after == word);
	TEST_CHECK("XRestoreFloatingPointStateForDpc", "puts it back", after == word);
}

#else
static void test_float_state()
{
	enum { sse_rounding_mask = 0x6000, x87_rounding_mask = 0x0c00 };
	unsigned int csr = 0, changed = 0, after = 0;
	unsigned short control = 0, control_after = 0;
	__asm__ __volatile__("stmxcsr %0" : "=m"(csr));
	__asm__ __volatile__("fnstcw %0" : "=m"(control));
	XSaveFloatingPointStateForDpc();
	changed = csr ^ sse_rounding_mask;
	unsigned short control_changed = control ^ x87_rounding_mask;
	__asm__ __volatile__("ldmxcsr %0" : : "m"(changed));
	__asm__ __volatile__("fldcw %0" : : "m"(control_changed));
	XRestoreFloatingPointStateForDpc();
	__asm__ __volatile__("stmxcsr %0" : "=m"(after));
	__asm__ __volatile__("fnstcw %0" : "=m"(control_after));
	TEST_CHECK("XSaveFloatingPointStateForDpc", "saves the SSE and x87 control state", after == csr && control_after == control);
	TEST_CHECK("XRestoreFloatingPointStateForDpc", "puts it back", after == csr && control_after == control);
}

#endif

/* two saves, their folders and a file in the first one */
static const WCHAR g_slot1[] = {'S', 'l', 'o', 't', ' ', '1', 0};
static const WCHAR g_slot2[] = {'S', 'l', 'o', 't', ' ', '2', 0};
static char g_path1[256], g_path2[256], g_file_path[300];
static XGAME_FIND_DATA g_save;

static void test_saves_made()
{
	static const WCHAR other[] = {'N', 'o', 'n', 'e', 0};
	static char again[256];
	TEST_CHECK("XFindFirstSaveGame", "an empty drive has none", XFindFirstSaveGame("u:\\", &g_save) == INVALID_HANDLE_VALUE);
	TEST_CHECK("XCreateSaveGame", "CREATE_NEW makes a save (ERROR_SUCCESS)", XCreateSaveGame("u:\\", g_slot1, CREATE_NEW, 0, g_path1, sizeof(g_path1)) == ERROR_SUCCESS);
	TEST_CHECK("XCreateSaveGame", "its directory is on the root, ends in a backslash, at most 19 characters",
		starts_with(g_path1, "u:\\") && ends_with_backslash(g_path1) && test_length(g_path1) <= 19);
	test_copy(g_file_path, g_path1);
	test_copy(g_file_path + test_length(g_file_path), "savegame.bin");
	HANDLE file = test_open(g_file_path, GENERIC_WRITE, CREATE_ALWAYS, 0);
	DWORD count;
	TEST_CHECK("XCreateSaveGame", "the game's files go straight after it (saved_game_compose_file_path)",
		file != INVALID_HANDLE_VALUE && WriteFile(file, "save", 4, &count, NULL) && count == 4);
	CloseHandle(file);
	TEST_CHECK("XCreateSaveGame", "CREATE_NEW fails on a name that exists", XCreateSaveGame("u:\\", g_slot1, CREATE_NEW, 0, again, sizeof(again)) != ERROR_SUCCESS);
	TEST_CHECK("XCreateSaveGame", "OPEN_EXISTING finds it again (saved_game_find_free_name)",
		XCreateSaveGame("u:\\", g_slot1, OPEN_EXISTING, 0, again, sizeof(again)) == ERROR_SUCCESS && test_same(again, g_path1));
	TEST_CHECK("XCreateSaveGame", "OPEN_EXISTING fails on a missing name", XCreateSaveGame("u:\\", other, OPEN_EXISTING, 0, again, sizeof(again)) != ERROR_SUCCESS);
	TEST_CHECK("XCreateSaveGame", "a second save gets its own directory",
		XCreateSaveGame("u:\\", g_slot2, CREATE_NEW, 0, g_path2, sizeof(g_path2)) == ERROR_SUCCESS && !test_same(g_path1, g_path2));
}

static void test_saves_listed()
{
	bool saw1 = false, saw2 = false;
	long found = visit_saves("u:\\", &g_save, [&](const XGAME_FIND_DATA &save, long) {
		if (same_wide(save.szSaveGameName, g_slot1) && test_same(save.szSaveGameDirectory, g_path1))
			saw1 = true;
		if (same_wide(save.szSaveGameName, g_slot2) && test_same(save.szSaveGameDirectory, g_path2))
			saw2 = true;
	});
	TEST_CHECK("XFindFirstSaveGame", "finds a save", found != 0);
	TEST_CHECK("XFindNextSaveGame", "lists each save once, with its name and directory", found == 2 && saw1 && saw2);
	TEST_CHECK("XFindFirstSaveGame", "gives the display name and directory", saw1 && saw2);
	TEST_CHECK("XFindClose", "closes a save search", true);
}

static void test_save_deleted()
{
	XDeleteSaveGame("u:\\", g_slot1);
	bool saw2 = false;
	long found = visit_saves("u:\\", &g_save, [&](const XGAME_FIND_DATA &save, long) {
		saw2 = saw2 || same_wide(save.szSaveGameName, g_slot2);
	});
	TEST_CHECK("XDeleteSaveGame", "removes the save and its files",
		found == 1 && saw2 && GetFileAttributesA(g_file_path) == 0xFFFFFFFF);
	TEST_CHECK("XFindFirstSaveGame", "no memory unit (an empty root) finds none", XFindFirstSaveGame("", &g_save) == INVALID_HANDLE_VALUE);
}

/* the search's order: by the saves' folders' names, the lowest free folder taken by the next save made,
   whatever the host's order of a folder's entries (the game lists a drive's profiles in the search's order) */
enum { deleted_slot = 4, replacement_slot = 12, save_names = replacement_slot + 1 };
static char g_made[save_names][256];
static WCHAR g_names[save_names][10];

/* twelve saves more, named in the reverse of the order they are made in; the fifth deleted and one more made */
static void make_saves_in_order()
{
	bool all_made = true;
	for (int i = 0; i < save_names; i++)
	{
		static const char text[] = "Order ";
		int k;
		for (k = 0; text[k]; k++)
			g_names[i][k] = (WCHAR)text[k];
		g_names[i][k++] = (WCHAR)(i < replacement_slot ? 'L' - i : 'Z');
		g_names[i][k] = 0;
	}
	for (int i = 0; i < replacement_slot; i++)
		all_made = all_made && XCreateSaveGame("u:\\", g_names[i], CREATE_NEW, 0, g_made[i], sizeof(g_made[i])) == ERROR_SUCCESS;
	XDeleteSaveGame("u:\\", g_names[deleted_slot]);
	all_made = all_made && XCreateSaveGame("u:\\", g_names[replacement_slot], CREATE_NEW, 0,
		g_made[replacement_slot], sizeof(g_made[replacement_slot])) == ERROR_SUCCESS;
	TEST_CHECK("XCreateSaveGame", "a save made after a delete takes the freed folder",
		all_made && test_same(g_made[replacement_slot], g_made[deleted_slot]));
}

/* whether folder b's name comes after a's, byte by byte */
static bool comes_after(const char *a, const char *b)
{
	while (*a && *a == *b)
		a++, b++;
	return (unsigned char)*a < (unsigned char)*b;
}

static void test_saves_order()
{
	enum { seen_capacity = 16 };
	static char seen[seen_capacity][256];
	make_saves_in_order();
	bool ascending = true, named = true;
	long found = visit_saves("u:\\", &g_save, [&](const XGAME_FIND_DATA &save, long index) {
		if (index >= seen_capacity)
			return;
		test_copy(seen[index], save.szSaveGameDirectory);
		ascending = ascending && (index == 0 || comes_after(seen[index - 1], seen[index]));
		for (int i = 0; i < save_names; i++)
			if (i != deleted_slot && test_same(save.szSaveGameDirectory, g_made[i]))
				named = named && same_wide(save.szSaveGameName, g_names[i]);
	});
	/* The 13 saves appear in ascending folder order. The newest takes the fifth save's freed folder. */
	TEST_CHECK("XFindNextSaveGame", "lists the saves in the order of their folders' names "
		"(13: the one left above and 12 of these)", found == 13 && ascending && named);
	if (found != 13 || !ascending || !named)
		printf("NOTE the search's order: %ld saves, ascending %d, names %d; first %s, second %s\n", found,
			(int)ascending, (int)named, seen[0], seen[1]);
	for (int i = 0; i < save_names; i++)
		if (i != deleted_slot)
			XDeleteSaveGame("u:\\", g_names[i]);
}

/* Checks that signing the same bytes in pieces gives the same signature.
   Dropping the final zero or changing the non-roamable flag changes it.
   Ending a calculation with NULL abandons it. Further updates must fail. */
static void test_signatures()
{
	XCALCSIG_SIGNATURE whole, split, without_terminator, roamable;
	test_fill(&whole, 0, sizeof(whole));
	test_fill(&split, 1, sizeof(split));
	test_fill(&without_terminator, 2, sizeof(without_terminator));
	test_fill(&roamable, 3, sizeof(roamable));
	const char text[] = "preferences data, 0123456789 0123456789 0123456789 0123456789 0123456789";
	bool whole_ok = sign(XCALCSIG_FLAG_NON_ROAMABLE, text, sizeof(text), "", 0, &whole);
	bool split_ok = sign(XCALCSIG_FLAG_NON_ROAMABLE, text, 20, text + 20, sizeof(text) - 20, &split);
	bool without_terminator_ok = sign(XCALCSIG_FLAG_NON_ROAMABLE, text, sizeof(text) - 1, "", 0, &without_terminator);
	bool roamable_ok = sign(0, text, sizeof(text), "", 0, &roamable);
	TEST_CHECK("XCalculateSignatureBegin", "gives a handle (saved_preferences.cpp tests INVALID_HANDLE_VALUE)", whole_ok);
	TEST_CHECK("XCalculateSignatureUpdate", "data in pieces signs as in one",
		whole_ok && split_ok && memcmp(&whole, &split, sizeof(whole)) == 0);
	TEST_CHECK("XCalculateSignatureEnd", "different data signs differently",
		without_terminator_ok && memcmp(&whole, &without_terminator, sizeof(whole)) != 0);
	TEST_CHECK("XCalculateSignatureBegin", "the non-roamable flag changes the signature",
		roamable_ok && memcmp(&whole, &roamable, sizeof(whole)) != 0);
	HANDLE handle = XCalculateSignatureBegin(0);
	XCalculateSignatureUpdate(handle, (const BYTE *)text, 4);
	TEST_CHECK("XCalculateSignatureEnd", "NULL abandons a calculation (saved_game_file_tasks.cpp)", XCalculateSignatureEnd(handle, NULL) == ERROR_SUCCESS);
	TEST_CHECK("XCalculateSignatureUpdate", "fails once the calculation has ended", XCalculateSignatureUpdate(handle, (const BYTE *)text, 4) != ERROR_SUCCESS);
}

/* launching: a console program cannot run on the port, so the call returns; then the dashboard ends the program */
static void launch()
{
	static LAUNCH_DATA data;
	test_fill(&data, 0, sizeof(data));
	XLaunchNewImage("d:\\XDemos\\XDemos.xbe", &data);
	TEST_CHECK("XLaunchNewImage", "a console program's path returns", true);
	atexit(dashboard_reached);
	printf("done %s\n", test_failures ? "with failures" : "ok");
	LD_LAUNCH_DASHBOARD *dashboard = (LD_LAUNCH_DASHBOARD *)&data;
	dashboard->dwReason = XLD_LAUNCH_DASHBOARD_ONLINE_MENU;
	dashboard->dwContext = 1;
	dashboard->dwParameter1 = 2;
	dashboard->dwParameter2 = 3;
	XLaunchNewImage(NULL, &data);
	printf("FAIL XLaunchNewImage NULL (the dashboard) returned\n");
}

int main()
{
	test_own_root();
	test_language();
	test_video();
	test_region_and_logon();
	test_campaign_players();
	test_split_screen_detail();
	test_game_notes();
	test_launch_data();
	test_sections();
	test_float_state();
	test_saves_made();
	test_saves_listed();
	test_save_deleted();
	test_saves_order();
	test_signatures();
	saves_half_way();
	saves_met_half_made();
	deletes_beside_a_hold();
	names_beside_a_hold();
	longest_name();
	saves_of_two_copies();
	launch();
	return 1;
}
