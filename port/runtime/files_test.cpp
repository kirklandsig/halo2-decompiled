/* port/runtime/files_test.cpp: Tests the file, directory, attribute,
   free-space and search calls through the game's declarations.
   It checks the results and errors the game uses in files.cpp,
   file_search.cpp, async_file_tasks.cpp, saved_game_file_tasks.cpp
   and saved_game_storage_blocks.cpp.

   Start at main for the order of the tests. See copies_on_each_disk
   for when map copies reach disk and game_waits for how the runtime
   measures the time the game waits for its file thread.

   test.py sets HALO2_PORT_ROOT to a folder that holds its mark and
   three files in y/times whose timestamps it sets. The test writes
   on d: too, so it starts only in a marked folder (test_root.h). */

#include "test.h"
#include "test_root.h"
#include "host_paths.h"
#include "host_waits.h"

/* the host's own calls, to look at where the console paths landed
   (setenv is test.h's) */
extern "C" char *__cdecl getenv(const char *name);
/* the host's C library, as the compiler layer's fopen reaches it: on
   Windows through the runtime's own (host_windows_files.c) */
#ifndef __ELF__
#define fopen port_host_fopen
#endif
extern "C" void *__cdecl fopen(const char *name, const char *mode);
extern "C" char *__cdecl fgets(char *text, int count, void *file);
extern "C" int __cdecl fputs(const char *text, void *file);
extern "C" int __cdecl fclose(void *file);
/* where the hosts differ: glibc on Linux (ELF); on Windows the C library
   (msvcrt.dll), with its own names, its own ENAMETOOLONG and a text mode
   for "r" that reads a line's CR LF as LF, as the console's C library does */
#ifdef __ELF__
extern "C" int __cdecl access(const char *path, int mode);
extern "C" int __cdecl chmod(const char *path, unsigned int mode);
extern "C" int *__cdecl __errno_location(void);
static int host_errno() { return *__errno_location(); }
enum { HOST_ENAMETOOLONG = 36 };
static const char host_first_line[] = "first\r\n";
static bool host_same_path(const char *a, const char *b) { return test_same(a, b); }
#else
extern "C" int __cdecl _access(const char *path, int mode);
extern "C" int *__cdecl _errno(void);
static int access(const char *path, int mode) { return _access(path, mode); }
#define chmod port_host_chmod
extern "C" int __cdecl chmod(const char *path, unsigned int mode);
extern "C" __declspec(dllimport) void *__stdcall CreateFileW(const unsigned short *path, unsigned long access,
	unsigned long share, void *security, unsigned long disposition, unsigned long flags, void *pattern);
extern "C" __declspec(dllimport) long __stdcall NtClose(void *handle);
extern "C" int __cdecl port_host_wide_name(const char *path, unsigned short *wide, int size);
static int host_errno() { return *_errno(); }
enum { HOST_ENAMETOOLONG = 38 };
static const char host_first_line[] = "first\n";
/* a Windows file system ignores case: the path as the game spells it is
   found at once and names the same file, so the mapping keeps it */
static bool host_same_path(const char *a, const char *b)
{
	while (*a && (*a | 0x20) == (*b | 0x20))
	{
		a++;
		b++;
	}
	return *a == *b;
}
#endif

/* the host's flush, counted, and made to fail when asked (the linker puts it
   in the runtime's way). The runtime calls it on two threads */
static volatile LONG g_flushes, g_flushes_here, g_flushes_done; /* all, those on the game's own thread, successful simulated flushes */
static volatile bool g_fail_flush;
static volatile int g_flush_ms = -1; /* what a flush takes, in place of the host's own */
static volatile bool g_flush_held;   /* and one beside the game that takes until this is taken back, */
static volatile bool g_held_fails;   /* and then fails */
static volatile LONG g_written, g_on_disk; /* megabytes: written, and written before a flush that is done began */
static DWORD g_game_thread;
enum { HOST_FAILS = 5 }; /* EIO on both */
#ifdef __ELF__
#define HOST_WRITE(prefix) prefix##write
#define HOST_FLUSH(prefix) prefix##fsync
static void host_fails() { *__errno_location() = HOST_FAILS; }
#else
#define HOST_WRITE(prefix) prefix##_write
#define HOST_FLUSH(prefix) prefix##_commit
extern "C" unsigned long *__cdecl __doserrno(void);
static void host_fails()
{
	*_errno() = HOST_FAILS;
	*__doserrno() = 0;
}
#endif
#ifdef PORT_ARM64_32
typedef long long host_write_result;
#else
typedef int host_write_result;
#endif
static bool g_fail_write;
extern "C" host_write_result __cdecl HOST_WRITE(__real_)(int file, const void *bytes, unsigned int size);
extern "C" host_write_result __cdecl HOST_WRITE(__wrap_)(int file, const void *bytes, unsigned int size)
{
	if (!g_fail_write)
		return HOST_WRITE(__real_)(file, bytes, size);
	host_fails();
	return -1;
}

extern "C" int __cdecl HOST_FLUSH(__real_)(int file);
extern "C" int __cdecl HOST_FLUSH(__wrap_)(int file)
{
	const LONG covers = g_written;
	_InterlockedIncrement(&g_flushes);
	const bool beside = GetCurrentThreadId() != g_game_thread;
	if (!beside)
		_InterlockedIncrement(&g_flushes_here);
	if (!g_fail_flush && g_flush_ms >= 0)
	{
		if (g_flush_ms)
			Sleep(g_flush_ms);
		while (beside && g_flush_held)
			Sleep(1);
		if (beside && g_held_fails)
		{
			g_held_fails = false;
			host_fails();
			return -1;
		}
		if (covers > g_on_disk)
			g_on_disk = covers;
		_InterlockedIncrement(&g_flushes_done);
		return 0;
	}
	if (!g_fail_flush)
		return HOST_FLUSH(__real_)(file);
#ifdef __ELF__
	host_fails();
#else
	/* A flush denied by Windows comes back as a bad handle. */
	*_errno() = 9;
	*__doserrno() = 5;
#endif
	return -1;
}

/* the calendar's clock is an hour ahead if read during the write, and right
   from then on: a wait by that clock would run an hour longer */
static bool g_clock_set_back;
#ifdef PORT_ARM64_32
#define HOST_CLOCK(prefix) prefix##clock_gettime
#elif defined(__ELF__)
#define HOST_CLOCK(prefix) prefix##__clock_gettime64
#else
#define HOST_CLOCK(prefix) prefix##port_host_clock_gettime
#endif
extern "C" int __cdecl HOST_CLOCK(__real_)(int clock, long *time);
extern "C" int __cdecl HOST_CLOCK(__wrap_)(int clock, long *time)
{
	enum { CALENDAR = 0 }; /* CLOCK_REALTIME on both */
	const int result = HOST_CLOCK(__real_)(clock, time);
	if (g_clock_set_back && clock == CALENDAR)
	{
		time[0] += 3600; /* its seconds */
		g_clock_set_back = false;
	}
	return result;
}

/* how often the runtime listed a folder */
static int g_listings;
#ifdef __ELF__
enum { HOST_DENIED = 13 }; /* EACCES */
static int g_list_error;
extern "C" void *__cdecl __real_readdir64(void *directory);
extern "C" void *__cdecl __wrap_readdir64(void *directory)
{
	if (g_list_error == HOST_FAILS)
	{
		host_fails();
		return NULL;
	}
	return __real_readdir64(directory);
}
#define HOST_LIST(prefix) prefix##opendir
#else
#define HOST_LIST(prefix) prefix##port_host_opendir
#endif
extern "C" void *__cdecl HOST_LIST(__real_)(const char *folder);
extern "C" void *__cdecl HOST_LIST(__wrap_)(const char *folder)
{
	g_listings++;
#ifdef __ELF__
	if (g_list_error == HOST_DENIED)
	{
		*__errno_location() = g_list_error;
		return NULL;
	}
#endif
	return HOST_LIST(__real_)(folder);
}

/* Simulates a file system that allocates disk space when a file grows,
   as a memory stick's file system does. The linker redirects the runtime's
   calls here. The test records the largest file length the runtime requests. */
static bool g_fills_room;
static long long g_longest_length;
#ifdef __ELF__
extern "C" int __cdecl fallocate64(int file, int mode, long long offset, long long size);
extern "C" int __cdecl __real_ftruncate64(int file, long long size);
extern "C" int __cdecl __wrap_ftruncate64(int file, long long size)
{
	const int result = __real_ftruncate64(file, size);
	if (size > g_longest_length)
		g_longest_length = size;
	if (g_fills_room && !result && size)
		fallocate64(file, 0, 0, size);
	return result;
}
#else
static bool g_little_room; /* less than all copies of the maps may take */
extern "C" int __cdecl __wrap_port_host_disk_fills_room(int)
{
	return g_fills_room;
}
extern "C" int __cdecl __wrap_port_copies_fit(void)
{
	return !g_little_room;
}
extern "C" int __cdecl __real_port_host_ftruncate(int file, long long size);
extern "C" int __cdecl __wrap_port_host_ftruncate(int file, long long size)
{
	if (size > g_longest_length)
		g_longest_length = size;
	return __real_port_host_ftruncate(file, size);
}
#endif

