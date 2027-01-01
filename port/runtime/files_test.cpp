/* port/runtime/files_test.cpp: Tests the file, directory, attribute,
   free-space and search calls through the game's declarations.
   It checks the results and errors the game uses in files.cpp,
   file_search.cpp, async_file_tasks.cpp, saved_game_file_tasks.cpp
   and saved_game_storage_blocks.cpp.

   Start at main for the order of the tests. Later tests use the files
   that earlier ones left: written_file cuts z:\test\a.bin to 100 bytes,
   attributes looks for that size, and every_name counts the names in
   z:\test. map_copies_test.cpp tests what is different about the game's
   copies of the maps.

   test_tools.py marks the folder named by HALO2_PORT_ROOT and sets
   the times of three files in y/times. The test writes on d: too,
   so it starts only in a marked folder (test_root.h). */

#include "test.h"
#include "test_root.h"
#include "host_paths.h"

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
enum { HOST_ENAMETOOLONG = 36 };
static const char host_first_line[] = "first\r\n";
static bool host_same_path(const char *a, const char *b) { return test_same(a, b); }
#else
extern "C" int __cdecl _access(const char *path, int mode);
static int access(const char *path, int mode) { return _access(path, mode); }
#define chmod port_host_chmod
extern "C" int __cdecl chmod(const char *path, unsigned int mode);
extern "C" __declspec(dllimport) void *__stdcall CreateFileW(const unsigned short *path, unsigned long access,
	unsigned long share, void *security, unsigned long disposition, unsigned long flags, void *pattern);
extern "C" __declspec(dllimport) long __stdcall NtClose(void *handle);
extern "C" int __cdecl port_host_wide_name(const char *path, unsigned short *wide, int size);
enum { HOST_ENAMETOOLONG = 38 };
static const char host_first_line[] = "first\n";
/* The Windows mapping keeps the game's spelling and leaves case
   matching to the file system. */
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

/* How often the runtime tried to open a folder. The linker's wrap option sends the
   runtime's calls that list a folder to the __wrap_ functions below, and
   __real_ names the host's own call. On Linux g_list_error makes them fail. */
