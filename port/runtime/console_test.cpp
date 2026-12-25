/* port/runtime/console_test.cpp: tests of the console calls through the
   game's declarations: the settings (language_from_console_setting's languages,
   console_get_region's regions, video_settings_read's video standard), launch data
   (launch_data_check_demo) and launching (xbox_image_launch.cpp), sections
   (sound_effects_load_image), the floating-point state (exposure_histogram_read_back), saved games
   (saved_game_file_allocate_disk_slot, saved_game_storage_list_files, saved_game_storage_count_directories), the content search
   (content_find_first) and save signatures (saved_preferences.cpp,
   saved_game_file_tasks.cpp). The last check leaves through the dashboard, which
   ends the program, with launch data for the online menu as
   xbox_open_system_menu fills it; the runtime's line about it on the standard
   error is test.py's to check. */

#include "test.h"
#include "test_root.h"
#include "campaign_players.h"

/* setenv is test.h's */
extern "C" int __cdecl atexit(void (__cdecl *function)(void));

#ifndef __ELF__
extern "C" void *__cdecl port_host_dlopen(const char *name, int flags);
extern "C" void *__cdecl port_host_dlsym(void *library, const char *name);
#endif

/* the game declares this itself (profile_selection_callbacks.cpp) */
extern "C" unsigned long __stdcall XGetAutoLogonFlag(void);

static void __cdecl dashboard_reached(void)
{
	printf("PASS XLaunchNewImage NULL (the dashboard) ends the program\n");
}