/* lets the held flush go on, three tenths of a second later */
static DWORD WINAPI disk_goes_on(void *)
{
	Sleep(300);
	g_flush_held = false;
	return 0;
}

#ifndef __ELF__
/* the runtime's rule for the root (runtime.h), and the call that asks
   Windows for the user's folder (lld-link's /wrap), which can be told to
   have none */
extern "C" int __cdecl port_drive_folder(char drive, char *folder, unsigned long size);
extern "C" int __cdecl port_root_folder(char *folder, unsigned long size);
extern "C" int __cdecl port_host_program_folder(char *folder, unsigned long size);
extern "C" int __cdecl __real_port_host_user_folder(char *folder, unsigned long size);
static bool g_no_user_folder;
extern "C" int __cdecl __wrap_port_host_user_folder(char *folder, unsigned long size)
{
	return g_no_user_folder ? -1 : __real_port_host_user_folder(folder, size);
}

/* where the saves are with no setting that names a folder. Only the names
   are looked at: nothing is made there */
static void roots()
{
	static char root[600], local[600], folder[600], want[620];
	const char *value = getenv("LOCALAPPDATA");
	setenv("HALO2_PORT_DRIVE_Q", "E:\\", 1);
	TEST_CHECK("port_drive_folder", "a whole drive keeps its root separator",
		port_drive_folder('q', folder, sizeof(folder)) == 0 && test_same(folder, "E:/"));
	setenv("HALO2_PORT_DRIVE_Q", "", 1);
	test_copy(root, getenv("HALO2_PORT_ROOT"));
	test_copy(local, value ? value : "");
	setenv("HALO2_PORT_ROOT", "", 1);
	setenv("LOCALAPPDATA", "x:\\a user\\local", 1);
	TEST_CHECK("port_root_folder", "LOCALAPPDATA's folder, where nothing names another", port_root_folder(folder, sizeof(folder)) == 0 &&
		test_same(folder, "x:\\a user\\local/halo2-port"));
	setenv("LOCALAPPDATA", "", 1);
	/* (the runtime asks once for as long as the program runs) */
	const bool none = getenv("HALO2_PORT_TEST_MODE") && test_same(getenv("HALO2_PORT_TEST_MODE"), "no-user-folder");
	g_no_user_folder = none;
	if ((none ? port_host_program_folder(want, 600) : __real_port_host_user_folder(want, 600)) != 0)
		want[0] = 0;
	const bool whole = want[0] && want[1] == ':' && want[2] == '\\' && want[3];
	test_copy(want + test_length(want), "/halo2-port");
	TEST_CHECK("port_root_folder", none ? "without it, and with none in Windows's own list, the folder the program is in" :
		"without it the folder Windows itself names", whole && port_root_folder(folder, sizeof(folder)) == 0 && test_same(folder, want));
	TEST_CHECK("port_root_folder", "the same when it is asked again", port_root_folder(folder, sizeof(folder)) == 0 && test_same(folder, want));
	setenv("LOCALAPPDATA", local, 1);
	setenv("HALO2_PORT_ROOT", root, 1);
}
#endif

static char g_root[512];

/* the host path under the test's root, overwritten by the next call */
static const char *host(const char *relative)
{
	static char path[1024];
	test_copy(path, g_root);
	test_copy(path + test_length(path), "/");
	test_copy(path + test_length(path), relative);
	return path;
}

/* a drive that is all of a disk, whose name has to keep its last mark (C: alone
   is whichever folder of it the program is in), and folders made with their
   parents, named as the host's own programs name them */
extern "C" void __cdecl port_make_folders(const char *folder);
static void disks_and_folders()
{
	static char mapped[600], made[600];
#ifdef __ELF__
	const char *const disk = "/", *const there = "etc", *const top = "/", *const folder = "/etc", *const nested = "/new above/new below";
#else
	const char *const disk = "C:\\", *const there = "windows", *const top = "C:/", *const folder = "C:/windows", *const nested = "\\new above\\new below";
#endif
	char inside[32] = "x:\\";
	setenv("HALO2_PORT_DRIVE_X", disk, 1);
	test_copy(inside + 3, there);
	TEST_CHECK("port_host_path", "a drive that is a whole disk is its top folder", port_host_path("x:\\", mapped, sizeof(mapped)) == 0 &&
		test_same(mapped, top));
	TEST_CHECK("port_host_path", "and a folder in it is found there", port_host_path(inside, mapped, sizeof(mapped)) == 0 &&
		host_same_path(test_same(disk, "/") && mapped[1] == '/' ? mapped + 1 : mapped, folder) && access(mapped, 0) == 0);
	setenv("HALO2_PORT_DRIVE_X", "", 1);
	test_copy(made, g_root);
	test_copy(made + test_length(made), nested);
	port_make_folders(made);
	TEST_CHECK("port_make_folders", "a folder in a new folder, named as the host names it", access(made, 0) == 0);
}

static HANDLE create(const char *path, DWORD access_mode, DWORD disposition, DWORD flags)
{
	return CreateFileA(path, access_mode, 0, NULL, disposition, flags, NULL);
}

static bool bytes_are(const char *bytes, long count, char value)
{
	while (count > 0 && *bytes == value)
	{
		bytes++;
		count--;
	}
	return count == 0;
}

/* The platform header names only the seek methods the game uses. */
enum { FROM_CURRENT_POSITION = 1 };

static bool sized(HANDLE file, DWORD length)
{
	return SetFilePointer(file, (LONG)length, NULL, FILE_BEGIN) == length && SetEndOfFile(file);
}

/* The file of a map's copy, as the game opens it (cache_files_open_slots,
   cache_file_reads.cpp): its whole length first, then as many bytes as a map
   has, its header last. */
enum { WHOLE = 0x5000000, MAP = 0x180000, HEADER = 0x800 };
enum { MAP_SIGNATURE = 0x68656164, MAP_VERSION = 8 };
static const char g_copy[] = "n:\\cache003.map";
static char g_page[0x1000]; /* what is read back of it */

static HANDLE open_unbuffered(const char *name)
{
	return create(name, GENERIC_READ | GENERIC_WRITE, OPEN_ALWAYS, FILE_FLAG_NO_BUFFERING);
}

/* reads ASKED bytes from POSITION on into g_page, which held 'k' before: whether COUNT of them came */
static bool page_at(HANDLE file, DWORD position, DWORD asked, DWORD count)
{
	DWORD done = 0;
	test_fill(g_page, 'k', sizeof(g_page));
	return SetFilePointer(file, (LONG)position, NULL, FILE_BEGIN) == position && ReadFile(file, g_page, asked, &done, NULL) && done == count;
}

/* on a disk that writes empty room out, as a stick does, only what was written goes to it */
static void copy_on_a_stick()
{
	static char piece[0x80000];
	static const DWORD header[3] = {MAP_SIGNATURE, MAP_VERSION, HEADER + MAP};
	DWORD count = 0;
	g_longest_length = 0;
	HANDLE file = open_unbuffered(g_copy);
	bool good = GetFileSize(file, NULL) == 0 && sized(file, WHOLE) && GetFileSize(file, NULL) == WHOLE;
	TEST_CHECK("SetEndOfFile", "a map's copy on a disk that writes empty room out: it has the length, and the disk is not given it",
		good && g_longest_length <= 0x200000);
	test_fill(piece, 'm', sizeof(piece));
	SetFilePointer(file, 0, NULL, FILE_BEGIN);
	WriteFile(file, piece, HEADER, &count, NULL);
	good = page_at(file, 0, 0x1000, 0x1000) && bytes_are(g_page, HEADER, 'm') && bytes_are(g_page + HEADER, 0x800, 0) &&
		SetFilePointer(file, 0, NULL, FROM_CURRENT_POSITION) == 0x1000;
	TEST_CHECK("ReadFile", "there, across what was written: zeros after it, and the position goes on", good);
	good = page_at(file, WHOLE - 0x10, 0x20, 0x10) && bytes_are(g_page, 0x10, 0) && bytes_are(g_page + 0x10, 0x10, 'k') &&
		ReadFile(file, g_page, 0x20, &count, NULL) && count == 0;
	TEST_CHECK("ReadFile", "there, across the length the game gave: no more than that", good);
	SetFilePointer(file, HEADER, NULL, FILE_BEGIN);
	for (int at = 0; at < MAP; at += sizeof(piece))
		WriteFile(file, piece, sizeof(piece), &count, NULL);
	SetFilePointer(file, 0, NULL, FILE_BEGIN);
	WriteFile(file, header, sizeof(header), &count, NULL);
	CloseHandle(file);

	g_longest_length = 0;
	file = open_unbuffered(g_copy);
	good = GetFileSize(file, NULL) == WHOLE && g_longest_length <= HEADER + MAP + 0x100000 && page_at(file, 0, HEADER, HEADER) &&
		memcmp(g_page, header, sizeof(header[0])) == 0 && g_page[HEADER - 1] == 'm';
	TEST_CHECK("GetFileSize", "such a copy at the next start: the whole length, and the map is in it", good);
	CloseHandle(file);
}