static int g_listings;
#ifdef __ELF__
enum { HOST_FAILS = 5, HOST_DENIED = 13 }; /* EIO, EACCES */
static int g_list_error;
extern "C" void *__cdecl __real_readdir64(void *directory);
extern "C" void *__cdecl __wrap_readdir64(void *directory)
{
	if (g_list_error == HOST_FAILS)
	{
		host_errno() = g_list_error;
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
		host_errno() = g_list_error;
		return NULL;
	}
#endif
	return HOST_LIST(__real_)(folder);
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

/* While g_two_bytes is set, letters have their sizes on an older Japanese Windows, where the second byte of some has the
   backslash's number. Here a letter that begins with the byte 0x94 has two bytes, and any other has one. */
extern "C" int __cdecl __real_port_host_letter_size(const char *letter);
static bool g_two_bytes;
extern "C" int __cdecl __wrap_port_host_letter_size(const char *letter)
{
	return g_two_bytes ? 1 + ((unsigned char)letter[0] == 0x94) : __real_port_host_letter_size(letter);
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
	setenv("HALO2_PORT_DRIVE_Q", "E:\\\x94\x5c\\games\\", 1);
	g_two_bytes = true;
	TEST_CHECK("port_drive_folder", "a letter whose second byte has the backslash's number stays whole",
		port_drive_folder('q', folder, sizeof(folder)) == 0 && test_same(folder, "E:/\x94\x5c/games"));
	g_two_bytes = false;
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

/* Tests a drive that is a whole disk, and folders made together with their
   parents. The disk's name has to keep its last slash, since C: alone is
   whichever folder of that disk the program is in. On Linux a path under /
   comes out as //etc, which names the same folder. The new folders are named
   as the host's own programs name them. */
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

/* Write the four bytes the open tests expect to survive. */
static void make_kept_file(const char *name)
{
	DWORD count;
	HANDLE file = test_open(name, GENERIC_WRITE, CREATE_ALWAYS);
	WriteFile(file, "kept", 4, &count, NULL);
	CloseHandle(file);
}

/* Makes a file of four bytes that may only be read, as one from a backup can be, and opens it for reading and writing.
   Returns what the game's open gives: a handle or INVALID_HANDLE_VALUE. */
static HANDLE open_as_read_only(const char *name, const char *host_name)
{
	make_kept_file(name);
	chmod(host_name, 0400);
	return test_open(name, GENERIC_READ | GENERIC_WRITE, OPEN_ALWAYS, FILE_FLAG_NO_BUFFERING);
}

static void read_only_files()
{
	HANDLE file = open_as_read_only("z:\\marked.bin", test_host_path(g_root, "z/marked.bin"));
	TEST_CHECK("CreateFileA", "a file of the game's own that may not be written to: the mark is taken off, and it has what it had",
		file != INVALID_HANDLE_VALUE && GetFileSize(file, NULL) == 4);
	CloseHandle(file);
	DeleteFileA("z:\\marked.bin");
	file = open_as_read_only("d:\\marked.bin", test_host_path(g_root, "d/marked.bin"));
	TEST_CHECK("CreateFileA", "one of the player's stays as it is", file == INVALID_HANDLE_VALUE && GetLastError() == ERROR_ACCESS_DENIED);
	chmod(test_host_path(g_root, "d/marked.bin"), 0600);
	DeleteFileA("d:\\marked.bin");
}

#ifndef __ELF__
/* Makes an empty file and opens it as another program would that copies the folder: for reading, with nobody else allowed
   to write to it. Returns the handle, which the caller closes with NtClose. */
static void *held_by_another(const char *name, const char *host_name)
{
	unsigned short wide[1100];
	CloseHandle(test_open(name, GENERIC_WRITE, CREATE_ALWAYS));
	port_host_wide_name(test_host_path(g_root, host_name), wide, 1100);
	return CreateFileW(wide, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
}

enum { HELD_COPY = 2, HELD_FILES = 3 }; /* the map's copy among them, which the game opens unbuffered */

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
	static const char *const names[HELD_FILES] = {"z:\\preferences.dat", "n:\\savegame0.bin", "n:\\cache003.map"};
	void *held[HELD_FILES] = {held_by_another(names[0], "z/preferences.dat"), held_by_another(names[1], "n/savegame0.bin"),
		held_by_another(names[2], "n/cache003.map")};
	HANDLE thread = CreateThread(NULL, 0, let_go_later, held, 0, NULL);
	HANDLE files[HELD_FILES];
	for (int i = 0; i < HELD_FILES; i++)
		files[i] = test_open(names[i], GENERIC_READ | GENERIC_WRITE, OPEN_ALWAYS,
			i == HELD_COPY ? FILE_FLAG_NO_BUFFERING : FILE_ATTRIBUTE_NORMAL);
	TEST_CHECK("CreateFileA", "the settings that another program reads just now: opened when that is done", files[0] != INVALID_HANDLE_VALUE);
	TEST_CHECK("CreateFileA", "a level's checkpoints", files[1] != INVALID_HANDLE_VALUE);
	TEST_CHECK("CreateFileA", "a map's copy", files[HELD_COPY] != INVALID_HANDLE_VALUE);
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
		test_open(list, GENERIC_WRITE, OPEN_ALWAYS) == INVALID_HANDLE_VALUE && GetTickCount() - begun < 5000);
	NtClose(reader);
	DeleteFileA(list);
}
#endif

static char g_bytes[1000], g_back[1000]; /* what the tests write, and read back */

static void made_folders()
{
	/* a missing folder: path not found (file_ref_open) */
	HANDLE file = test_open("z:\\test\\a.bin", GENERIC_WRITE, CREATE_ALWAYS);
	TEST_CHECK("CreateFileA", "fails with INVALID_HANDLE_VALUE in a missing folder", file == INVALID_HANDLE_VALUE);
	TEST_CHECK("CreateFileA", "a missing folder is ERROR_PATH_NOT_FOUND", GetLastError() == ERROR_PATH_NOT_FOUND);

	TEST_CHECK("CreateDirectoryA", "makes a folder", CreateDirectoryA("z:\\test", NULL) != 0);
	TEST_CHECK("CreateDirectoryA", "fails on one that exists", CreateDirectoryA("z:\\test", NULL) == 0);
	TEST_CHECK("CreateDirectoryA", "the drive alone exists (async_open_task_run makes \"d:\" first)", CreateDirectoryA("z:", NULL) == 0);
	TEST_CHECK("CreateDirectoryA", "lands in <root>/z (the path mapping)", access(test_host_path(g_root, "z/test"), 0) == 0);
}

/* write, size, move, truncate (file_copy_open, file_ref_truncate) */
static void written_file()
{
	DWORD count;
	HANDLE file = test_open("z:\\test\\a.bin", GENERIC_WRITE, CREATE_ALWAYS);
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
	TEST_CHECK("CreateFileA", "lands in <root>/z/test (the path mapping)", access(test_host_path(g_root, "z/test/a.bin"), 0) == 0);
}

/* read (file_ref_read) */
static void read_file()
{
	DWORD count;
	HANDLE file = test_open("z:\\test\\a.bin", GENERIC_READ, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN);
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
	HANDLE writer = test_open("z:\\test\\shared.bin", GENERIC_READ | GENERIC_WRITE, CREATE_ALWAYS);
	HANDLE reader = test_open("z:\\test\\shared.bin", GENERIC_READ, OPEN_EXISTING);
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
	DeleteFileA("z:\\test\\shared.bin"); /* (every_name counts the folder's files) */
}

#ifdef __ELF__
static void failed_listing()
{
	char path[1024];
	CreateDirectoryA("z:\\listing", NULL);
	fclose(fopen(test_host_path(g_root, "z/listing/Mixed"), "wb"));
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
	char *digits = name + sizeof("z:\\test\\cache0") - 1;
	bool missing = true;
	CreateDirectoryA("n:\\test", NULL);
	g_listings = 0;
	for (int i = 0; i < 40; i++)
	{
		name[0] = i & 1 ? 'n' : 'z';
		digits[0] = (char)('0' + i / 10);
		digits[1] = (char)('0' + i % 10);
		missing = !DeleteFileA(name) && GetLastError() == ERROR_FILE_NOT_FOUND && missing;
	}
	/* On Linux a cached list serves for up to a second. */
	TEST_CHECK("DeleteFileA", "forty missing names on two drives in turn: the folders are not listed for each", missing && g_listings <= 10);
	CloseHandle(test_open("z:\\test\\Cache000.map", GENERIC_WRITE, CREATE_NEW));
	TEST_CHECK("GetFileAttributesA", "a name that was missing a moment ago and is made in another case: found in both",
		GetFileAttributesA("z:\\test\\cache000.map") == FILE_ATTRIBUTE_NORMAL && GetFileAttributesA("z:\\test\\CACHE000.MAP") == FILE_ATTRIBUTE_NORMAL);
	TEST_CHECK("DeleteFileA", "deletes a name in another case", DeleteFileA("z:\\TEST\\cache000.MAP") &&
		GetFileAttributesA("z:\\test\\Cache000.map") == 0xFFFFFFFF);
	fclose(fopen(test_host_path(g_root, "z/test/Beside.map"), "wb")); /* as another program would */
	Sleep(1100);
	TEST_CHECK("GetFileAttributesA", "what another program puts there is found in any case a second later",
		GetFileAttributesA("z:\\test\\BESIDE.map") == FILE_ATTRIBUTE_NORMAL);
	DeleteFileA("z:\\test\\beside.map");
	TEST_CHECK("DeleteFileA", "a folder is no file (access denied)", !DeleteFileA("z:\\test") && GetLastError() == ERROR_ACCESS_DENIED);
}

static void open_errors()
{
	/* names that differ only in case */
	HANDLE file = test_open("Z:\\TEST\\A.BIN", GENERIC_READ, OPEN_EXISTING);
	TEST_CHECK("CreateFileA", "finds a name without regard to case", file != INVALID_HANDLE_VALUE);
	CloseHandle(file);

	/* the errors file_ref_open tells apart */
	TEST_CHECK("CreateFileA", "a missing file is ERROR_FILE_NOT_FOUND",
		test_open("z:\\test\\missing.bin", GENERIC_READ, OPEN_EXISTING) == INVALID_HANDLE_VALUE && GetLastError() == ERROR_FILE_NOT_FOUND);
	TEST_CHECK("CreateFileA", "a missing folder is ERROR_PATH_NOT_FOUND (open)",
		test_open("z:\\nothing\\missing.bin", GENERIC_READ, OPEN_EXISTING) == INVALID_HANDLE_VALUE && GetLastError() == ERROR_PATH_NOT_FOUND);
	TEST_CHECK("CreateFileA", "CREATE_NEW fails on a file that exists",
		test_open("z:\\test\\a.bin", GENERIC_WRITE, CREATE_NEW) == INVALID_HANDLE_VALUE);
	TEST_CHECK("CreateFileA", "a folder does not open as a file (access denied)",
		test_open("z:\\test", GENERIC_READ, OPEN_EXISTING) == INVALID_HANDLE_VALUE && GetLastError() == ERROR_ACCESS_DENIED);
	file = test_open("z:\\test\\new.bin", GENERIC_READ, OPEN_ALWAYS);
	TEST_CHECK("CreateFileA", "OPEN_ALWAYS makes a missing file (saved_game_file_tasks.cpp)",
		file != INVALID_HANDLE_VALUE && GetLastError() == 0 && GetFileSize(file, NULL) == 0);
	CloseHandle(file);
	file = test_open("z:\\test\\new.bin", GENERIC_READ, OPEN_ALWAYS);
	TEST_CHECK("CreateFileA", "OPEN_ALWAYS reports an existing file even when empty",
		file != INVALID_HANDLE_VALUE && GetLastError() == 183);
	CloseHandle(file);
}

/* 64-bit positions (async_file_tasks.cpp passes a high word) */
static void long_positions()
{
	DWORD count;
	HANDLE file = test_open("z:\\test\\big.bin", GENERIC_READ | GENERIC_WRITE, CREATE_ALWAYS);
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
		file_time_units(data.ftLastWriteTime) <= file_time_units(now) + 10000000 &&
		file_time_units(data.ftLastWriteTime) + 10000000 >= file_time_units(g_begun));
	TEST_CHECK("GetFileAttributesExA", "fails on a missing file",
		GetFileAttributesExA("z:\\test\\missing", GetFileExInfoStandard, &data) == 0 && GetLastError() == ERROR_FILE_NOT_FOUND);
}