static bool same_bytes(const void *a, const void *b, unsigned long size)
{
	const BYTE *x = (const BYTE *)a, *y = (const BYTE *)b;
	while (size--)
		if (*x++ != *y++)
			return false;
	return true;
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

/* with no variable that names a language: on Windows, which sets none, the
   language its own windows are in (test.py has one run on a German
   Windows); on Linux English */
static void host_language_check()
{
#ifdef __ELF__
	TEST_CHECK("XGetLanguage", "English when no variable names a language", XGetLanguage() == 1);
#else
	static const struct { unsigned short number; DWORD language; } languages[] = {
		{0x11, 2}, {0x07, 3}, {0x0c, 4}, {0x0a, 5}, {0x10, 6}, {0x12, 7}, {0x04, 8}, {0x16, 9}};
	unsigned short (__stdcall *of_windows)(void);
	*(void **)&of_windows = port_host_dlsym(port_host_dlopen("kernel32.dll", 2), "GetUserDefaultUILanguage");
	DWORD want = 1;
	unsigned short number = of_windows ? of_windows() : 0;
	for (int i = 0; i < 8; i++)
		if ((number & 0x3ff) == languages[i].number)
			want = languages[i].language;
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

/* the names in a folder, "." and ".." apart */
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

/* saves that cannot be made whole, and one made by two threads */
static void saves_half_way()
{
	static HANDLE held[9000];
	char path[64], again[64];
	long made;
	bool refused;
	CreateDirectoryA("w:\\", NULL);
	CloseHandle(CreateFileA("z:\\held.bin", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL));
	TEST_CHECK("XCreateSaveGame", "a directory too long for the caller's buffer: refused, and no save made",
		XCreateSaveGame("w:\\", first_name, CREATE_NEW, 0, path, 6) != ERROR_SUCCESS && count_names("w:\\*") == 0);
	for (long way = 0; way < 2; way++)
	{
		/* with no save there, and then with one of that name there */
		test_few_files(true);
		for (made = 0; made < 9000; made++)
			if ((held[made] = CreateFileA("z:\\held.bin", GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL)) == INVALID_HANDLE_VALUE)
				break;
		refused = made < 9000 && XCreateSaveGame("w:\\", first_name, OPEN_ALWAYS, 0, again, sizeof(again)) != ERROR_SUCCESS;
		for (long i = 0; i < made; i++)
			CloseHandle(held[i]);
		test_few_files(false);
		if (way)
			TEST_CHECK("XCreateSaveGame", "with no room for another open file does not take a save for missing and make a second",
				(refused || made == 4096) && count_names("w:\\*") == 1);
		else
			TEST_CHECK("XCreateSaveGame", "with no room for another open file makes no half of a save",
				(refused || made == 4096) && count_names("w:\\*") == (refused ? 0 : 1) &&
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
   backup): against its deletion, or against its reading too. Windows has
   such a hold, taken here with the C library's own open; on Linux, which
   has none, the test's own unlink and rename refuse that name, and the file loses its
   permissions. The host path of the drive is the runtime's */
extern "C" char *__cdecl getenv(const char *name);
static char held_path[1200];
#ifdef __ELF__
static bool held_from_delete;
static long flushes;
static int flush_error; /* what the next one fails with */
extern "C" int __cdecl unlinkat(int folder, const char *path, int flags);
extern "C" int __cdecl chmod(const char *path, unsigned int mode);
extern "C" int *__cdecl __errno_location(void);
extern "C" int __cdecl fdatasync(int file);
/* the runtime's calls of these come here: a program's own come before
   the C library's */
extern "C" int __cdecl unlink(const char *path)
{
	if (held_from_delete && test_same(path, held_path))
	{
		*__errno_location() = 13; /* EACCES */
		return -1;
	}
	return unlinkat(-100 /* the current folder */, path, 0);
}
extern "C" int __cdecl renameat(int from_folder, const char *from, int to_folder, const char *to);
extern "C" int __cdecl rename(const char *from, const char *to)
{
	if (held_from_delete && test_same(from, held_path))
	{
		*__errno_location() = 13;
		return -1;
	}
	return renameat(-100, from, -100, to);
}
extern "C" int __cdecl fsync(int file)
{
	flushes++;
	if (flush_error)
	{
		*__errno_location() = flush_error;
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

/* a disk that cannot give a file's bytes: the test's own read fails, on
   Linux (on Windows another program's lock on a file's bytes does it, but
   Wine's reads pass over such a lock; the runtime's lines are the same) */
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
		*__errno_location() = read_error;
		return -1;
	}
	return readv(file, &piece, 1);
}
#endif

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

static void make_empty(const char *path)
{
	CloseHandle(CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL));
}

static bool is_there(const char *path)
{
	return GetFileAttributesA(path) != 0xFFFFFFFF;
}

static long count_saves(XGAME_FIND_DATA *data)
{
	long count = 0;
	HANDLE find = XFindFirstSaveGame("v:\\", data);
	if (find == INVALID_HANDLE_VALUE)
		return 0;
	do
		count++;
	while (XFindNextSaveGame(find, data));
	XFindClose(find);
	return count;
}

/* another copy of the game in the middle of a save call on v:, for so many
   milliseconds: the folder's lock, taken as the runtime takes it (Linux: a
   lock on the folder itself; Windows: a file in it that nobody else may
   open) */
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

/* a call made while another copy is at its own, which ends after 300 ms:
   how long it took */
template <class call_type> static long beside_other_copy(const call_type &call)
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

struct make_second { void operator()() const; };
struct count_all { void operator()() const; };
struct delete_second { void operator()() const; };
static XGAME_FIND_DATA beside_data;
static DWORD beside_result;
static long beside_count;
static char beside_path[64];
void make_second::operator()() const { beside_result = XCreateSaveGame("v:\\", second_name, CREATE_NEW, 0, beside_path, sizeof(beside_path)); }
void count_all::operator()() const { beside_count = count_saves(&beside_data); }
void delete_second::operator()() const { XDeleteSaveGame("v:\\", second_name); }

static bool waited(long took)
{
	return took >= 250 && took < 1900;
}

/* two copies of the game on one drive folder, and a disk that fails */
static void saves_of_two_copies()
{
	char again[64];
	DWORD start;
	long before = count_names("v:\\*"), saves = count_saves(&beside_data), took;
	bool held;
	took = beside_other_copy(make_second());
	TEST_CHECK("XCreateSaveGame", "waits while another copy of the game is at a save", waited(took) &&
		beside_result == ERROR_SUCCESS && is_there(beside_path));
	took = beside_other_copy(count_all());
	TEST_CHECK("XFindFirstSaveGame", "waits too", waited(took) && beside_count == saves + 1);
	took = beside_other_copy(delete_second());
	TEST_CHECK("XDeleteSaveGame", "waits too", waited(took) && count_saves(&beside_data) == saves);
	/* one that was stopped in the middle, and keeps its lock */
	held = other_copy_begins();
	start = GetTickCount();
	make_second()();
	took = (long)(GetTickCount() - start);
	other_copy_ends();
	TEST_CHECK("XCreateSaveGame", "goes on after two seconds beside a copy that has stopped", held && took >= 1900 && took < 10000 &&
		beside_result == ERROR_SUCCESS && is_there(beside_path));
	TEST_CHECK("XCreateSaveGame", "finds it again", XCreateSaveGame("v:\\", second_name, OPEN_EXISTING, 0, again, sizeof(again)) ==
		ERROR_SUCCESS && test_same(again, beside_path));
#ifdef __ELF__
	saves = count_names("v:\\*");
	read_error = 5; /* EIO */
	TEST_CHECK("XCreateSaveGame", "makes no second save of a name when the disk does not give the first's",
		XCreateSaveGame("v:\\", second_name, OPEN_ALWAYS, 0, again, sizeof(again)) != ERROR_SUCCESS &&
		XCreateSaveGame("v:\\", second_name, CREATE_NEW, 0, again, sizeof(again)) != ERROR_SUCCESS &&
		count_names("v:\\*") == saves);
	read_error = 0;
#endif
	XDeleteSaveGame("v:\\", second_name);
	TEST_CHECK("XDeleteSaveGame", "leaves nothing of it, nor of the lock", count_names("v:\\*") == before);
}

/* the four functions that follow are called one after another: the first save, which the first of them makes in v:, is
   there until the last */
static XGAME_FIND_DATA found_save;

/* what a run left that ended before the save's name was written, and one
   that ended as it was */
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
	TEST_CHECK("XCreateSaveGame", "makes a save beside half-made ones",
		XCreateSaveGame("v:\\", first_name, CREATE_NEW, 0, path, sizeof(path)) == ERROR_SUCCESS &&
		test_same(path, "v:\\00000003\\") && count_saves(&found_save) == 1 && same_wide(found_save.szSaveGameName, first_name));
#ifdef __ELF__
	char again[64];
	/* the file, the save's folder and the folder of all saves */
	TEST_CHECK("XCreateSaveGame", "has the save's name and its folder on the disk when it returns", flushes == 3);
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

/* a delete is seen whole or not at all */
static void deletes_beside_a_hold()
{
	char path[64], again[64];
	bool held;
	make_empty("v:\\00000003\\savegame.bin");
	held = hold_file("00000003", "savename.port", false);
	XDeleteSaveGame("v:\\", first_name);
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

/* a name that cannot be read just now may be the one asked for */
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
	/* a folder the runtime did not name (a disk's own, which nobody may
	   read) stops no save */
	CreateDirectoryA("v:\\of the disk", NULL);
	make_empty("v:\\of the disk\\savename.port");
	held = hold_file("of the disk", "savename.port", true);
	TEST_CHECK("XCreateSaveGame", "a folder of another name that cannot be read is none of its saves", held &&
		XCreateSaveGame("v:\\", second_name, CREATE_NEW, 0, path, sizeof(path)) == ERROR_SUCCESS);
	let_go();
	XDeleteSaveGame("v:\\", second_name);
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

/* Linux's list of languages, LANGUAGE: a player whose desktop speaks one
   language may have another country's dates and numbers */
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

/* what the game asks before a campaign begins and at each checkpoint (include/campaign_players.h) */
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

/* launch data (launch_data_check_demo) */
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
	unsigned int word = 0, changed = 0, after = 0;
	__asm__ __volatile__(READ_CONTROL : "=r"(word));
	XSaveFloatingPointStateForDpc();
	changed = word ^ 0x00c00000; /* the rounding */
	__asm__ __volatile__(WRITE_CONTROL : : "r"(changed));
	XRestoreFloatingPointStateForDpc();
	__asm__ __volatile__(READ_CONTROL : "=r"(after));
	TEST_CHECK("XSaveFloatingPointStateForDpc", "saves the float unit's control state", after == word);
	TEST_CHECK("XRestoreFloatingPointStateForDpc", "puts it back", after == word);
}

#else
static void test_float_state()
{
	unsigned int csr = 0, changed = 0, after = 0;
	unsigned short control = 0, control_after = 0;
	__asm__ __volatile__("stmxcsr %0" : "=m"(csr));
	__asm__ __volatile__("fnstcw %0" : "=m"(control));
	XSaveFloatingPointStateForDpc();
	changed = csr ^ 0x6000;
	unsigned short control_changed = control ^ 0x0c00;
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
	HANDLE file = CreateFileA(g_file_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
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
	long found = 0;
	bool saw1 = false, saw2 = false;
	HANDLE find = XFindFirstSaveGame("u:\\", &g_save);
	TEST_CHECK("XFindFirstSaveGame", "finds a save", find != INVALID_HANDLE_VALUE);
	if (find != INVALID_HANDLE_VALUE)
	{
		do
		{
			found++;
			if (same_wide(g_save.szSaveGameName, g_slot1) && test_same(g_save.szSaveGameDirectory, g_path1))
				saw1 = true;
			if (same_wide(g_save.szSaveGameName, g_slot2) && test_same(g_save.szSaveGameDirectory, g_path2))
				saw2 = true;
		} while (XFindNextSaveGame(find, &g_save));
		XFindClose(find);
	}
	TEST_CHECK("XFindNextSaveGame", "lists each save once, with its name and directory", found == 2 && saw1 && saw2);
	TEST_CHECK("XFindFirstSaveGame", "gives the display name and directory", saw1 && saw2);
	TEST_CHECK("XFindClose", "closes a save search", true);
}

static void test_save_deleted()
{
	XDeleteSaveGame("u:\\", g_slot1);
	long found = 0;
	bool saw2 = false;
	HANDLE find = XFindFirstSaveGame("u:\\", &g_save);
	if (find != INVALID_HANDLE_VALUE)
	{
		do
		{
			found++;
			saw2 = saw2 || same_wide(g_save.szSaveGameName, g_slot2);
		} while (XFindNextSaveGame(find, &g_save));
		XFindClose(find);
	}
	TEST_CHECK("XDeleteSaveGame", "removes the save and its files",
		found == 1 && saw2 && GetFileAttributesA(g_file_path) == 0xFFFFFFFF);
	TEST_CHECK("XFindFirstSaveGame", "no memory unit (an empty root) finds none", XFindFirstSaveGame("", &g_save) == INVALID_HANDLE_VALUE);
}

/* the search's order: by the saves' folders' names, which is the order the saves were made in, a folder a delete
   freed taken by the next save made, whatever the host's order of a folder's entries (the game lists a drive's
   profiles in the search's order) */
static char g_made[13][256];
static WCHAR g_names[13][10];

/* twelve saves more, named in the reverse of the order they are made in; the fifth deleted and one more made */
static void make_saves_in_order()
{
	bool all_made = true;
	for (int i = 0; i < 13; i++)
	{
		static const char text[] = "Order ";
		int k;
		for (k = 0; text[k]; k++)
			g_names[i][k] = (WCHAR)text[k];
		g_names[i][k++] = (WCHAR)(i < 12 ? 'L' - i : 'Z');
		g_names[i][k] = 0;
	}
	for (int i = 0; i < 12; i++)
		all_made = all_made && XCreateSaveGame("u:\\", g_names[i], CREATE_NEW, 0, g_made[i], sizeof(g_made[i])) == ERROR_SUCCESS;
	XDeleteSaveGame("u:\\", g_names[4]);
	all_made = all_made && XCreateSaveGame("u:\\", g_names[12], CREATE_NEW, 0, g_made[12], sizeof(g_made[12])) == ERROR_SUCCESS;
	TEST_CHECK("XCreateSaveGame", "a save made after a delete takes the freed folder", all_made && test_same(g_made[12], g_made[4]));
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
	static char seen[16][256];
	make_saves_in_order();
	long found = 0;
	bool ascending = true, named = true;
	HANDLE find = XFindFirstSaveGame("u:\\", &g_save);
	if (find != INVALID_HANDLE_VALUE)
	{
		do
		{
			if (found < 16)
			{
				test_copy(seen[found], g_save.szSaveGameDirectory);
				ascending = ascending && (found == 0 || comes_after(seen[found - 1], seen[found]));
				for (int i = 0; i < 13; i++)
					if (i != 4 && test_same(g_save.szSaveGameDirectory, g_made[i]))
						named = named && same_wide(g_save.szSaveGameName, g_names[i]);
			}
			found++;
		} while (XFindNextSaveGame(find, &g_save));
		XFindClose(find);
	}
	TEST_CHECK("XFindNextSaveGame", "lists the saves by their folders' names, the order they were made in "
		"(13: the one left above and 12 of these)", found == 13 && ascending && named);
	if (found != 13 || !ascending || !named)
		printf("NOTE the search's order: %ld saves, ascending %d, names %d; first %s, second %s\n", found,
			(int)ascending, (int)named, seen[0], seen[1]);
	for (int i = 0; i < 13; i++)
		if (i != 4)
			XDeleteSaveGame("u:\\", g_names[i]);
}

static XCONTENT_FIND_DATA g_content;

/* downloaded content (content_find_first, content_find_next, level_load_map_patch): each folder in t:\content is a
   package */
static void test_no_content()
{
	SetLastError(0);
	TEST_CHECK("XFindFirstContent", "none without a content folder, with ERROR_FILE_NOT_FOUND",
		XFindFirstContent("t:\\", 0, &g_content) == INVALID_HANDLE_VALUE && GetLastError() == ERROR_FILE_NOT_FOUND);
	CreateDirectoryA("t:\\content", NULL);
	HANDLE note = CreateFileA("t:\\content\\readme.txt", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
	CloseHandle(note);
	SetLastError(0);
	TEST_CHECK("XFindFirstContent", "none in an empty one (a file is not a package), ERROR_FILE_NOT_FOUND",
		XFindFirstContent("t:\\", 0, &g_content) == INVALID_HANDLE_VALUE && GetLastError() == ERROR_FILE_NOT_FOUND);
	TEST_CHECK("XFindNextContent", "fails on a handle that is not a content search", XFindNextContent(INVALID_HANDLE_VALUE, &g_content) == FALSE);
}

/* directory_a: MAX_PATH bytes for the first package's */
static void test_content(char *directory_a)
{
	CreateDirectoryA("t:\\content\\pack_a", NULL);
	CreateDirectoryA("t:\\content\\pack_b", NULL);
	HANDLE level = CreateFileA("t:\\content\\pack_a\\patch.lvl", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
	DWORD count = 0;
	WriteFile(level, "lvl", 3, &count, NULL);
	CloseHandle(level);
	HANDLE find = XFindFirstContent("t:\\", 0, &g_content);
	TEST_CHECK("XFindFirstContent", "finds a package", find != INVALID_HANDLE_VALUE && find != NULL);
	long packages = 0;
	bool saw_a = false, saw_b = false, named = false;
	directory_a[0] = 0;
	if (find != INVALID_HANDLE_VALUE)
	{
		do
		{
			packages++;
			if (test_same(g_content.szContentDirectory, "t:\\content\\pack_a"))
			{
				saw_a = true;
				test_copy(directory_a, g_content.szContentDirectory);
				named = g_content.szDisplayName[0] == 'p' && g_content.szDisplayName[5] == 'a' && g_content.szDisplayName[6] == 0;
			}
			saw_b = saw_b || test_same(g_content.szContentDirectory, "t:\\content\\pack_b");
		}
		while (XFindNextContent(find, &g_content));
	}
	TEST_CHECK("XFindNextContent", "lists each package once, by its console directory (no backslash at the end)",
		packages == 2 && saw_a && saw_b);
	TEST_CHECK("XFindNextContent", "ends with ERROR_NO_MORE_FILES (content_find_next)", GetLastError() == ERROR_NO_MORE_FILES);
	TEST_CHECK("XFindFirstContent", "the display name is the folder's", named);
	XFindClose(find);
	TEST_CHECK("XFindClose", "closes a content search", XFindNextContent(find, &g_content) == FALSE);
}

/* level_load_map_patch opens "<directory>\patch.lvl" */
static void test_content_file(const char *directory_a)
{
	char path[MAX_PATH];
	DWORD count = 0;
	test_copy(path, directory_a);
	test_copy(path + test_length(path), "\\patch.lvl");
	HANDLE level = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	char back[4] = {0, 0, 0, 0};
	TEST_CHECK("XFindFirstContent", "a package's patch.lvl opens by its directory",
		level != INVALID_HANDLE_VALUE && ReadFile(level, back, 3, &count, NULL) && count == 3 && back[0] == 'l');
	CloseHandle(level);
}

/* save signatures */
static void test_signatures()
{
	XCALCSIG_SIGNATURE a, b, c, d;
	test_fill(&a, 0, sizeof(a));
	test_fill(&b, 1, sizeof(b));
	test_fill(&c, 2, sizeof(c));
	test_fill(&d, 3, sizeof(d));
	const char text[] = "preferences data, 0123456789 0123456789 0123456789 0123456789 0123456789";
	bool done_a = sign(XCALCSIG_FLAG_NON_ROAMABLE, text, sizeof(text), "", 0, &a);
	bool done_b = sign(XCALCSIG_FLAG_NON_ROAMABLE, text, 20, text + 20, sizeof(text) - 20, &b);
	bool done_c = sign(XCALCSIG_FLAG_NON_ROAMABLE, text, sizeof(text) - 1, "", 0, &c);
	bool done_d = sign(0, text, sizeof(text), "", 0, &d);
	TEST_CHECK("XCalculateSignatureBegin", "gives a handle (saved_preferences.cpp tests INVALID_HANDLE_VALUE)", done_a);
	TEST_CHECK("XCalculateSignatureUpdate", "data in pieces signs as in one", done_a && done_b && same_bytes(&a, &b, sizeof(a)));
	TEST_CHECK("XCalculateSignatureEnd", "different data signs differently", done_c && !same_bytes(&a, &c, sizeof(a)));
	TEST_CHECK("XCalculateSignatureBegin", "the non-roamable flag changes the signature", done_d && !same_bytes(&a, &d, sizeof(a)));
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
	static char directory_a[MAX_PATH];
	test_own_root();
	test_language();
	test_video();
	test_region_and_logon();
	test_campaign_players();
	test_launch_data();
	test_sections();
	test_float_state();
	test_saves_made();
	test_saves_listed();
	test_save_deleted();
	test_saves_order();
	test_no_content();
	test_content(directory_a);
	test_content_file(directory_a);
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