/* the copy that the stick had, on another disk */
static void copy_on_any_other_disk()
{
	g_longest_length = 0;
	HANDLE file = open_unbuffered(g_copy);
	bool good = GetFileSize(file, NULL) == WHOLE && !g_longest_length;
	TEST_CHECK("GetFileSize", "a short copy on any other disk, where a folder was moved to: the whole length too", good);
	good = sized(file, WHOLE) && GetFileSize(file, NULL) == WHOLE && g_longest_length == WHOLE;
	TEST_CHECK("SetEndOfFile", "a map's copy on any other disk: it gets the whole length", good);
#ifndef __ELF__
	good = sized(file, HEADER + MAP);
	g_little_room = true;
	g_longest_length = 0;
	good = good && sized(file, WHOLE) && GetFileSize(file, NULL) == WHOLE && !g_longest_length;
	g_little_room = false;
	TEST_CHECK("SetEndOfFile", "a Windows disk with too little room for all copies: it is not given the length", good);
#endif
	sized(file, HEADER);
	CloseHandle(file);

	file = open_unbuffered(g_copy);
	TEST_CHECK("GetFileSize", "a copy that is shorter than its own map: its length as it is, so the game makes it anew", GetFileSize(file, NULL) == HEADER);
	CloseHandle(file);
	DeleteFileA(g_copy);
}

/* Tests the lengths the game sees and the disk receives for map copies and ordinary files. */
static void copy_lengths()
{
	g_fills_room = true;
	copy_on_a_stick();
	g_fills_room = false;
	copy_on_any_other_disk();

	g_fills_room = true;
	HANDLE file = open_unbuffered("z:\\test\\other.bin");
	g_longest_length = 0;
	const bool good = sized(file, WHOLE / 16) && GetFileSize(file, NULL) == WHOLE / 16 && g_longest_length == WHOLE / 16;
	TEST_CHECK("SetEndOfFile", "any other file on a disk that writes empty room out has its length on it", good);
	CloseHandle(file);
	DeleteFileA("z:\\test\\other.bin");
	g_fills_room = false;
}

/* a file of four bytes that may only be read, as one from a backup can be, and the game's open of it */
static HANDLE open_marked(const char *name, const char *host_name)
{
	DWORD count;
	HANDLE file = create(name, GENERIC_WRITE, CREATE_ALWAYS, 0);
	WriteFile(file, "kept", 4, &count, NULL);
	CloseHandle(file);
	chmod(host_name, 0400);
	return open_unbuffered(name);
}

static void marked_files()
{
	HANDLE file = open_marked("z:\\marked.bin", host("z/marked.bin"));
	TEST_CHECK("CreateFileA", "a file of the game's own that may not be written to: the mark is taken off, and it has what it had",
		file != INVALID_HANDLE_VALUE && GetFileSize(file, NULL) == 4);
	CloseHandle(file);
	DeleteFileA("z:\\marked.bin");
	file = open_marked("d:\\marked.bin", host("d/marked.bin"));
	TEST_CHECK("CreateFileA", "one of the player's stays as it is", file == INVALID_HANDLE_VALUE && GetLastError() == ERROR_ACCESS_DENIED);
	chmod(host("d/marked.bin"), 0600);
	DeleteFileA("d:\\marked.bin");
}