/* a file's time is its own to 100 ns on either host: test_tools.py gives three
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
		exact = exact && file_time_units(read[i]) == times[i];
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
		test_open("z:\\test\\new.bin", GENERIC_WRITE, 0) == INVALID_HANDLE_VALUE &&
		GetFileAttributesA("z:\\test\\new.bin") == 0xFFFFFFFF);

	/* delete on close (file_ref_open's _file_open_flag_delete_on_close) */
	HANDLE file = test_open("z:\\test\\temporary.bin", GENERIC_WRITE, CREATE_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE);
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
	bool saw_a = false, saw_big = false, saw_b = false, saw_sub_as_folder = false, dot = false, parent = false;
	HANDLE find = FindFirstFileA("z:\\test\\*.*", &found);
	TEST_CHECK("FindFirstFileA", "finds the first name", find != INVALID_HANDLE_VALUE);
	if (find != INVALID_HANDLE_VALUE)
	{
		do
		{
			total++;
			if (test_same(found.cFileName, ".") || test_same(found.cFileName, ".."))
			{
				dot |= test_same(found.cFileName, ".");
				parent |= test_same(found.cFileName, "..");
				dots++;
			}
			else if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
			{
				folders++;
				saw_sub_as_folder = saw_sub_as_folder || test_same(found.cFileName, "sub");
			}
			else
			{
				files++;
				saw_a = saw_a || test_same(found.cFileName, "a.bin");
				saw_big |= test_same(found.cFileName, "big.bin");
				saw_b |= test_same(found.cFileName, "b.txt");
			}
		} while (FindNextFileA(find, &found));
		TEST_CHECK("FindNextFileA", "ends with ERROR_NO_MORE_FILES (content_find_next)", GetLastError() == ERROR_NO_MORE_FILES);
		TEST_CHECK("CloseHandle", "closes a search (file_search_end)", CloseHandle(find) != 0);
	}
	TEST_CHECK("FindNextFileA", "lists every name (3 files, 1 folder, . and ..)",
		files == 3 && folders == 1 && dots == 2 && total == 6 && saw_a && saw_big && saw_b && saw_sub_as_folder && dot && parent);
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
	HANDLE file = test_open("z:\\test\\b.txt", GENERIC_WRITE, CREATE_ALWAYS);
	CloseHandle(file);
	every_name();
	TEST_CHECK("FindFirstFileA", "matches a pattern without regard to case", matches("z:\\test\\*.BIN", "a.bin", &there) == 2 && there);
	/* test_tools.py makes this folder: a file, and a link whose file is gone */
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
	test_copy(other, test_host_path(g_root, "elsewhere"));
	setenv("HALO2_PORT_DRIVE_Q", other, 1);
	CreateDirectoryA("d:\\", NULL);
	HANDLE file = test_open("q:\\x.bin", GENERIC_WRITE, CREATE_ALWAYS);
	CloseHandle(file);
	TEST_CHECK("CreateFileA", "HALO2_PORT_DRIVE_Q puts drive q: in its own folder", access(test_host_path(g_root, "elsewhere/x.bin"), 0) == 0);
	file = test_open("nodrive.bin", GENERIC_WRITE, CREATE_ALWAYS);
	CloseHandle(file);
	TEST_CHECK("CreateFileA", "a path without a drive is on d:", access(test_host_path(g_root, "d/nodrive.bin"), 0) == 0);
	file = test_open("d:\\..\\..\\up.bin", GENERIC_WRITE, CREATE_ALWAYS);
	CloseHandle(file);
	TEST_CHECK("CreateFileA", "\"..\" stops at the drive's folder", access(test_host_path(g_root, "d/up.bin"), 0) == 0);
}

/* the mapping as a C call (host_paths.h), for the compiler layer's
   fopen: game_loop.cpp reads "d:\launch.txt" with mode "r",
   physlib_stdio_reader.cpp reads with "rb", physlib_stdio_writer.cpp writes "wb" */
static void host_names()
{
	DWORD count;
	char mapped[1024];
	char line[64];
	void *stream;
	HANDLE file = test_open("d:\\launch.txt", GENERIC_WRITE, CREATE_ALWAYS);
	const char *text = "first\r\nsecond\r\nscript\r\n";
	WriteFile(file, text, test_length(text), &count, NULL);
	CloseHandle(file);
	TEST_CHECK("port_host_path", "maps a console path", port_host_path("d:\\launch.txt", mapped, sizeof(mapped)) == 0);
	TEST_CHECK("port_host_path", "to the file CreateFileA made", test_same(mapped, test_host_path(g_root, "d/launch.txt")));
	stream = fopen(mapped, "r");
	line[0] = 0;
	TEST_CHECK("port_host_path", "the host's fopen opens it and reads the game's text",
		stream != NULL && fgets(line, sizeof(line), stream) != NULL && test_same(line, host_first_line));
	if (stream)
		fclose(stream);
	TEST_CHECK("port_host_path", "matches the components without regard to case",
		port_host_path("D:\\LAUNCH.TXT", mapped, sizeof(mapped)) == 0 && host_same_path(mapped, test_host_path(g_root, "d/launch.txt")));
	TEST_CHECK("port_host_path", "a name without a drive is on d: (the stream reader's names)",
		port_host_path("launch.txt", mapped, sizeof(mapped)) == 0 && test_same(mapped, test_host_path(g_root, "d/launch.txt")));
	TEST_CHECK("port_host_path", "a missing file stays missing (fopen then fails)",
		port_host_path("d:\\absent.txt", mapped, sizeof(mapped)) == 0 && access(mapped, 0) != 0 && fopen(mapped, "rb") == NULL);
	TEST_CHECK("port_host_path", "fails when the host path does not fit (errno ENAMETOOLONG)",
		port_host_path("d:\\launch.txt", mapped, 8) == -1 && host_errno() == HOST_ENAMETOOLONG);
	TEST_CHECK("port_host_path", "fails on NULL (errno EINVAL)",
		port_host_path(NULL, mapped, sizeof(mapped)) == -1 && host_errno() == 22);
	TEST_CHECK("port_host_path", "a file the host's fopen writes (\"wb\") is the one CreateFileA reads",
		port_host_path("z:\\written.bin", mapped, sizeof(mapped)) == 0 && (stream = fopen(mapped, "wb")) != NULL &&
		fputs("abc", stream) >= 0 && fclose(stream) == 0 &&
		(file = test_open("z:\\written.bin", GENERIC_READ, OPEN_EXISTING)) != INVALID_HANDLE_VALUE &&
		ReadFile(file, line, 3, &count, NULL) != 0 && count == 3 && line[0] == 'a' && line[1] == 'b' && line[2] == 'c');
	CloseHandle(file);
}