#ifndef __ELF__
/* a program that copies the folder reads a new file, and lets nobody write to it meanwhile */
static void *held_by_another(const char *name, const char *host_name)
{
	unsigned short wide[1100];
	CloseHandle(create(name, GENERIC_WRITE, CREATE_ALWAYS, 0));
	port_host_wide_name(host(host_name), wide, 1100);
	return CreateFileW(wide, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
}

enum { HELD_FILES = 3 };

static DWORD WINAPI let_go_later(void *held)
{
	Sleep(1500);
	for (int i = 0; i < HELD_FILES; i++)
		NtClose(((void **)held)[i]);
	return 0;
}

static void held_files()
{
	/* what the game opens once, as it starts */
	static const char *const names[HELD_FILES] = {"z:\\preferences.dat", "n:\\savegame0.bin", g_copy};
	void *held[HELD_FILES] = {held_by_another(names[0], "z/preferences.dat"), held_by_another(names[1], "n/savegame0.bin"),
		held_by_another(names[2], "n/cache003.map")};
	HANDLE thread = CreateThread(NULL, 0, let_go_later, held, 0, NULL);
	HANDLE files[HELD_FILES] = {create(names[0], GENERIC_READ | GENERIC_WRITE, OPEN_ALWAYS, 0),
		create(names[1], GENERIC_READ | GENERIC_WRITE, OPEN_ALWAYS, 0), open_unbuffered(names[2])};
	TEST_CHECK("CreateFileA", "the settings that another program reads just now: opened when that is done", files[0] != INVALID_HANDLE_VALUE);
	TEST_CHECK("CreateFileA", "a level's checkpoints", files[1] != INVALID_HANDLE_VALUE);
	TEST_CHECK("CreateFileA", "a map's copy", files[2] != INVALID_HANDLE_VALUE);
	WaitForSingleObject(thread, INFINITE);
	CloseHandle(thread);
	for (int i = 0; i < HELD_FILES; i++)
	{
		CloseHandle(files[i]);
		DeleteFileA(names[i]);
	}

	/* a list the game writes as it plays, on the one thread that reads its textures and sounds */
	static const char list[] = "z:\\player_configuration_cache.dat";
	void *reader = held_by_another(list, "z/player_configuration_cache.dat");
	const DWORD begun = GetTickCount();
	TEST_CHECK("CreateFileA", "a list the game writes as it plays is not waited for",
		create(list, GENERIC_WRITE, OPEN_ALWAYS, 0) == INVALID_HANDLE_VALUE && GetTickCount() - begun < 5000);
	NtClose(reader);
	DeleteFileA(list);
}
#endif

static char g_bytes[1000], g_back[1000]; /* what the tests write, and read back */

static void made_folders()
{
	/* a missing folder: path not found (file_ref_open) */
	HANDLE file = create("z:\\test\\a.bin", GENERIC_WRITE, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL);
	TEST_CHECK("CreateFileA", "fails with INVALID_HANDLE_VALUE in a missing folder", file == INVALID_HANDLE_VALUE);
	TEST_CHECK("CreateFileA", "a missing folder is ERROR_PATH_NOT_FOUND", GetLastError() == ERROR_PATH_NOT_FOUND);

	TEST_CHECK("CreateDirectoryA", "makes a folder", CreateDirectoryA("z:\\test", NULL) != 0);
	TEST_CHECK("CreateDirectoryA", "fails on one that exists", CreateDirectoryA("z:\\test", NULL) == 0);
	TEST_CHECK("CreateDirectoryA", "the drive alone exists (async_open_task_run makes \"d:\" first)", CreateDirectoryA("z:", NULL) == 0);
	TEST_CHECK("CreateDirectoryA", "lands in <root>/z (the path mapping)", access(host("z/test"), 0) == 0);
}

/* write, size, move, truncate (file_copy_open, file_ref_truncate) */
static void written_file()
{
	DWORD count;
	HANDLE file = create("z:\\test\\a.bin", GENERIC_WRITE, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL);
	TEST_CHECK("CreateFileA", "CREATE_ALWAYS makes a file", file != INVALID_HANDLE_VALUE && file != NULL);
	TEST_CHECK("WriteFile", "writes every byte", WriteFile(file, g_bytes, 1000, &count, NULL) != 0 && count == 1000);
	DWORD high = 5;
	TEST_CHECK("GetFileSize", "returns the size", GetFileSize(file, &high) == 1000 && high == 0);
	TEST_CHECK("GetFileSize", "with NULL for the high word", GetFileSize(file, NULL) == 1000);
	SetLastError(ERROR_SHARING_VIOLATION);
	TEST_CHECK("SetFilePointer", "returns the new position", SetFilePointer(file, 100, NULL, FILE_BEGIN) == 100);
	TEST_CHECK("SetFilePointer", "a move that works leaves ERROR_SUCCESS (file_copy_open)", GetLastError() == ERROR_SUCCESS);
	TEST_CHECK("SetEndOfFile", "ends the file at the position", SetEndOfFile(file) != 0 && GetFileSize(file, NULL) == 100);
	TEST_CHECK("SetFilePointer", "FILE_END gives the size (file_ref_open's append)", SetFilePointer(file, 0, NULL, FILE_END) == 100);
	FlushFileBuffers(file);
	TEST_CHECK("FlushFileBuffers", "returns", true);
	TEST_CHECK("CloseHandle", "closes a file", CloseHandle(file) != 0);
	TEST_CHECK("WriteFile", "fails on a closed handle", WriteFile(file, g_bytes, 10, &count, NULL) == 0 && count == 0);
	TEST_CHECK("CreateFileA", "lands in <root>/z/test (the path mapping)", access(host("z/test/a.bin"), 0) == 0);
}

/* read (file_ref_read) */
static void read_file()
{
	DWORD count;
	HANDLE file = create("z:\\test\\a.bin", GENERIC_READ, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN);
	TEST_CHECK("CreateFileA", "OPEN_EXISTING opens a file", file != INVALID_HANDLE_VALUE);
	test_fill(g_back, 0, sizeof(g_back));
	TEST_CHECK("ReadFile", "reads what was written", ReadFile(file, g_back, 50, &count, NULL) != 0 &&
		count == 50 && memcmp(g_back, g_bytes, 50) == 0);
	count = 12345;
	TEST_CHECK("ReadFile", "at the end: success with a short count", ReadFile(file, g_back, 100, &count, NULL) != 0 && count == 50);
	TEST_CHECK("ReadFile", "past the end: success with 0", ReadFile(file, g_back, 100, &count, NULL) != 0 && count == 0);
	TEST_CHECK("SetFilePointer", "moves back for a read (file_ref_seek)", SetFilePointer(file, 10, NULL, FILE_BEGIN) == 10 &&
		ReadFile(file, g_back, 1, &count, NULL) && count == 1 && g_back[0] == g_bytes[10]);
	CloseHandle(file);
	TEST_CHECK("ReadFile", "fails on a closed handle", ReadFile(file, g_back, 1, &count, NULL) == 0);
}

/* one file through two handles, and a write read back through its own
   handle (async_file_tasks.cpp's copy writes a cache file's chunks and
   the load reads one back through the same handle): each handle keeps
   a position of its own (each CreateFileA opens the host file anew),
   and bytes a write has returned are read at once through either
   handle, with no flush */
static void two_handles()
{
	DWORD count;
	HANDLE writer = create("z:\\test\\shared.bin", GENERIC_READ | GENERIC_WRITE, CREATE_ALWAYS, 0);
	HANDLE reader = create("z:\\test\\shared.bin", GENERIC_READ, OPEN_EXISTING, 0);
	TEST_CHECK("CreateFileA", "opens one file twice, as two handles",
		writer != INVALID_HANDLE_VALUE && reader != INVALID_HANDLE_VALUE && writer != reader);
	test_fill(g_back, 0, sizeof(g_back));
	bool own = WriteFile(writer, g_bytes, 300, &count, NULL) && count == 300 &&
		ReadFile(reader, g_back, 100, &count, NULL) && count == 100 &&
		SetFilePointer(writer, 0, NULL, FROM_CURRENT_POSITION) == 300 &&
		SetFilePointer(reader, 0, NULL, FROM_CURRENT_POSITION) == 100;
	TEST_CHECK("SetFilePointer", "two handles to one file keep positions of their own", own);
	TEST_CHECK("ReadFile", "reads at once, through a second handle, what the first wrote", memcmp(g_back, g_bytes, 100) == 0);
	test_fill(g_back, 0, sizeof(g_back));
	bool again = SetFilePointer(writer, 200, NULL, FILE_BEGIN) == 200 &&
		WriteFile(writer, g_bytes + 500, 100, &count, NULL) && count == 100 &&
		SetFilePointer(writer, 200, NULL, FILE_BEGIN) == 200 && ReadFile(writer, g_back, 100, &count, NULL) && count == 100;
	TEST_CHECK("ReadFile", "reads back at once, through the same handle, what it wrote over older bytes",
		again && memcmp(g_back, g_bytes + 500, 100) == 0);
	test_fill(g_back, 0, sizeof(g_back));
	again = SetFilePointer(reader, 200, NULL, FILE_BEGIN) == 200 && ReadFile(reader, g_back, 100, &count, NULL) && count == 100;
	TEST_CHECK("ReadFile", "and the second handle reads the new bytes too", again && memcmp(g_back, g_bytes + 500, 100) == 0);
	CloseHandle(reader);
	CloseHandle(writer);
	DeleteFileA("z:\\test\\shared.bin"); /* (searches counts the folder's files) */
}

/* a map's copy: opened unbuffered, written 1 MB at a time and flushed at
   its end. On the console the bytes are on the disk as they are written;
   here a thread of the runtime's flushes them 4 MB and more at a time
   beside the game's, which reads the textures and sounds too. The write
   that begins a flush waits for its end where the disk is quick about it.
   On a slow disk a write waits a moment once 16 MB more are behind, and
   for the flush only at 32. A file opened the usual way is flushed when
   the game asks, and not before */

/* Unbuffered map copies on three kinds of disk and an ordinary buffered file. */
enum copy_case { QUICK, BUFFERED_FILE, SLOW, STOPPED, COPY_CASES };
enum { BEGINS = 4, MOST = 32 }; /* megabytes: a flush's least, and a write's wait for its end */
enum { WAITED = 500 };

struct copy_run
{
	int beside, here, last, left; /* flushes beside the game's thread, on it, at the game's own flush; megabytes behind the disk after that */
	DWORD longest;                /* milliseconds of the longest write; one of WAITED waits for the disk */
	bool wrote;
};
static int g_begun_by_a_write, g_done_with_it; /* flushes on the quick disk; those that were done when the write returned */
static unsigned char g_piece[1 << 20];

static HANDLE open_copy(DWORD way)
{
	return create("z:\\test\\copy.bin", GENERIC_READ | GENERIC_WRITE, OPEN_ALWAYS, way);
}

static bool write_copy(HANDLE file, DWORD size)
{
	DWORD count;
	return WriteFile(file, g_piece, size, &count, NULL) && count == size;
}

/* the megabytes of a copy, and the game's flush at its end */
static void fill_copy(HANDLE file, copy_case which, copy_run *run)
{
	/* (the held disk: up to the last write that may go on without it) */
	const int pieces = which == STOPPED ? BEGINS + MOST - 1 : 30;
	g_flushes = g_flushes_here = g_flushes_done = g_written = g_on_disk = 0;
	g_flush_ms = which == SLOW ? 600 : which == QUICK ? 20 : 0;
	g_flush_held = which == STOPPED;
	run->longest = 0;
	run->wrote = true;
	for (int i = 0; i < pieces; i++)
	{
		const DWORD begun = GetTickCount();
		const LONG before = g_flushes;
		_InterlockedIncrement(&g_written);
		g_clock_set_back = which == SLOW;
		run->wrote = write_copy(file, sizeof(g_piece)) && run->wrote;
		if (GetTickCount() - begun > run->longest)
			run->longest = GetTickCount() - begun;
		if (which == QUICK && g_flushes != before)
		{
			g_begun_by_a_write++;
			g_done_with_it += g_flushes_done == g_flushes;
		}
	}
	run->here = g_flushes_here;
	run->beside = g_flushes - run->here;
	g_flush_held = g_clock_set_back = false;
	FlushFileBuffers(file);
	run->last = g_flushes_here - run->here;
	run->left = g_written - g_on_disk;
	g_flush_ms = -1;
}

/* a flush that fails on the way, on the other thread: one of the next writes tells it */
static void failed_flush_on_the_way(HANDLE file)
{
	g_fail_flush = true;
	for (int i = 0; i < BEGINS; i++)
		write_copy(file, sizeof(g_piece));
	bool failed = false;
	for (int i = 0; i < 12000 && !failed; i++)
	{
		Sleep(5);
		failed = !write_copy(file, 0x800);
	}
	g_fail_flush = false;
	FlushFileBuffers(file);
	write_copy(file, 0x800);
	TEST_CHECK("WriteFile", "an unbuffered file: a flush on the way that fails makes a later write fail", failed);
}

/* the header that calls a map's copy whole comes after a flush the game does not ask the result of */
static void failed_flush_before_the_header(HANDLE file, copy_case which)
{
	g_fail_flush = true;
	FlushFileBuffers(file);
	g_fail_flush = false;
	const bool first = write_copy(file, 0x800), second = write_copy(file, 0x800);
	if (which == QUICK || which == BUFFERED_FILE)
		TEST_CHECK("WriteFile", which == QUICK ? "an unbuffered file: after a flush that failed the next write fails, and the one after it does not"
			: "any other file: a flush that failed fails no later write", first == (which == BUFFERED_FILE) && second);
}

static void copies_on_each_disk()
{
	copy_run runs[COPY_CASES];
	bool wrote = true;
	g_game_thread = GetCurrentThreadId();
	for (int i = 0; i < COPY_CASES; i++)
	{
		const copy_case which = (copy_case)i;
		copy_run &run = runs[which];
		HANDLE file = open_copy(which == BUFFERED_FILE ? FILE_FLAG_SEQUENTIAL_SCAN : FILE_FLAG_NO_BUFFERING);
		fill_copy(file, which, &run);
		/* (a busy PC may hold up one write in a copy: a runtime that waits does so in each) */
		const bool slow_disk = which == SLOW || which == STOPPED;
		for (int again = 0; again < 4 && slow_disk && run.wrote && run.longest >= WAITED; again++)
			fill_copy(file, which, &run);
		wrote = wrote && run.wrote;
		if (which == QUICK)
			failed_flush_on_the_way(file);
		failed_flush_before_the_header(file, which);
		CloseHandle(file);
		TEST_CHECK("DeleteFileA", "the file of a copy, closed right after its last flush", DeleteFileA("z:\\test\\copy.bin"));
	}
	const copy_run &quick = runs[QUICK], &buffered = runs[BUFFERED_FILE], &slow = runs[SLOW], &stopped = runs[STOPPED];
	printf("     30 MB: %d flushes beside the game on a quick disk, %d on a slow one; the longest write %lu, %lu and %lu ms on one that is held up\n",
		quick.beside, slow.beside, quick.longest, slow.longest, stopped.longest);
	TEST_CHECK("WriteFile", "30 MB into an unbuffered file: flushed on the way, and never by the thread that writes",
		wrote && quick.beside >= 5 && slow.beside >= 1 && stopped.beside == 1 && !quick.here && !slow.here && !stopped.here);
	/* (more than half: a busy PC may make a quick flush a slow one) */
	TEST_CHECK("WriteFile", "a quick disk: the write that begins a flush returns when that is done", g_begun_by_a_write >= 5 && 2 * g_done_with_it > g_begun_by_a_write);
	TEST_CHECK("WriteFile", "no write waits for a slow disk's flush, also when the calendar's clock is set back, nor for one that never ends", slow.longest < WAITED && stopped.longest < WAITED);
	TEST_CHECK("FlushFileBuffers", "the game's own flush: once more, and nothing is behind the disk after it",
		quick.last == 1 && slow.last == 1 && stopped.last == 1 && !quick.left && !slow.left && !stopped.left);
	TEST_CHECK("WriteFile", "30 MB into any other file: flushed when the game asks alone", buffered.beside + buffered.here == 0 && buffered.last == 1);
}

/* 31 MB ahead of a disk that is held up: the next write waits for it */
static void copy_ahead_of_its_disk()
{
	HANDLE file = open_copy(FILE_FLAG_NO_BUFFERING);
	bool wrote = true;
	g_flush_ms = 0;
	g_flush_held = true;
	for (int i = 0; i < BEGINS + MOST - 1; i++)
		wrote = write_copy(file, sizeof(g_piece)) && wrote;
	const DWORD begun = GetTickCount();
	HANDLE disk = CreateThread(NULL, 0, disk_goes_on, NULL, 0, NULL);
	wrote = write_copy(file, sizeof(g_piece)) && wrote;
	TEST_CHECK("WriteFile", "32 MB ahead of a disk that is held up: the next write waits until it goes on", wrote && !g_flush_held && GetTickCount() - begun >= 250);
	WaitForSingleObject(disk, INFINITE);
	CloseHandle(disk);
	FlushFileBuffers(file); /* and none of this file's runs on into the next check */
	CloseHandle(file);
	DeleteFileA("z:\\test\\copy.bin");
}

/* the game's flush comes while one runs beside it that will fail */
static void flush_beside_a_failing_one(bool write_fails)
{
	HANDLE file = open_copy(FILE_FLAG_NO_BUFFERING);
	g_flushes = 0;
	g_flush_ms = 0;
	g_flush_held = g_held_fails = true;
	for (int i = 0; i < BEGINS; i++)
		write_copy(file, sizeof(g_piece));
	for (int i = 0; i < 1000 && !g_flushes; i++)
		Sleep(1);
	if (write_fails)
	{
		g_fail_write = true;
		const bool wrote = write_copy(file, sizeof(g_piece));
		g_fail_write = false;
		TEST_CHECK("WriteFile", "the map write failed during the flush", !wrote);
	}
	HANDLE disk = CreateThread(NULL, 0, disk_goes_on, NULL, 0, NULL);
	FlushFileBuffers(file);
	const bool header = write_copy(file, 0x800), again = write_copy(file, 0x800);
	if (write_fails)
		TEST_CHECK("WriteFile", "a late failure of the same copy does not cost another try", header && again);
	else
		TEST_CHECK("FlushFileBuffers", "the last flush waits for the one beside it and its failure prevents the header", !header && again);
	WaitForSingleObject(disk, INFINITE);
	CloseHandle(disk);
	g_flush_held = g_held_fails = false;
	g_flush_ms = -1;
	CloseHandle(file);
	DeleteFileA("z:\\test\\copy.bin");
}

/* ---- the game waits for its file thread (game_waits.c) ---- */

static volatile bool g_file_work_begun, g_file_work_done;
static volatile bool g_flush_left;      /* write_a_copy_that_flushes ended before the one flush it had begun, */
static volatile DWORD g_write_ms;       /* and after so many milliseconds */

static DWORD WINAPI write_a_copy_that_flushes(void *file)
{
	const DWORD begun = GetTickCount();
	g_file_work_begun = true;
	for (int i = 0; i < BEGINS; i++)
		write_copy((HANDLE)file, sizeof(g_piece));
	g_flush_left = g_flushes == 1 && !g_flushes_done;
	g_write_ms = GetTickCount() - begun;
	g_file_work_done = true;
	return 0;
}

static DWORD WINAPI read_for_a_while(void *file)
{
	const DWORD begun = GetTickCount();
	DWORD count;
	g_file_work_begun = true;
	while (GetTickCount() - begun < 100)
	{
		SetFilePointer((HANDLE)file, 0, NULL, FILE_BEGIN);
		ReadFile((HANDLE)file, g_piece, sizeof(g_piece), &count, NULL);
	}
	g_file_work_done = true;
	return 0;
}

static DWORD WINAPI read_after_a_while(void *file)
{
	g_file_work_begun = true;
	Sleep(150);
	return read_for_a_while(file);
}

static DWORD WINAPI no_file_work(void *)
{
	g_file_work_begun = true;
	Sleep(60);
	g_file_work_done = true;
	return 0;
}

/* Runs WORK on another thread and calls SwitchToThread until it finishes,
   as the game does. Returns the kind of work with the most recorded wait time.
   Sets *whole to true if the total covers at least half the measured wait
   and exceeds it by at most two milliseconds. */
static int waited_for(DWORD (WINAPI *work)(void *), HANDLE file, bool *whole)
{
	port_game_waits before, after;
	int most = 0;
	unsigned long long sum = 0;
	port_host_game_waits(&before);
	g_file_work_begun = g_file_work_done = false;
	HANDLE thread = CreateThread(NULL, 0, work, file, 0, NULL);
	/* (a busy PC may begin the thread late) */
	while (!g_file_work_begun)
		Sleep(1);
	const DWORD begun = GetTickCount();
	while (!g_file_work_done)
		SwitchToThread();
	const DWORD waited = GetTickCount() - begun;
	WaitForSingleObject(thread, INFINITE);
	CloseHandle(thread);
	port_host_game_waits(&after);
	for (int i = 0; i < PORT_WORKS; i++)
	{
		after.ns[i] -= before.ns[i];
		sum += after.ns[i];
		if (after.ns[i] > after.ns[most])
			most = i;
	}
	/* (a tick more on each side; a busy PC stops the thread between two turns, too) */
	*whole = sum <= (waited + 2) * 1000000ull && 2 * sum >= waited * 1000000ull;
	return most;
}

/* whether the runtime counts it as KIND; a busy PC may stop either thread for long in the middle, so with some tries. A
   flush that an earlier one left has to be over, or the next begins none to wait for */
static bool waited_for_kind(DWORD (WINAPI *work)(void *), HANDLE file, int kind, bool *whole)
{
	for (int i = 0; i < 10; i++)
	{
		if (file)
			FlushFileBuffers(file);
		if (waited_for(work, file, whole) == kind)
			return true;
	}
	return false;
}

static void game_waits()
{
	bool whole[4];
	port_game_waits before, after;
	HANDLE checkpoint = create("n:\\savegame1.bin", GENERIC_READ | GENERIC_WRITE, OPEN_ALWAYS, 0);
	HANDLE copy = create("z:\\cache001.map", GENERIC_READ | GENERIC_WRITE, OPEN_ALWAYS, FILE_FLAG_NO_BUFFERING);
	write_copy(checkpoint, sizeof(g_piece));
	port_host_game_waits(&before);
	TEST_CHECK("SwitchToThread", "a wait for the checkpoint is counted as one", waited_for_kind(read_for_a_while, checkpoint, PORT_WORK_CHECKPOINT, &whole[0]));
	g_flush_ms = 100;
	TEST_CHECK("SwitchToThread", "a wait behind a map's copy that goes to the disk", waited_for_kind(write_a_copy_that_flushes, copy, PORT_WORK_COPY, &whole[1]));
	g_flush_ms = -1;
	TEST_CHECK("SwitchToThread", "a wait for a map's data", waited_for_kind(read_for_a_while, copy, PORT_WORK_LEVEL, &whole[2]));
	TEST_CHECK("SwitchToThread", "a wait with no file in anybody's hand", waited_for_kind(no_file_work, NULL, PORT_WORK_NONE, &whole[3]));
	TEST_CHECK("SwitchToThread", "each wait is counted whole, and once", whole[0] && whole[1] && whole[2] && whole[3]);
	TEST_CHECK("SwitchToThread", "a wait that begins before the file thread does has its file's name", waited_for_kind(read_after_a_while, copy, PORT_WORK_LEVEL, &whole[2]));
	port_host_game_waits(&after);
	unsigned long long total_ns = 0;
	for (int i = 0; i < PORT_WORKS; i++)
		total_ns += after.ns[i];
	/* (Windows counts a thread's time in steps of 16 ms: one too many for each of the five waits) */
	TEST_CHECK("port_host_game_waits", "the processor time of the waits is no longer than they are",
		after.own_ns - before.own_ns <= total_ns + 80000000);
	/* two calls with work between them are no wait */
	before = after;
	const DWORD begun = GetTickCount();
	for (int i = 0; i < 4; i++)
	{
		SwitchToThread();
		Sleep(20);
	}
	const DWORD all = GetTickCount() - begun;
	port_host_game_waits(&after);
	TEST_CHECK("SwitchToThread", "what lies between two waits is not counted",
		after.ns[PORT_WORK_NONE] - before.ns[PORT_WORK_NONE] + 80000000 <= (all + 1) * 1000000ull);
	FlushFileBuffers(copy);
	CloseHandle(copy);
	CloseHandle(checkpoint);
	DeleteFileA("z:\\cache001.map");
	DeleteFileA("n:\\savegame1.bin");
}

/* the longest that a write waits for the flush it began, in milliseconds (map_copies.c, PORT_FLUSH_WAIT_MS) */
enum { MOST_WAIT = 150 };

/* a map's copy waits for its flush, and the game for the file thread: the game goes first */
static void copy_gives_way_to_the_game()
{
	HANDLE copy = create("z:\\cache001.map", GENERIC_READ | GENERIC_WRITE, OPEN_ALWAYS, FILE_FLAG_NO_BUFFERING);
	bool whole;
	DWORD alone;
	/* nobody waits: the write that begins the flush stays for it */
	g_flushes_done = g_flushes = 0;
	g_flush_ms = 60;
	DWORD begun = GetTickCount();
	write_a_copy_that_flushes(copy);
	alone = GetTickCount() - begun;
	/* the game waits, on a disk that takes almost as long as a write waits at most. One that comes back sooner than
	   either has gone on for the game. (A busy PC may hold it up for longer than that: with many tries) */
	bool went_on = false;
	for (int i = 0; i < 60 && !went_on; i++)
	{
		FlushFileBuffers(copy);
		g_flushes_done = g_flushes = 0;
		g_flush_ms = MOST_WAIT - 10;
		waited_for(write_a_copy_that_flushes, copy, &whole);
		went_on = g_flush_left && g_write_ms < MOST_WAIT;
	}
	printf("     a write that begins a flush of 60 ms: %lu ms; one of %d ms with the game waiting: %lu ms\n", alone, MOST_WAIT - 10, g_write_ms);
	TEST_CHECK("WriteFile", "the write that begins a flush waits for it while the game does not wait", alone >= 55);
	TEST_CHECK("WriteFile", "and goes on without it when the game stands and waits", went_on);
	/* the flush runs to its end, and the game's own waits for all of it */
	FlushFileBuffers(copy);
	TEST_CHECK("FlushFileBuffers", "the flush that was left goes to its end, and the last one waits for it", g_flushes_done == g_flushes && g_flushes == 2);
	/* no slow disk for that: the next write waits again */
	g_flush_ms = 60;
	begun = GetTickCount();
	write_a_copy_that_flushes(copy);
	TEST_CHECK("WriteFile", "after a flush left for the game the next one is waited for", GetTickCount() - begun >= 55);
	g_flush_ms = -1;
	FlushFileBuffers(copy);
	CloseHandle(copy);
	DeleteFileA("z:\\cache001.map");
}

#ifdef __ELF__
static void failed_listing()
{
	char path[1024];
	CreateDirectoryA("z:\\listing", NULL);
	fclose(fopen(host("z/listing/Mixed"), "wb"));
	g_list_error = HOST_DENIED;
	TEST_CHECK("port_host_path", "a folder that refuses a listing gives its own error",
		port_host_path("z:\\listing\\mixed", path, sizeof(path)) < 0 && host_errno() == g_list_error);
	g_list_error = HOST_FAILS;
	TEST_CHECK("port_host_path", "a listing cut short gives the disk error",
		port_host_path("z:\\listing\\mixed", path, sizeof(path)) < 0 && host_errno() == g_list_error);
	g_list_error = 0;
	TEST_CHECK("port_host_path", "a failed listing is read anew at once",
		port_host_path("z:\\listing\\mixed", path, sizeof(path)) == 0 && access(path, 0) == 0);
}
#endif

/* names that are not there as they are spelled */
static void missing_names()
{
	char name[] = "z:\\test\\cache000.map";
	bool missing = true;
	CreateDirectoryA("n:\\test", NULL);
	g_listings = 0;
	for (int i = 0; i < 40; i++)
	{
		name[0] = i & 1 ? 'n' : 'z';
		name[14] = (char)('0' + i / 10);
		name[15] = (char)('0' + i % 10);
		missing = !DeleteFileA(name) && GetLastError() == ERROR_FILE_NOT_FOUND && missing;
	}
	/* (a few more on a busy PC: a list serves for a second) */
	TEST_CHECK("DeleteFileA", "forty missing names on two drives in turn: the folders are not listed for each", missing && g_listings <= 10);
	CloseHandle(create("z:\\test\\Cache000.map", GENERIC_WRITE, CREATE_NEW, 0));
	TEST_CHECK("GetFileAttributesA", "a name that was missing a moment ago and is made in another case: found in both",
		GetFileAttributesA("z:\\test\\cache000.map") == FILE_ATTRIBUTE_NORMAL && GetFileAttributesA("z:\\test\\CACHE000.MAP") == FILE_ATTRIBUTE_NORMAL);
	TEST_CHECK("DeleteFileA", "deletes a name in another case", DeleteFileA("z:\\TEST\\cache000.MAP") &&
		GetFileAttributesA("z:\\test\\Cache000.map") == 0xFFFFFFFF);
	fclose(fopen(host("z/test/Beside.map"), "wb")); /* as another program would */
	Sleep(1100);
	TEST_CHECK("GetFileAttributesA", "what another program puts there is found in any case a second later",
		GetFileAttributesA("z:\\test\\BESIDE.map") == FILE_ATTRIBUTE_NORMAL);
	DeleteFileA("z:\\test\\beside.map");
	TEST_CHECK("DeleteFileA", "a folder is no file (access denied)", !DeleteFileA("z:\\test") && GetLastError() == ERROR_ACCESS_DENIED);
}

static void open_errors()
{
	/* names that differ only in case */
	HANDLE file = create("Z:\\TEST\\A.BIN", GENERIC_READ, OPEN_EXISTING, 0);
	TEST_CHECK("CreateFileA", "finds a name without regard to case", file != INVALID_HANDLE_VALUE);
	CloseHandle(file);

	/* the errors file_ref_open tells apart */
	TEST_CHECK("CreateFileA", "a missing file is ERROR_FILE_NOT_FOUND",
		create("z:\\test\\missing.bin", GENERIC_READ, OPEN_EXISTING, 0) == INVALID_HANDLE_VALUE && GetLastError() == ERROR_FILE_NOT_FOUND);
	TEST_CHECK("CreateFileA", "a missing folder is ERROR_PATH_NOT_FOUND (open)",
		create("z:\\nothing\\missing.bin", GENERIC_READ, OPEN_EXISTING, 0) == INVALID_HANDLE_VALUE && GetLastError() == ERROR_PATH_NOT_FOUND);
	TEST_CHECK("CreateFileA", "CREATE_NEW fails on a file that exists",
		create("z:\\test\\a.bin", GENERIC_WRITE, CREATE_NEW, 0) == INVALID_HANDLE_VALUE);
	TEST_CHECK("CreateFileA", "a folder does not open as a file (access denied)",
		create("z:\\test", GENERIC_READ, OPEN_EXISTING, 0) == INVALID_HANDLE_VALUE && GetLastError() == ERROR_ACCESS_DENIED);
	file = create("z:\\test\\new.bin", GENERIC_READ, OPEN_ALWAYS, 0);
	TEST_CHECK("CreateFileA", "OPEN_ALWAYS makes a missing file (saved_game_file_tasks.cpp)", file != INVALID_HANDLE_VALUE && GetFileSize(file, NULL) == 0);
	CloseHandle(file);
}

/* 64-bit positions (async_file_tasks.cpp passes a high word) */
static void long_positions()
{
	DWORD count;
	HANDLE file = create("z:\\test\\big.bin", GENERIC_READ | GENERIC_WRITE, CREATE_ALWAYS, 0);
	LONG position_high = 1;
	DWORD low = SetFilePointer(file, 0x10, &position_high, FILE_BEGIN);
	TEST_CHECK("SetFilePointer", "takes and returns a 64-bit position", low == 0x10 && position_high == 1);
	WriteFile(file, g_bytes, 1, &count, NULL);
	DWORD high = 0;
	TEST_CHECK("GetFileSize", "returns the high word", GetFileSize(file, &high) == 0x11 && high == 1);
	TEST_CHECK("SetFilePointer", "a move before the start fails", SetFilePointer(file, -5, NULL, FILE_BEGIN) == INVALID_SET_FILE_POINTER);
	SetFilePointer(file, 0, NULL, FILE_BEGIN);
	SetEndOfFile(file);
	CloseHandle(file);
}

/* the time when the test began, before it wrote a file */
static FILETIME g_begun;

static unsigned __int64 as_number(FILETIME const &time) { return (unsigned __int64)time.dwHighDateTime << 32 | time.dwLowDateTime; }

/* attributes (file_ref_exists, file_ref_modified_time, file_ref_size) */
static void attributes()
{
	TEST_CHECK("GetFileAttributesA", "a file is not a folder", GetFileAttributesA("z:\\test\\a.bin") == FILE_ATTRIBUTE_NORMAL);
	TEST_CHECK("GetFileAttributesA", "a folder has FILE_ATTRIBUTE_DIRECTORY", (GetFileAttributesA("z:\\test") & FILE_ATTRIBUTE_DIRECTORY) != 0);
	TEST_CHECK("GetFileAttributesA", "a missing file is 0xFFFFFFFF and ERROR_FILE_NOT_FOUND",
		GetFileAttributesA("z:\\test\\missing") == 0xFFFFFFFF && GetLastError() == ERROR_FILE_NOT_FOUND);
	TEST_CHECK("GetFileAttributesA", "a missing folder is ERROR_PATH_NOT_FOUND",
		GetFileAttributesA("z:\\nothing\\missing") == 0xFFFFFFFF && GetLastError() == ERROR_PATH_NOT_FOUND);
	WIN32_FILE_ATTRIBUTE_DATA data;
	FILETIME now;
	GetSystemTimeAsFileTime(&now);
	TEST_CHECK("GetFileAttributesExA", "succeeds", GetFileAttributesExA("z:\\test\\a.bin", GetFileExInfoStandard, &data) != 0);
	TEST_CHECK("GetFileAttributesExA", "gives the size", data.nFileSizeLow == 100 && data.dwFileAttributes == FILE_ATTRIBUTE_NORMAL);
	/* (a file system's own clock may be a second beside the calendar's) */
	TEST_CHECK("GetFileAttributesExA", "gives the last write time (since the test began)",
		as_number(data.ftLastWriteTime) <= as_number(now) + 10000000 && as_number(data.ftLastWriteTime) + 10000000 >= as_number(g_begun));
	TEST_CHECK("GetFileAttributesExA", "fails on a missing file",
		GetFileAttributesExA("z:\\test\\missing", GetFileExInfoStandard, &data) == 0 && GetLastError() == ERROR_FILE_NOT_FOUND);
}

/* a file's time is its own to 100 ns on either host: test.py gives three
   files on y: their times in nanoseconds (the numbers here in units of
   100 ns since 1601), and both hosts must read these,
   the last two digits cut and never rounded up. The game compares two
   such times exactly (font_loading.cpp, its font table's) */
static void exact_times()
{
	static const char *const names[3] = {"y:\\times\\one.bin", "y:\\times\\two.bin", "y:\\times\\old.bin"};
	static const unsigned __int64 times[3] = {134109280001234567ULL, 134109280009999999ULL, 125911584000000001ULL};
	bool exact = true, searched = true;
	FILETIME read[3];
	for (int i = 0; i < 3; i++)
	{
		WIN32_FILE_ATTRIBUTE_DATA kept;
		test_fill(&kept, 0, sizeof(kept));
		exact = GetFileAttributesExA(names[i], GetFileExInfoStandard, &kept) != 0 && exact;
		read[i] = kept.ftLastWriteTime;
		exact = exact && as_number(read[i]) == times[i];
		WIN32_FIND_DATA found;
		HANDLE find = FindFirstFileA(names[i], &found);
		searched = searched && find != INVALID_HANDLE_VALUE && CompareFileTime(&found.ftLastWriteTime, &read[i]) == 0;
		if (find != INVALID_HANDLE_VALUE)
			CloseHandle(find);
	}
	TEST_CHECK("GetFileAttributesExA", "gives the time set on a file to 100 ns, the rest cut (three files)", exact);
	TEST_CHECK("CompareFileTime", "tells two files written in one second apart, and a file's time equal to itself",
		CompareFileTime(&read[0], &read[1]) < 0 && CompareFileTime(&read[1], &read[1]) == 0 && CompareFileTime(&read[2], &read[0]) < 0);
	TEST_CHECK("FindFirstFileA", "gives the same time as the attributes", searched);
}

/* delete (file_ref_delete sets NORMAL first) */
static void deleted_files()
{
	TEST_CHECK("SetFileAttributesA", "succeeds on a file", SetFileAttributesA("z:\\test\\new.bin", FILE_ATTRIBUTE_NORMAL) != 0);
	TEST_CHECK("SetFileAttributesA", "fails on a missing file", SetFileAttributesA("z:\\test\\missing", FILE_ATTRIBUTE_NORMAL) == 0);
	TEST_CHECK("DeleteFileA", "deletes a file", DeleteFileA("z:\\test\\new.bin") != 0 && GetFileAttributesA("z:\\test\\new.bin") == 0xFFFFFFFF);
	TEST_CHECK("DeleteFileA", "fails on a missing file", DeleteFileA("z:\\test\\new.bin") == 0 && GetLastError() == ERROR_FILE_NOT_FOUND);

	TEST_CHECK("CreateFileA", "refuses a way of opening it does not know, and makes no file",
		create("z:\\test\\new.bin", GENERIC_WRITE, 0, 0) == INVALID_HANDLE_VALUE &&
		GetFileAttributesA("z:\\test\\new.bin") == 0xFFFFFFFF);

	/* delete on close (file_ref_open's _file_open_flag_delete_on_close) */
	HANDLE file = create("z:\\test\\temporary.bin", GENERIC_WRITE, CREATE_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE);
	TEST_CHECK("CreateFileA", "a delete-on-close file exists while open", GetFileAttributesA("z:\\test\\temporary.bin") != 0xFFFFFFFF);
	CloseHandle(file);
	TEST_CHECK("CreateFileA", "a delete-on-close file is gone after CloseHandle", GetFileAttributesA("z:\\test\\temporary.bin") == 0xFFFFFFFF);
}

/* Checks that a search returns every name, including . and ..
   The game's file_search_next joins the folder and pattern with "\\"
   and skips those two names. */
static void every_name()
{
	WIN32_FIND_DATA found;
	long files = 0, folders = 0, dots = 0, total = 0;
	bool saw_a = false, saw_sub_as_folder = false;
	HANDLE find = FindFirstFileA("z:\\test\\*.*", &found);
	TEST_CHECK("FindFirstFileA", "finds the first name", find != INVALID_HANDLE_VALUE);
	if (find != INVALID_HANDLE_VALUE)
	{
		do
		{
			total++;
			if (test_same(found.cFileName, ".") || test_same(found.cFileName, ".."))
				dots++;
			else if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
			{
				folders++;
				saw_sub_as_folder = saw_sub_as_folder || test_same(found.cFileName, "sub");
			}
			else
			{
				files++;
				saw_a = saw_a || test_same(found.cFileName, "a.bin");
			}
		} while (FindNextFileA(find, &found));
		TEST_CHECK("FindNextFileA", "ends with ERROR_NO_MORE_FILES (content_find_next)", GetLastError() == ERROR_NO_MORE_FILES);
		TEST_CHECK("CloseHandle", "closes a search (file_search_end)", CloseHandle(find) != 0);
	}
	TEST_CHECK("FindNextFileA", "lists every name (3 files, 1 folder, . and ..)", files == 3 && folders == 1 && dots == 2 && total == 6);
	TEST_CHECK("FindFirstFileA", "gives names and folder attributes", saw_a && saw_sub_as_folder);
}

/* how many names a search finds, and whether NAME is one of them */
static long matches(const char *pattern, const char *name, bool *there)
{
	WIN32_FIND_DATA found;
	long count = 0;
	*there = false;
	HANDLE find = FindFirstFileA(pattern, &found);
	if (find == INVALID_HANDLE_VALUE)
		return 0;
	do
	{
		count++;
		*there = *there || test_same(found.cFileName, name);
	} while (FindNextFileA(find, &found));
	CloseHandle(find);
	return count;
}

static void searches()
{
	WIN32_FIND_DATA found;
	bool there;
	CreateDirectoryA("z:\\test\\sub", NULL);
	TEST_CHECK("DeleteFileA", "leaves a folder alone", DeleteFileA("z:\\test\\sub") == 0 &&
		GetLastError() == ERROR_ACCESS_DENIED && GetFileAttributesA("z:\\test\\sub") != 0xFFFFFFFF);
	HANDLE file = create("z:\\test\\b.txt", GENERIC_WRITE, CREATE_ALWAYS, 0);
	CloseHandle(file);
	every_name();
	TEST_CHECK("FindFirstFileA", "matches a pattern without regard to case", matches("z:\\test\\*.BIN", "a.bin", &there) == 2 && there);
	/* test.py makes this folder: a file, and a link whose file is gone */
	TEST_CHECK("FindNextFileA", "leaves out a name whose file is gone (GetFileAttributesA says the same of it)",
		matches("y:\\links\\*.bin", "here.bin", &there) == 1 && there && GetFileAttributesA("y:\\links\\gone.bin") == 0xFFFFFFFF);
	TEST_CHECK("FindFirstFileA", "a missing folder fails",
		FindFirstFileA("z:\\nothing\\*", &found) == INVALID_HANDLE_VALUE && GetLastError() == ERROR_PATH_NOT_FOUND);
	TEST_CHECK("FindFirstFileA", "no match fails with ERROR_FILE_NOT_FOUND",
		FindFirstFileA("z:\\test\\*.none", &found) == INVALID_HANDLE_VALUE && GetLastError() == ERROR_FILE_NOT_FOUND);

	TEST_CHECK("RemoveDirectoryA", "removes an empty folder", RemoveDirectoryA("z:\\test\\sub") != 0 && GetFileAttributesA("z:\\test\\sub") == 0xFFFFFFFF);
	TEST_CHECK("RemoveDirectoryA", "fails on a folder with files", RemoveDirectoryA("z:\\test") == 0);
}

/* free space (saved_game_storage_blocks.cpp) */
static void free_space()
{
	ULARGE_INTEGER available, total, free_bytes;
	available.QuadPart = total.QuadPart = free_bytes.QuadPart = 0;
	TEST_CHECK("GetDiskFreeSpaceExA", "succeeds on a drive", GetDiskFreeSpaceExA("u:\\", &available, &total, &free_bytes) != 0);
	TEST_CHECK("GetDiskFreeSpaceExA", "gives the space", available.QuadPart > 0 && total.QuadPart >= available.QuadPart && free_bytes.QuadPart >= available.QuadPart);
	/* The cluster size must divide the game's 0x4000-byte block size. */
	DWORD cluster = XGetDiskClusterSize("u:\\");
	TEST_CHECK("XGetDiskClusterSize", "is a power of two the game's 0x4000 blocks divide", cluster != 0 && (cluster & (cluster - 1)) == 0 && 0x4000 % cluster == 0);
	XMountSecondaryUtilityDrive();
	TEST_CHECK("XMountSecondaryUtilityDrive", "returns", true);
}

/* a drive mapped to its own folder, and a path without a drive (d:) */
static void drives_and_paths()
{
	char other[600];
	test_copy(other, host("elsewhere"));
	CreateDirectoryA("e:\\made", NULL);
	setenv("HALO2_PORT_DRIVE_Q", other, 1);
	CreateDirectoryA("d:\\", NULL);
	HANDLE file = create("q:\\x.bin", GENERIC_WRITE, CREATE_ALWAYS, 0);
	CloseHandle(file);
	TEST_CHECK("CreateFileA", "HALO2_PORT_DRIVE_Q puts drive q: in its own folder", access(host("elsewhere/x.bin"), 0) == 0);
	file = create("nodrive.bin", GENERIC_WRITE, CREATE_ALWAYS, 0);
	CloseHandle(file);
	TEST_CHECK("CreateFileA", "a path without a drive is on d:", access(host("d/nodrive.bin"), 0) == 0);
	file = create("d:\\..\\..\\up.bin", GENERIC_WRITE, CREATE_ALWAYS, 0);
	CloseHandle(file);
	TEST_CHECK("CreateFileA", "\"..\" stops at the drive's folder", access(host("d/up.bin"), 0) == 0);
}

/* the mapping as a C call (host_paths.h), for the compiler layer's
   fopen: game_loop.cpp reads "d:\launch.txt" with mode "r",
   havok_stdio_reader.cpp reads with "rb", havok_stdio_writer.cpp writes "wb" */
static void host_names()
{
	DWORD count;
	char mapped[1024];
	char line[64];
	void *stream;
	HANDLE file = create("d:\\launch.txt", GENERIC_WRITE, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL);
	const char *text = "first\r\nsecond\r\nscript\r\n";
	WriteFile(file, text, test_length(text), &count, NULL);
	CloseHandle(file);
	TEST_CHECK("port_host_path", "maps a console path", port_host_path("d:\\launch.txt", mapped, sizeof(mapped)) == 0);
	TEST_CHECK("port_host_path", "to the file CreateFileA made", test_same(mapped, host("d/launch.txt")));
	stream = fopen(mapped, "r");
	line[0] = 0;
	TEST_CHECK("port_host_path", "the host's fopen opens it and reads the game's text",
		stream != NULL && fgets(line, sizeof(line), stream) != NULL && test_same(line, host_first_line));
	if (stream)
		fclose(stream);
	TEST_CHECK("port_host_path", "matches the components without regard to case",
		port_host_path("D:\\LAUNCH.TXT", mapped, sizeof(mapped)) == 0 && host_same_path(mapped, host("d/launch.txt")));
	TEST_CHECK("port_host_path", "a name without a drive is on d: (the stream reader's names)",
		port_host_path("launch.txt", mapped, sizeof(mapped)) == 0 && test_same(mapped, host("d/launch.txt")));
	TEST_CHECK("port_host_path", "a missing file stays missing (fopen then fails)",
		port_host_path("d:\\absent.txt", mapped, sizeof(mapped)) == 0 && access(mapped, 0) != 0 && fopen(mapped, "rb") == NULL);
	TEST_CHECK("port_host_path", "fails when the host path does not fit (errno ENAMETOOLONG)",
		port_host_path("d:\\launch.txt", mapped, 8) == -1 && host_errno() == HOST_ENAMETOOLONG);
	TEST_CHECK("port_host_path", "fails on NULL (errno EINVAL)",
		port_host_path(NULL, mapped, sizeof(mapped)) == -1 && host_errno() == 22);
	TEST_CHECK("port_host_path", "a file the host's fopen writes (\"wb\") is the one CreateFileA reads",
		port_host_path("z:\\written.bin", mapped, sizeof(mapped)) == 0 && (stream = fopen(mapped, "wb")) != NULL &&
		fputs("abc", stream) >= 0 && fclose(stream) == 0 &&
		(file = create("z:\\written.bin", GENERIC_READ, OPEN_EXISTING, 0)) != INVALID_HANDLE_VALUE &&
		ReadFile(file, line, 3, &count, NULL) != 0 && count == 3 && line[0] == 'a' && line[2] == 'c');
	CloseHandle(file);
}

/* every handle, or every file the host gives, held while an open is tried: it fails, empties no file and makes none */
static void open_without_room(bool host_files)
{
	enum { attempts = 9000 };
	static HANDLE held[attempts];
	WIN32_FIND_DATA found;
	long made = 0;
	if (host_files)
		test_few_files(true);
	while (made < attempts)
	{
		held[made] = host_files ? create("z:\\full.bin", GENERIC_READ, OPEN_EXISTING, 0) : CreateSemaphoreA(NULL, 0, 1, NULL);
		if (!held[made] || held[made] == INVALID_HANDLE_VALUE)
			break;
		made++;
	}
	SetLastError(0);
	bool refused = made < attempts && create("z:\\full.bin", GENERIC_WRITE, CREATE_ALWAYS, 0) == INVALID_HANDLE_VALUE && GetLastError() != 0;
	SetLastError(0);
	refused = refused && create("z:\\never.bin", GENERIC_WRITE, OPEN_ALWAYS, 0) == INVALID_HANDLE_VALUE && GetLastError() != 0 &&
		create("z:\\never.bin", GENERIC_WRITE, CREATE_NEW, 0) == INVALID_HANDLE_VALUE;
	if (!host_files)
		refused = refused && FindFirstFileA("z:\\*", &found) == INVALID_HANDLE_VALUE;
	for (long i = 0; i < made; i++)
		CloseHandle(held[i]);
	if (host_files)
		test_few_files(false);
	HANDLE file = create("z:\\full.bin", GENERIC_READ, OPEN_EXISTING, 0);
	bool kept = file != INVALID_HANDLE_VALUE && GetFileSize(file, NULL) == 4;
	CloseHandle(file);
	TEST_CHECK("CreateFileA", host_files ? "no room for the host's file: an open fails, empties no file and makes none"
		: "a full table of handles: an open fails, empties no file and makes none", refused && kept && GetFileAttributesA("z:\\never.bin") == 0xFFFFFFFF);
	printf("NOTE %ld held\n", made);
}

/* an open that finds no room leaves the disk as it was */
static void opens_without_room()
{
	DWORD count;
	HANDLE file = create("z:\\full.bin", GENERIC_WRITE, CREATE_ALWAYS, 0);
	WriteFile(file, "kept", 4, &count, NULL);
	CloseHandle(file);
	open_without_room(false);
	open_without_room(true);
	/* an open that fails with "delete at close" deletes nothing */
	file = CreateFileA("z:\\full.bin", GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_FLAG_DELETE_ON_CLOSE, NULL);
	TEST_CHECK("CreateFileA", "a failed open that was to delete its file at the close leaves the file there",
		file == INVALID_HANDLE_VALUE && GetFileAttributesA("z:\\full.bin") != 0xFFFFFFFF);
	DeleteFileA("z:\\full.bin");
}

int main()
{
	GetSystemTimeAsFileTime(&g_begun);
	test_own_root();
	test_copy(g_root, getenv("HALO2_PORT_ROOT"));
#ifndef __ELF__
	roots();
#endif
	disks_and_folders();
	for (long i = 0; i < (long)sizeof(g_bytes); i++)
		g_bytes[i] = (char)(i * 7 + 3);
	made_folders();
	written_file();
	read_file();
	two_handles();
	copies_on_each_disk();
	copy_ahead_of_its_disk();
	game_waits();
	copy_gives_way_to_the_game();
	flush_beside_a_failing_one(false);
	flush_beside_a_failing_one(true);
	copy_lengths();
	marked_files();
#ifndef __ELF__
	held_files();
#else
	failed_listing();
#endif
	missing_names();
	open_errors();
	long_positions();
	attributes();
	exact_times();
	deleted_files();
	searches();
	free_space();
	drives_and_paths();
	host_names();
	opens_without_room();
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