/* Checks that an open that finds no room fails, empties no file and makes none. With host_files the test first opens
   z:\full.bin until the host gives no more files. Without it the test takes handles until the runtime's table is full.
   The caller has made z:\full.bin with four bytes in it. */
static void check_open_at_limit(bool host_files)
{
	enum { attempts = 9000 };
	static HANDLE held[attempts];
	WIN32_FIND_DATA found;
	long made = 0;
	if (host_files)
		test_few_files(true);
	while (made < attempts)
	{
		held[made] = host_files ? test_open("z:\\full.bin", GENERIC_READ, OPEN_EXISTING) : CreateSemaphoreA(NULL, 0, 1, NULL);
		if (!held[made] || held[made] == INVALID_HANDLE_VALUE)
			break;
		made++;
	}
	SetLastError(0);
	bool refused = made < attempts && test_open("z:\\full.bin", GENERIC_WRITE, CREATE_ALWAYS) == INVALID_HANDLE_VALUE && GetLastError() != 0;
	SetLastError(0);
	refused = refused && test_open("z:\\never.bin", GENERIC_WRITE, OPEN_ALWAYS) == INVALID_HANDLE_VALUE && GetLastError() != 0 &&
		test_open("z:\\never.bin", GENERIC_WRITE, CREATE_NEW) == INVALID_HANDLE_VALUE;
	if (!host_files)
		refused = refused && FindFirstFileA("z:\\*", &found) == INVALID_HANDLE_VALUE;
	for (long i = 0; i < made; i++)
		CloseHandle(held[i]);
	if (host_files)
		test_few_files(false);
	HANDLE file = test_open("z:\\full.bin", GENERIC_READ, OPEN_EXISTING);
	bool kept = file != INVALID_HANDLE_VALUE && GetFileSize(file, NULL) == 4;
	CloseHandle(file);
	TEST_CHECK("CreateFileA", host_files ? "no room for the host's file: an open fails, empties no file and makes none"
		: "a full table of handles: an open fails, empties no file and makes none", refused && kept && GetFileAttributesA("z:\\never.bin") == 0xFFFFFFFF);
	printf("NOTE %ld held\n", made);
}

/* an open that finds no room leaves the disk as it was */
static void test_opens_without_room()
{
	make_kept_file("z:\\full.bin");
	check_open_at_limit(false);
	check_open_at_limit(true);
	/* an open that fails with "delete at close" deletes nothing */
	HANDLE file = test_open("z:\\full.bin", GENERIC_WRITE, CREATE_NEW, FILE_FLAG_DELETE_ON_CLOSE);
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
	read_only_files();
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
	test_opens_without_room();
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
