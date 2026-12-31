/* port/runtime/lost_files_test.cpp: tests of a disk that goes away while the
   game has files open on it, and of its return (lost_files.c). Start at main,
   at the end. It calls the checks in this order: the copies of the maps, which
   the game reads for as long as it runs; its checkpoints; the player's own
   maps in a folder and in an image; a dead file of which the system still has
   a part; the window during a wait; calls that name a file; the saves
   (save_lost_disk.c, lost_files_test_saves.h); a disk that is there and fails;
   the lock on a folder whose disk was away.

   The first part of this file is the disk. The linker puts its stand-ins for
   the host's calls in the runtime's way. While the disk is away it has no
   names, and a file that was open as it went stays dead when it is back.
   The test starts only in a marked folder (test_root.h). */

#include "test.h"
#include "test_root.h"
#include "host_paths.h"
#include "host_waits.h"
#include "../window/window.h"

enum { HOST_NO_NAME = 2, HOST_FAILS = 5, HOST_NO_RIGHT = 13, HOST_NO_ROOM = 28 }; /* ENOENT, EIO, EACCES and ENOSPC on both */
#ifdef __ELF__
#define HOST_OPEN(prefix) prefix##open64
#define HOST_READ(prefix) prefix##read
#define HOST_READ_AT(prefix) prefix##pread64
#define HOST_WRITE(prefix) prefix##write
#define HOST_FLUSH(prefix) prefix##fsync
#define HOST_CUT(prefix) prefix##ftruncate64
#define HOST_CLOSE(prefix) prefix##close
#define HOST_RENAME(prefix) prefix##rename
#define HOST_UNLINK(prefix) prefix##unlink
#define HOST_MAKE_FOLDER(prefix) prefix##mkdir
#define HOST_REMOVE_FOLDER(prefix) prefix##rmdir
#define HOST_LIST(prefix) prefix##opendir
#ifdef PORT_ARM64_32
#define HOST_LINK_STATUS(prefix) prefix##lstat64
#define HOST_STATUS(prefix) prefix##stat64
#define HOST_FILE_STATUS(prefix) prefix##fstat64
typedef long long host_count;
#else
#define HOST_LINK_STATUS(prefix) prefix##__lstat64_time64
#define HOST_STATUS(prefix) prefix##__stat64_time64
#define HOST_FILE_STATUS(prefix) prefix##__fstat64_time64
typedef int host_count;
#endif
static int host_error(int e)
{
	host_errno() = e;
	return -1;
}
#else
extern "C" unsigned long *__cdecl __doserrno(void);
#define HOST_OPEN(prefix) prefix##port_host_open
#define HOST_READ(prefix) prefix##_read
#define HOST_READ_AT(prefix) prefix##port_host_read_at
#define HOST_WRITE(prefix) prefix##_write
#define HOST_FLUSH(prefix) prefix##_commit
#define HOST_CUT(prefix) prefix##port_host_ftruncate
#define HOST_CLOSE(prefix) prefix##_close
#define HOST_RENAME(prefix) prefix##port_host_rename
#define HOST_UNLINK(prefix) prefix##port_host_unlink
#define HOST_MAKE_FOLDER(prefix) prefix##port_host_mkdir
#define HOST_REMOVE_FOLDER(prefix) prefix##port_host_rmdir
#define HOST_LIST(prefix) prefix##port_host_opendir
#define HOST_LINK_STATUS(prefix) prefix##port_host_lstat
#define HOST_STATUS(prefix) prefix##port_host_stat
#define HOST_FILE_STATUS(prefix) prefix##port_host_fstat
typedef int host_count;
enum { DEVICE_IS_NOT_CONNECTED = 1167 };
static volatile int g_system_error = DEVICE_IS_NOT_CONNECTED; /* Windows' own number for HOST_FAILS */
static int host_error(int e)
{
	host_errno() = e;
	*__doserrno() = e == HOST_FAILS ? g_system_error : 0;
	return -1;
}
#endif

/* ---- the disk of n: ---- */

enum { FILES = 256 };
static char g_folder[1100];              /* of n:, on the host */
static volatile bool g_away;             /* the disk has no names */
static volatile bool g_back_at_once;     /* it is back as soon as one more open has failed */
static volatile bool g_remembers;        /* the system has a byte of each file that was open as it went */
static volatile bool g_swallows;         /* writes to a file that was open as it went seem to work */
static volatile bool g_breaks_off;       /* it goes in the middle of the next write, and is back at once */
static volatile bool g_loses_the_half;   /* what that write had done by then is not on it */
static volatile bool g_fails;            /* it is there, and every read and write of the files it has fails */
static volatile bool g_lacks_the_file;   /* it is there, and its files are not */
static volatile bool g_takes_nothing;    /* the system answers for its names and takes a new file, which does not reach it */
static volatile bool g_folders_alone;    /* only folders and trial files appear. Folders cannot be changed.
                                           Trial files fail to flush. */
static volatile bool g_fails_once;       /* it is there, and its next write fails, and nothing after it */
static volatile bool g_is_full;          /* it is there, and has no room for a second file of a save */
static volatile int g_refusals;          /* so many times it is there and refuses to open one of its files; -1: always */
static volatile bool g_open[FILES], g_dead[FILES]; /* the files on it; those that were open as it went */
static volatile bool g_trial[FILES];     /* the runtime's own trial files on it (is_trial), which are not in g_open */
static volatile int g_error = HOST_FAILS; /* what a read of a dead file gives */
static volatile LONG g_flushes_of_dead;
static volatile bool g_flush_held;       /* a flush takes until this is taken back */
static volatile LONG g_host_calls;       /* the host's calls on the disk so far */
static volatile LONG g_goes_at_call;     /* it goes as the call with this number begins; 0: it stays */

static void pull_out();
static void (*g_goes)() = pull_out;      /* how it goes then */

/* whether a host path is the folder of n: (0) or lies in it (1); -1 for any other */
static int on_the_disk(const char *path)
{
	const unsigned long length = test_length(g_folder);
	if (!length)
		return -1;
	for (unsigned long i = 0; i < length; i++)
		if (path[i] != g_folder[i])
			return -1;
	if (!path[length])
		return 0;
	return path[length] == '/' ? 1 : -1;
}

/* whether this is the file by which the runtime sees whether the disk is there (port_drive_answers) */
static bool is_trial(const char *path)
{
	return strstr(path, "/port~trial-") != NULL;
}

/* Counts a call of the host's on the disk, which may be the one that finds it gone. */
static void count_host_call()
{
	if (_InterlockedIncrement(&g_host_calls) == g_goes_at_call)
		g_goes();
}

/* whether this is a drive's folder or that of a save, by its name: one letter, or digits alone */
static bool is_folder(const char *path)
{
	const char *const name = strrchr(path, '/') + 1;
	int digits = 0;
	while (name[digits] >= '0' && name[digits] <= '9')
		digits++;
	return !name[digits] || !name[1];
}

/* Returns true if the simulated disk does not have this name. A lookup on the disk counts as a host call and can
   pull the disk out before the lookup. */
static bool names_nothing(const char *path)
{
	const int place = on_the_disk(path);
	if (place >= 0)
		count_host_call();
	return place >= 0 && (g_away || (place && !is_trial(path) && (g_lacks_the_file || (g_folders_alone && !is_folder(path)))));
}

/* whether a call that is to change this name fails */
static bool changes_nothing(const char *path)
{
	return names_nothing(path) || (g_folders_alone && on_the_disk(path) >= 0 && !is_trial(path));
}

extern "C" int __cdecl HOST_OPEN(__real_)(const char *path, int flags, unsigned int mode);
extern "C" int __cdecl HOST_OPEN(__wrap_)(const char *path, int flags, unsigned int mode)
{
	if (names_nothing(path))
	{
		if (g_back_at_once)
			g_away = g_back_at_once = false;
		return host_error(HOST_NO_NAME);
	}
	if (g_is_full && strstr(path, ".port-new-"))
		return host_error(HOST_NO_ROOM);
	if (g_refusals && on_the_disk(path) == 1 && !is_trial(path))
	{
		if (g_refusals > 0)
			--g_refusals;
		return host_error(HOST_NO_RIGHT);
	}
	const int file = HOST_OPEN(__real_)(path, flags, mode);
	if (file >= 0 && file < FILES)
	{
		g_trial[file] = on_the_disk(path) == 1 && is_trial(path);
		g_open[file] = on_the_disk(path) == 1 && !g_trial[file];
	}
	return file;
}

/* Takes the marks of the file off, such as that it is dead: the next file that is opened may get the same number. */
extern "C" int __cdecl HOST_CLOSE(__real_)(int file);
extern "C" int __cdecl HOST_CLOSE(__wrap_)(int file)
{
	if (file >= 0 && file < FILES)
		g_open[file] = g_dead[file] = g_trial[file] = false;
	return HOST_CLOSE(__real_)(file);
}

extern "C" int __cdecl HOST_STATUS(__real_)(const char *path, void *status);
extern "C" int __cdecl HOST_STATUS(__wrap_)(const char *path, void *status)
{
	return names_nothing(path) ? host_error(HOST_NO_NAME) : HOST_STATUS(__real_)(path, status);
}

/* the calls that change names or list a folder */
extern "C" int __cdecl HOST_LINK_STATUS(__real_)(const char *path, void *status);
extern "C" int __cdecl HOST_LINK_STATUS(__wrap_)(const char *path, void *status)
{
	return names_nothing(path) ? host_error(HOST_NO_NAME) : HOST_LINK_STATUS(__real_)(path, status);
}

extern "C" int __cdecl HOST_RENAME(__real_)(const char *from, const char *to);
extern "C" int __cdecl HOST_RENAME(__wrap_)(const char *from, const char *to)
{
	return changes_nothing(from) ? host_error(HOST_NO_NAME) : HOST_RENAME(__real_)(from, to);
}

extern "C" int __cdecl HOST_UNLINK(__real_)(const char *path);
extern "C" int __cdecl HOST_UNLINK(__wrap_)(const char *path)
{
	return changes_nothing(path) ? host_error(HOST_NO_NAME) : HOST_UNLINK(__real_)(path);
}

/* (the runtime's call for Windows has the path alone) */
extern "C" int __cdecl HOST_MAKE_FOLDER(__real_)(const char *path, unsigned int mode);
extern "C" int __cdecl HOST_MAKE_FOLDER(__wrap_)(const char *path, unsigned int mode)
{
	return changes_nothing(path) ? host_error(HOST_NO_NAME) : HOST_MAKE_FOLDER(__real_)(path, mode);
}

extern "C" int __cdecl HOST_REMOVE_FOLDER(__real_)(const char *path);
extern "C" int __cdecl HOST_REMOVE_FOLDER(__wrap_)(const char *path)
{
	return changes_nothing(path) ? host_error(HOST_NO_NAME) : HOST_REMOVE_FOLDER(__real_)(path);
}

extern "C" void *__cdecl HOST_LIST(__real_)(const char *path);
extern "C" void *__cdecl HOST_LIST(__wrap_)(const char *path)
{
	if (!names_nothing(path))
		return HOST_LIST(__real_)(path);
	host_error(HOST_NO_NAME);
	return NULL;
}

/* Returns true if the file is dead or if it is in g_open and g_fails is set.
   A call on a file in g_open counts as a host call and can pull the disk out before this check. */
static bool fails(int file)
{
	if (file >= 0 && file < FILES && g_open[file])
		count_host_call();
	return file >= 0 && file < FILES && (g_dead[file] || (g_open[file] && g_fails));
}

/* whether a read of SIZE bytes from this open file fails. With g_remembers a dead file still gives a single byte, as a
   system does that has kept a part of it in memory */
static bool read_fails(int file, unsigned int size)
{
	return fails(file) && !(g_remembers && size == 1);
}

extern "C" host_count __cdecl HOST_READ(__real_)(int file, void *bytes, unsigned int size);
extern "C" host_count __cdecl HOST_READ(__wrap_)(int file, void *bytes, unsigned int size)
{
	return read_fails(file, size) ? host_error(g_error) : HOST_READ(__real_)(file, bytes, size);
}

/* A read at a given place. On Linux it leaves the file's position alone. On Windows the position can change.
   The Windows runtime reads a disc's image by this call and makes pread of the call above. */
extern "C" host_count __cdecl HOST_READ_AT(__real_)(int file, void *bytes, unsigned int size, long long place);
extern "C" host_count __cdecl HOST_READ_AT(__wrap_)(int file, void *bytes, unsigned int size, long long place)
{
	return read_fails(file, size) ? host_error(HOST_FAILS) : HOST_READ_AT(__real_)(file, bytes, size, place);
}

extern "C" host_count __cdecl HOST_WRITE(__real_)(int file, const void *bytes, unsigned int size);
extern "C" host_count __cdecl HOST_WRITE(__wrap_)(int file, const void *bytes, unsigned int size)
{
	if (g_breaks_off && g_open[file])
	{
		static char older[0x1000]; /* (a read moves the position too, and leaves the disk as it was) */
		const host_count half = g_loses_the_half ? HOST_READ(__real_)(file, older, size / 2) :
			HOST_WRITE(__real_)(file, bytes, size / 2);
		g_breaks_off = false;
		g_dead[file] = true;
		return half;
	}
	if (g_fails_once && g_open[file])
	{
		g_fails_once = false;
		return host_error(HOST_FAILS);
	}
	if (!fails(file))
		return HOST_WRITE(__real_)(file, bytes, size);
	return g_swallows ? (host_count)size : host_error(HOST_FAILS);
}

/* a file's length, set and asked for */
extern "C" int __cdecl HOST_CUT(__real_)(int file, long long length);
extern "C" int __cdecl HOST_CUT(__wrap_)(int file, long long length)
{
	return fails(file) ? host_error(HOST_FAILS) : HOST_CUT(__real_)(file, length);
}

extern "C" int __cdecl HOST_FILE_STATUS(__real_)(int file, void *status);
extern "C" int __cdecl HOST_FILE_STATUS(__wrap_)(int file, void *status)
{
	return fails(file) ? host_error(HOST_FAILS) : HOST_FILE_STATUS(__real_)(file, status);
}

extern "C" int __cdecl HOST_FLUSH(__real_)(int file);
extern "C" int __cdecl HOST_FLUSH(__wrap_)(int file)
{
	const bool known = file >= 0 && file < FILES;
	while (g_flush_held && known && g_open[file])
		Sleep(1);
	if (!fails(file) && !((g_takes_nothing || g_folders_alone) && known && g_trial[file]))
		return HOST_FLUSH(__real_)(file);
	_InterlockedIncrement(&g_flushes_of_dead);
	return host_error(HOST_FAILS);
}

enum {
	AWAY_MS = 300,                 /* how long the disk is away in pull_out_for_a_moment */
	NO_WAIT_LIMIT_MS = 2000,       /* a call that waits for no disk takes less */
	HELD_MOST_MS = 5000,           /* PORT_HELD_MOST_MS (lost_files.c) */
	SAVE_NO_WAIT_LIMIT_MS = 10000  /* and so does a whole save, which has waits of its own for other programs */
};

/* the disk goes: every file that is open on it stays dead */
static void pull_out()
{
	g_away = true;
	for (int i = 0; i < FILES; i++)
		g_dead[i] = g_dead[i] || g_open[i];
}

/* the disk goes, and the system still remembers its folders */
static void pull_out_but_for_its_folders()
{
	pull_out();
	g_folders_alone = true;
	g_away = false;
}

/* the disk is back, however it went */
static void plug_in()
{
	g_away = g_folders_alone = false;
}

/* a thread that brings the disk back after AWAY_MS */
static DWORD WINAPI plug_in_soon(void *)
{
	Sleep(AWAY_MS);
	plug_in();
	return 0;
}

/* Pulls the disk out now and has it back after AWAY_MS, while the test's next call waits for it. Returns the thread that
   brings it back. The caller has to give that to back_again. */
static HANDLE pull_out_for_a_moment()
{
	g_goes();
	return CreateThread(NULL, 0, plug_in_soon, NULL, 0, NULL);
}

/* waits for that thread to end */
static void back_again(HANDLE thread)
{
	WaitForSingleObject(thread, INFINITE);
	CloseHandle(thread);
}

/* Puts every drive on one stick: what the test pulls out is no longer the folder of n: but the one that holds all drives'
   folders. WHOLE gets the name of n:'s folder. The caller copies it back to g_folder when it is done. */
static void use_one_stick_for_all_drives(char *whole)
{
	test_copy(whole, g_folder);
	g_folder[test_length(g_folder) - test_length("/n")] = 0;
}

/* ---- the game's files ---- */

enum { HEADER = 0x800, PIECE = 0x1000, COPY_WRITE_BYTES = 0x100000 };
static const char g_copy[] = "n:\\cache003.map", g_checkpoint[] = "n:\\savegame0.bin";
static char g_page[PIECE];

/* whether the page read last is of VALUE alone */
static bool page_is(char value)
{
	int i = 0;
	while (i < PIECE && g_page[i] == value)
		i++;
	return i == PIECE;
}

/* whether a page read from POSITION on is of VALUE alone */
static bool reads(HANDLE file, DWORD position, char value)
{
	DWORD done = 0;
	test_fill(g_page, 0, sizeof(g_page));
	return SetFilePointer(file, (LONG)position, NULL, FILE_BEGIN) == position && ReadFile(file, g_page, PIECE, &done, NULL) &&
		done == PIECE && page_is(value);
}

/* whether a page of VALUE is written from POSITION on */
static bool writes(HANDLE file, DWORD position, char value)
{
	DWORD done = 0;
	test_fill(g_page, value, sizeof(g_page));
	return SetFilePointer(file, (LONG)position, NULL, FILE_BEGIN) == position && WriteFile(file, g_page, PIECE, &done, NULL) &&
		done == PIECE;
}

/* Opens a file as the game opens one that it keeps for as long as it runs, and writes eight pages to it: the first is all
   'a', the last all 'h'. Returns its handle. */
static HANDLE open_lasting(const char *name, DWORD flags)
{
	const HANDLE file = test_open(name, GENERIC_READ | GENERIC_WRITE, OPEN_ALWAYS, flags);
	for (int i = 0; i < 8; i++)
		writes(file, i * PIECE, (char)('a' + i));
	FlushFileBuffers(file);
	return file;
}

/* the system's own errors for a network that was down, and where a read of a dead file takes its error from */
#ifdef __ELF__
static const int g_network_errors[] = {110, 112, 107}; /* ETIMEDOUT, EHOSTDOWN, ENOTCONN */
static volatile int *const g_last_file_error = &g_error;
#else
/* a network path that is not found, a network name that is gone, one that is not found */
static const int g_network_errors[] = {53, 64, 67};
static volatile int *const g_last_file_error = &g_system_error;
#endif

/* a read of the map's copy after each of these errors */
static void check_network_errors(HANDLE file)
{
	const int usual = *g_last_file_error;
	bool good = true;
	for (int error : g_network_errors)
	{
		pull_out();
		g_away = false;
		*g_last_file_error = error;
		good = reads(file, 5 * PIECE, 'f') && good;
	}
	*g_last_file_error = usual;
	TEST_CHECK("ReadFile", "a network that was down, in the system's own words for it", good);
}

/* a map's copy that the game reads: right once the disk is back, however it went */
static void copy_is_read_on()
{
	const HANDLE file = open_lasting(g_copy, FILE_FLAG_NO_BUFFERING);
	DWORD done = 0, begun = GetTickCount();
	HANDLE back = pull_out_for_a_moment();
	bool good = reads(file, 3 * PIECE, 'd');
	TEST_CHECK("ReadFile", "a map's copy whose disk is pulled out: the read waits, and has the right bytes once it is back",
		good && GetTickCount() - begun >= AWAY_MS - 20);
	good = ReadFile(file, g_page, PIECE, &done, NULL) && done == PIECE && page_is('e');
	TEST_CHECK("ReadFile", "the next read continues where the last one ended", good);
	back_again(back);

	pull_out();
	g_away = false;
	begun = GetTickCount();
	good = reads(file, PIECE, 'b');
	TEST_CHECK("ReadFile", "a disk that was away while the game asked for nothing: the next read is right, at once",
		good && GetTickCount() - begun < AWAY_MS);

	pull_out();
	g_back_at_once = true;
	good = reads(file, 2 * PIECE, 'c');
	TEST_CHECK("ReadFile", "a disk that comes back between the look for the file and the one for its folder", good);

	check_network_errors(file);
	CloseHandle(file);
}

/* A scanner may hold a file as its disk returns. A disk may also come back and refuse the file for good, such as a stick
   that the system then only lets read. */
static void file_is_refused_as_the_disk_returns()
{
	const HANDLE file = open_lasting(g_copy, FILE_FLAG_NO_BUFFERING);
	DWORD done = 0, begun;
	HANDLE back = pull_out_for_a_moment();
	g_refusals = 20;
	TEST_CHECK("ReadFile", "a file that is held for a moment as its disk returns is read then",
		reads(file, PIECE, 'b') && !g_refusals);
	back_again(back);
	back = pull_out_for_a_moment();
	g_refusals = -1;
	begun = GetTickCount();
	const bool good = !ReadFile(file, g_page, PIECE, &done, NULL);
	TEST_CHECK("ReadFile", "a file that is refused for good does not keep the game waiting",
		good && GetTickCount() - begun < 2 * HELD_MOST_MS);
	g_refusals = 0;
	back_again(back);
	CloseHandle(file);
}

/* the game requests another copy after a failed write unless it has reached the failure limit.
   What was written before may be lost. */
static void copy_in_the_making_begins_anew()
{
	static char piece[COPY_WRITE_BYTES];
	DWORD done;
	const HANDLE file = open_lasting(g_copy, FILE_FLAG_NO_BUFFERING);
	HANDLE back = pull_out_for_a_moment();
	const bool middle = writes(file, 4 * PIECE, 'x'), further = writes(file, 5 * PIECE, 'x');
	TEST_CHECK("WriteFile", "a map's copy in the making whose disk is pulled out: the write fails, and so does the next",
		!middle && !further);
	back_again(back);
	bool good = writes(file, 0, 'n') && writes(file, PIECE, 'o') && reads(file, 0, 'n') && reads(file, PIECE, 'o');
	TEST_CHECK("WriteFile", "written from its beginning again, it is good", good);
	/* so much that the runtime flushes it beside the game */
	g_flushes_of_dead = 0;
	SetFilePointer(file, HEADER, NULL, FILE_BEGIN);
	for (int i = 0; i < 6; i++)
		good = good && WriteFile(file, piece, sizeof(piece), &done, NULL) && done == sizeof(piece);
	FlushFileBuffers(file);
	TEST_CHECK("FlushFileBuffers", "and its flushes go to the file on the disk that is back", good && !g_flushes_of_dead);

	back = pull_out_for_a_moment();
	good = writes(file, 0, 'p') && reads(file, 0, 'p');
	TEST_CHECK("WriteFile", "a write at the beginning of a copy waits for the disk, and is done", good);
	back_again(back);
	CloseHandle(file);
}

/* a system may keep what is written to a file whose disk has gone, and say so only when it is to flush it */
static void writes_that_only_seem_to_work()
{
	const HANDLE file = open_lasting(g_copy, FILE_FLAG_NO_BUFFERING);
	pull_out();
	g_away = false;
	g_swallows = true;
	const bool seemed = writes(file, 4 * PIECE, 'x');
	FlushFileBuffers(file);
	const bool header = writes(file, 0, 'x');
	TEST_CHECK("FlushFileBuffers", "a write that only seemed to work: its flush fails, and so does the copy's header",
		seemed && !header);
	const bool good = writes(file, 0, 'u') && writes(file, PIECE, 'v') && reads(file, PIECE, 'v');
	g_swallows = false;
	TEST_CHECK("WriteFile", "the next copy goes to the disk that is back", good && reads(file, 0, 'u'));
	CloseHandle(file);
}

/* A disk that goes away can keep a flush for a long time: the game's file thread must not stand still for that. The four
   writes of a megabyte each are just enough for the runtime to begin a flush beside the game (PORT_BEHIND_LEAST,
   map_copies.c). */
static void flush_that_stays_with_the_old_disk()
{
	static char piece[COPY_WRITE_BYTES];
	DWORD done;
	const HANDLE file = open_lasting(g_copy, FILE_FLAG_NO_BUFFERING);
	bool good = true;
	g_flush_held = true;
	SetFilePointer(file, HEADER, NULL, FILE_BEGIN);
	for (int i = 0; i < 4; i++)
		good = good && WriteFile(file, piece, sizeof(piece), &done, NULL);
	pull_out();
	g_away = false;
	good = good && writes(file, 0, 'r') && reads(file, 0, 'r');
	TEST_CHECK("WriteFile", "a flush that does not end when the disk goes: the copy is made anew meanwhile", good);
	g_flush_held = false;
	good = writes(file, 0, 's');
	FlushFileBuffers(file);
	TEST_CHECK("FlushFileBuffers", "its failure is not the new copy's", good && writes(file, PIECE, 't') && reads(file, PIECE, 't'));
	CloseHandle(file);
}

/* Writes over the file's first four bytes on the disk, by the host's own calls. It then looks as if the bytes that the game
   wrote there had gone with the system's memory. */
static void spoil_the_start(const char *name)
{
	char path[1100];
	port_host_path(name, path, sizeof(path));
	const int file = HOST_OPEN(__real_)(path, 1 /* to write */, 0);
	HOST_WRITE(__real_)(file, "lost", 4);
	HOST_CLOSE(__real_)(file);
}

/* a checkpoint is not flushed: part of it may be lost, and the game must not go back to half of one */
static void checkpoint_is_not_trusted()
{
	const HANDLE file = open_lasting(g_checkpoint, FILE_ATTRIBUTE_NORMAL);
	HANDLE back = pull_out_for_a_moment();
	bool good = reads(file, 0, 'a') && reads(file, 7 * PIECE, 'h');
	TEST_CHECK("ReadFile", "a checkpoint that is whole on the disk that is back is read", good);
	back_again(back);

	pull_out();
	spoil_the_start(g_checkpoint);
	g_away = false;
	const bool old = reads(file, 7 * PIECE, 'h'), again = reads(file, 7 * PIECE, 'h');
	TEST_CHECK("ReadFile", "one of which a part is lost is not, not even the rest of it", !old && !again);
	TEST_CHECK("WriteFile", "the next checkpoint is written and read", writes(file, 0, 'q') && reads(file, 0, 'q'));

	pull_out();
	g_away = false;
	good = writes(file, PIECE, 'r') && reads(file, 0, 'q') && reads(file, PIECE, 'r');
	TEST_CHECK("WriteFile", "one in the making goes on when the disk has all of it so far", good);
	g_breaks_off = true;
	good = writes(file, 0, 's') && reads(file, 0, 's');
	TEST_CHECK("WriteFile", "so does a write that broke off half-way", good);
	g_breaks_off = g_loses_the_half = true;
	good = !writes(file, 0, 't') && writes(file, 0, 'u') && reads(file, 0, 'u');
	TEST_CHECK("WriteFile", "but not when its first half is lost, in the place of an older checkpoint", good);
	g_loses_the_half = false;
	CloseHandle(file);
	DeleteFileA(g_checkpoint);
}

/* Waits for a file on d: as the film player does and returns the final answer from port_host_disc_wait (host_waits.h).
   *SHOWN tells whether port_host_disk_away reports an active wait during the loop. The window can query that flag. */
static enum port_disk_answer host_reader_waits(int error, struct port_disk_wait *wait, bool *shown)
{
	enum port_disk_answer answer;
	*shown = false;
	while ((answer = port_host_disc_wait(wait, error)) == PORT_DISK_WAITS)
		*shown = *shown || port_host_disk_away();
	return answer;
}

/* with the copy of the game on the disk of the copies */
static void host_reader_waits_with_the_copies()
{
	struct port_disk_wait wait = {0};
	bool shown;
	pull_out();
	const bool begun = port_host_disc_wait(&wait, HOST_FAILS) == PORT_DISK_WAITS && port_host_disk_away();
	port_host_disc_wait_left(&wait);
	TEST_CHECK("port_host_disc_wait_left", "host code can leave a wait while the disk is away", begun && !port_host_disk_away());
	const HANDLE back = pull_out_for_a_moment();
	const enum port_disk_answer answer = host_reader_waits(HOST_FAILS, &wait, &shown);
	TEST_CHECK("port_host_disc_wait", "host code that reads such a file itself waits too, and the window knows",
		answer == PORT_DISK_BACK && shown && !port_host_disk_away());
	back_again(back);
}

/* with the copy of the game on a disk of its own */
static void host_reader_gives_up()
{
	struct port_disk_wait wait = {0};
	bool shown;
	pull_out();
	const DWORD begun = GetTickCount();
	const enum port_disk_answer answer = host_reader_waits(HOST_NO_NAME, &wait, &shown);
	TEST_CHECK("port_host_disc_wait", "host code does not wait for that disk either",
		answer == PORT_DISK_FAILS && !shown && GetTickCount() - begun < NO_WAIT_LIMIT_MS);
	g_away = false;
	const bool again = host_reader_waits(HOST_FAILS, &wait, &shown) == PORT_DISK_BACK &&
		host_reader_waits(HOST_FAILS, &wait, &shown) == PORT_DISK_BACK;
	TEST_CHECK("port_host_disc_wait", "a file on a disk that is there and fails is tried again twice, and no more",
		again && port_host_disc_wait(&wait, HOST_FAILS) == PORT_DISK_FAILS);
	struct port_disk_wait other = {0};
	TEST_CHECK("port_host_disc_wait", "a file that is not there is not waited for",
		port_host_disc_wait(&other, HOST_NO_NAME) == PORT_DISK_FAILS);
}

/* one of the player's own maps on a disk that has n: too, and not z: */
static void copies_of_the_levels_are_there_too(HANDLE own)
{
	static char folder[1200];
	test_copy(folder, g_folder);
	test_copy(folder + test_length(folder), "/n");
	setenv("HALO2_PORT_DRIVE_N", folder, 1);
	port_host_path("n:", folder, sizeof(folder)); /* (makes the folder) */
	const HANDLE back = pull_out_for_a_moment();
	TEST_CHECK("ReadFile", "on the disk of the levels' copies alone: the read waits, and is right", reads(own, 3 * PIECE, 'd'));
	back_again(back);
	setenv("HALO2_PORT_DRIVE_N", "", 1);
}

/* Checks the player's own maps. On the disk of the copies a read or an open waits for the disk. On a disk of their own it
   fails and does not wait. The game reads these maps to make copies and to check the campaign shared map's copy.
   COPY is the name of the player's copy of the game on the stick, a folder or the image of a disc.
   disc_checks.py makes both on one stick. */
static void own_files_wait_with_the_copies(const char *copy)
{
	static const char stick[] = "/stick";
	char whole[1100], own[1200];
	use_one_stick_for_all_drives(whole);
	test_copy(own, g_folder);
	test_copy(own + test_length(own), stick);
	test_copy(own + test_length(own), copy);
	setenv("HALO2_PORT_DRIVE_D", own, 1);
	own[test_length(own) - test_length(copy)] = 0; /* from here on the folder of the stick alone */
	printf("the player's copy of the game: %s\n", copy);

	HANDLE file = test_open("d:\\maps\\own.map", GENERIC_READ, OPEN_EXISTING);
	const bool before = reads(file, 0, 'a');
	HANDLE back = pull_out_for_a_moment();
	TEST_CHECK("ReadFile", "one of the player's own maps, on the disk of the copies: the read waits for it, and is right",
		before && reads(file, 2 * PIECE, 'c'));
	back_again(back);
	DWORD done = 0;
	const bool good = ReadFile(file, g_page, PIECE, &done, NULL) && done == PIECE && page_is('d');
	TEST_CHECK("ReadFile", "the next read continues where the last one ended", good);
	back = pull_out_for_a_moment();
	const HANDLE other = test_open("d:\\maps\\own.map", GENERIC_READ, OPEN_EXISTING);
	TEST_CHECK("CreateFileA", "an open waits too", other != INVALID_HANDLE_VALUE && reads(other, 0, 'a'));
	back_again(back);
	CloseHandle(other);
	host_reader_waits_with_the_copies();

	test_copy(g_folder, own);
	pull_out();
	const DWORD begun = GetTickCount();
	const bool away = reads(file, PIECE, 'b');
	const HANDLE none = test_open("d:\\maps\\own.map", GENERIC_READ, OPEN_EXISTING);
	const bool waited = GetTickCount() - begun >= NO_WAIT_LIMIT_MS;
	TEST_CHECK("ReadFile", "on a disk of its own, which is away: the read fails, and does not wait for it", before && !away && !waited);
	TEST_CHECK("CreateFileA", "and so does an open", none == INVALID_HANDLE_VALUE);
	g_away = false;
	TEST_CHECK("ReadFile", "and is right once the disk is there", reads(file, PIECE, 'b') && reads(file, 7 * PIECE, 'h'));
	copies_of_the_levels_are_there_too(file);
	CloseHandle(file);
	host_reader_gives_up();
	setenv("HALO2_PORT_DRIVE_D", "", 1);
	test_copy(g_folder, whole);
}

/* Checks a file that is no map's copy, here a checkpoint in the place of a font: the system may still answer for a part of
   it after its disk went. The copy is read first, so that a disk has come back by then. The file is then opened anew without
   a look at whether its old descriptor still works. */
static void dead_file_seems_to_work()
{
	const HANDLE copy = open_lasting(g_copy, FILE_FLAG_NO_BUFFERING), font = open_lasting(g_checkpoint, FILE_ATTRIBUTE_NORMAL);
	HANDLE back = pull_out_for_a_moment();
	const bool waited = reads(copy, PIECE, 'b');
	g_remembers = true;
	TEST_CHECK("ReadFile", "a file of which the system still has a part is opened anew too", waited && reads(font, PIECE, 'b'));
	g_remembers = false;
	back_again(back);
	CloseHandle(font);
	CloseHandle(copy);
	DeleteFileA(g_checkpoint);
	DeleteFileA(g_copy);
}

/* a moment later the disk is as it should be, after forget_the_disk or a time in which it failed */
static DWORD WINAPI remember_soon(void *)
{
	Sleep(AWAY_MS);
	g_takes_nothing = g_lacks_the_file = g_fails = false;
	return 0;
}

/* Simulates a missing disk whose root folder still appears to exist. Names below it disappear, except for the
   runtime's trial files. The system accepts a trial file but fails to flush it. */
static void forget_the_disk()
{
	pull_out();
	g_away = false;
	g_takes_nothing = g_lacks_the_file = true;
}

/* a system that remembers the names of a disk that is gone, as Windows does for a network folder: the folder seems to be
   there, and the file in it is not */
static void names_are_remembered()
{
	enum { PATIENCE_MS = 12000 }; /* PORT_SILENT_MOST_MS */
	const HANDLE file = open_lasting(g_copy, FILE_FLAG_NO_BUFFERING);
	forget_the_disk();
	HANDLE back = CreateThread(NULL, 0, remember_soon, NULL, 0, NULL);
	TEST_CHECK("ReadFile", "the disk is gone and its folder seems to be there: the read waits, and is right", reads(file, PIECE, 'b'));
	back_again(back);

	const HANDLE checkpoint = open_lasting(g_checkpoint, FILE_ATTRIBUTE_NORMAL);
	char own[1100];
	port_host_path("d:", own, sizeof(own)); /* (makes the folder) */
	g_fails = g_takes_nothing = true;
	const DWORD begun = GetTickCount();
	const bool first = reads(checkpoint, 0, 'a');
	const DWORD given_up = GetTickCount();
	struct port_disk_wait wait = {0};
	bool shown;
	const bool second = reads(checkpoint, 0, 'a') || host_reader_waits(HOST_FAILS, &wait, &shown) != PORT_DISK_BACK;
	const bool waited_again = GetTickCount() - given_up >= NO_WAIT_LIMIT_MS;
	TEST_CHECK("ReadFile", "a disk that stays so is given up, and is not waited for a second time, for no drive's files",
		!first && given_up - begun >= PATIENCE_MS && !second && !waited_again);
	back = CreateThread(NULL, 0, remember_soon, NULL, 0, NULL);
	TEST_CHECK("ReadFile", "but for a map's copy, which the game cannot do without: the read waits, and is right",
		reads(file, PIECE, 'b'));
	back_again(back);
	TEST_CHECK("ReadFile", "it was there all the time: what the checkpoint holds counts still", reads(checkpoint, 0, 'a'));
	CloseHandle(checkpoint);
	DeleteFileA(g_checkpoint);
	CloseHandle(file);
	DeleteFileA(g_copy);
}

/* Stands in for the window: port_window_answer counts in g_answers how often it is asked on the thread g_game_thread. */
static DWORD g_game_thread;
static volatile LONG g_answers;

int PORT_WINDOW_CALL port_window_answer(void)
{
	if (GetCurrentThreadId() == g_game_thread)
		_InterlockedIncrement(&g_answers);
	return 0;
}

static volatile bool g_read_done;

static DWORD WINAPI read_beside_the_game(void *file)
{
	g_read_done = reads((HANDLE)file, PIECE, 'b');
	return 0;
}

/* no frame comes while the game waits for a disk, and without one the window would answer nobody */
static void window_answers_meanwhile()
{
	const HANDLE file = open_lasting(g_copy, FILE_FLAG_NO_BUFFERING);
	g_game_thread = GetCurrentThreadId();
	SwitchToThread();
	TEST_CHECK("SwitchToThread", "with every disk there the game's waits ask nothing of the window", !g_answers &&
		!port_host_disk_away());
	HANDLE back = pull_out_for_a_moment();
	const bool good = reads(file, 0, 'a');
	TEST_CHECK("ReadFile", "a read of the game's own thread that waits for a disk: the window answers", good && g_answers > 0);
	back_again(back);

	pull_out();
	const HANDLE reader = CreateThread(NULL, 0, read_beside_the_game, file, 0, NULL);
	while (!port_host_disk_away())
		Sleep(1);
	g_answers = 0;
	for (int i = 0; i < 10; i++)
		SwitchToThread();
	TEST_CHECK("SwitchToThread", "the game's loop until another thread has read: the window answers at each turn",
		g_answers == 10 && !g_read_done);
	g_away = false;
	WaitForSingleObject(reader, INFINITE);
	CloseHandle(reader);
	TEST_CHECK("port_host_disk_away", "with the disk back nothing waits any more", g_read_done && !port_host_disk_away());
	CloseHandle(file);
	DeleteFileA(g_copy);
}

#include "lost_files_test_saves.h"

/* calls that name a file or a folder of a disk that the game waits for */
static bool folder_is_made() { return CreateDirectoryA("n:\\new", NULL) != 0; }
static bool folder_is_there() { return GetFileAttributesA("n:\\new") == FILE_ATTRIBUTE_DIRECTORY; }
static bool folder_is_removed() { return RemoveDirectoryA("n:\\new") != 0; }
static bool file_is_deleted() { return DeleteFileA(g_copy) != 0; }
static bool file_is_found()
{
	WIN32_FIND_DATA found;
	const HANDLE search = FindFirstFileA("n:\\cache*.map", &found);
	return search != INVALID_HANDLE_VALUE && CloseHandle(search);
}
static bool room_is_told()
{
	ULARGE_INTEGER available, total, room;
	return GetDiskFreeSpaceExA("n:\\", &available, &total, &room) && total.QuadPart;
}

/* each of these calls waits for the disk before looking up the name. The game would take a missing name for the
   truth. */
static void names_wait()
{
	static const struct
	{
		const char *call;
		bool (*works)();
	} calls[] = {{"CreateDirectoryA", folder_is_made}, {"GetFileAttributesA", folder_is_there}, {"FindFirstFileA", file_is_found},
		{"GetDiskFreeSpaceExA", room_is_told}, {"DeleteFileA", file_is_deleted}, {"RemoveDirectoryA", folder_is_removed}};
	CloseHandle(open_lasting(g_copy, FILE_ATTRIBUTE_NORMAL));
	for (const auto &one : calls)
	{
		HANDLE back = pull_out_for_a_moment();
		g_answers = 0;
		const bool good = one.works() && g_answers > 0;
		TEST_CHECK(one.call, "a call that names something on a disk that is away: it waits, and has the right answer", good);
		back_again(back);
	}
}

/* ---- a save ---- */

/* where the disk goes away while a save is written. The test follows signed_file_write_work in
   saved_game_file_tasks.cpp
   through the header. It skips the signature and adds a separate flush test. */
enum { BEFORE_THE_OPEN, BEFORE_THE_BODY, IN_THE_BODY, BEFORE_THE_HEADER, BEFORE_THE_FLUSH, BEFORE_THE_CLOSE, STAYS };
static char g_campaign[300];

/* writes a save with a header of the letter VALUE and a body of the next one; false where the game hears of a failure */
static bool save_written(char value, int away)
{
	HANDLE back = NULL;
	if (away == BEFORE_THE_OPEN)
		back = pull_out_for_a_moment();
	const HANDLE file = test_open(g_campaign, GENERIC_WRITE, OPEN_ALWAYS);
	bool good = file != INVALID_HANDLE_VALUE && writes(file, 0, 0);
	if (away == BEFORE_THE_BODY)
		back = pull_out_for_a_moment();
	g_breaks_off = away == IN_THE_BODY;
	for (int i = 1; i < 8; i++)
		good = good && writes(file, i * PIECE, (char)(value + 1));
	if (away == BEFORE_THE_HEADER)
		back = pull_out_for_a_moment();
	good = good && writes(file, 0, value);
	if (away == BEFORE_THE_FLUSH)
	{
		back = pull_out_for_a_moment();
		FlushFileBuffers(file);
	}
	if (away == BEFORE_THE_CLOSE)
		back = pull_out_for_a_moment();
	if (file != INVALID_HANDLE_VALUE)
		CloseHandle(file);
	if (back)
		back_again(back);
	return good;
}

static bool save_is(char value)
{
	const HANDLE file = test_open(g_campaign, GENERIC_READ, OPEN_EXISTING);
	bool good = file != INVALID_HANDLE_VALUE && GetFileSize(file, NULL) == 8 * PIECE && reads(file, 0, value);
	for (int i = 1; i < 8; i++)
		good = good && reads(file, i * PIECE, (char)(value + 1));
	if (file != INVALID_HANDLE_VALUE)
		CloseHandle(file);
	return good;
}

/* Whether the save's folder has two files. So many has a finished save, the campaign's file and the save's name, and one more
   would be left over from a write. Which files they are is not looked at here. */
static bool save_has_two_files()
{
	char all[300];
	WIN32_FIND_DATA found;
	int files = 0;
	test_copy(all, g_campaign);
	test_copy(all + test_length(all) - test_length("auxilary.bin"), "*");
	const HANDLE search = FindFirstFileA(all, &found);
	if (search == INVALID_HANDLE_VALUE)
		return false;
	do
		files += !(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY);
	while (FindNextFileA(search, &found));
	CloseHandle(search);
	return files == 2;
}

static const struct
{
	int away;
	const char *what;
} g_save_steps[] = {
	{BEFORE_THE_OPEN, "a save on the disk of the copies that goes away before the file is opened: written once it is back"},
	{BEFORE_THE_BODY, "the same before its body is written"},
	{IN_THE_BODY, "the same in the middle of a write, and it is back at once"},
	{BEFORE_THE_HEADER, "the same before its header is written: the body may be lost, and is written again"},
	{BEFORE_THE_FLUSH, "the same before it is flushed"},
	{BEFORE_THE_CLOSE, "the same before it is closed"}};
enum { SAVE_STEPS = sizeof(g_save_steps) / sizeof(g_save_steps[0]) };

/* Checks that a save survives disk removal when there is no room for a second file. The new save overwrites the
   old one, so an interruption during the overwrite can leave neither save whole. */
static void save_over_the_old_one_waits()
{
	g_is_full = true;
	bool all_good = save_written('a', STAYS) && save_is('a');
	for (int i = 0; i < SAVE_STEPS; i++)
	{
		const char value = (char)('c' + 2 * i);
		const bool good = save_written(value, g_save_steps[i].away) && save_is(value) && save_has_two_files();
		if (!good)
			printf("written over the old save: %s: no\n", g_save_steps[i].what);
		all_good = all_good && good;
	}
	g_is_full = false;
	TEST_CHECK("WriteFile", "the same with no room for a second file, so that the old save is written over", all_good);
}

/* Checks what happens if the disk goes away just before a write extends a save being overwritten in place. What the
   game wrote until then is still in memory (port_save_gather, save_full_disk.c) and has to reach the disk too. When the
   game renames a profile, it creates the file without space for the signature and then appends it
   (saved_game_file_copy_create and saved_game_file_write, saved_game_file_tasks.cpp). */
static void signature_behind_the_old_end()
{
	enum { OLD_LENGTH = 8 * PIECE };
	bool good = save_written('q', STAYS);
	g_is_full = true;
	HANDLE file = test_open(g_campaign, GENERIC_WRITE, OPEN_EXISTING);
	good = good && writes(file, 0, 's');
	HANDLE back = pull_out_for_a_moment();
	good = good && writes(file, OLD_LENGTH, 't');
	back_again(back);
	CloseHandle(file);
	g_is_full = false;
	file = test_open(g_campaign, GENERIC_READ, OPEN_EXISTING);
	good = good && GetFileSize(file, NULL) == OLD_LENGTH + PIECE && reads(file, 0, 's') && reads(file, PIECE, 'r') &&
		reads(file, OLD_LENGTH, 't');
	CloseHandle(file);
	DeleteFileA(g_campaign);
	TEST_CHECK("WriteFile", "a write past the old end preserves each part", good);
}

/* a disk that is there and fails is not waited for. (output_checks.py looks for the line that tells the player) */
static void save_over_the_old_one_fails()
{
	g_is_full = true;
	const HANDLE over = test_open(g_campaign, GENERIC_WRITE, OPEN_ALWAYS);
	const bool taken = writes(over, 0, 'Z');
	g_fails_once = true;
	CloseHandle(over);
	g_is_full = false;
	TEST_CHECK("CloseHandle", "one to be written over the old save, whose write fails on a disk that is there: it is not tried again",
		taken && !g_fails_once && !save_is('Z'));
}

/* Checks the saves, first with the plays of lost_files_test_saves.h. On the disk of the copies a save waits for the disk and
   is whole in the end. On a disk of its own it fails and does not wait. The game saves a campaign once, as the player leaves
   the level, and does not try again. */
static void save_waits_with_the_copies()
{
	char whole[1100];
	use_one_stick_for_all_drives(whole);
	names_wait_with_the_copies();
	XCreateSaveGame("u:\\", L"lost", CREATE_NEW, 0, g_campaign, 256);
	test_copy(g_campaign + test_length(g_campaign), "auxilary.bin");
	TEST_CHECK("WriteFile", "a save on a disk that stays", save_written('A', STAYS) && save_is('A') && save_has_two_files());
	for (int i = 0; i < SAVE_STEPS; i++)
	{
		const char value = (char)('C' + 2 * i);
		const bool good = save_written(value, g_save_steps[i].away);
		TEST_CHECK("WriteFile", g_save_steps[i].what, good && save_is(value) && save_has_two_files());
	}
	save_over_the_old_one_waits();
	signature_behind_the_old_end();
	save_written('M', STAYS);

	HANDLE file = test_open(g_campaign, GENERIC_WRITE, OPEN_ALWAYS);
	HANDLE back = pull_out_for_a_moment();
	const bool part = writes(file, 0, 'M');
	back_again(back);
	CloseHandle(file);
	TEST_CHECK("WriteFile", "one that is written in part keeps the rest of the old one", part && save_is('M'));

	file = test_open(g_campaign, GENERIC_READ, OPEN_EXISTING);
	const bool before = reads(file, 0, 'M');
	back = pull_out_for_a_moment();
	TEST_CHECK("ReadFile", "a save that is read as the disk goes away: the read waits, and is right",
		before && reads(file, PIECE, 'N') && reads(file, 7 * PIECE, 'N'));
	back_again(back);
	CloseHandle(file);

	/* a disk of the saves alone: the game goes on, and has words of its own for a save that failed */
	port_host_path("u:", g_folder, sizeof(g_folder));
	const HANDLE other = test_open(g_campaign, GENERIC_WRITE, OPEN_ALWAYS);
	pull_out();
	const DWORD begun = GetTickCount();
	const bool written = writes(other, 0, 'X');
	CloseHandle(other);
	TEST_CHECK("WriteFile", "a save whose disk alone is away: the write fails, and does not wait for it",
		!written && GetTickCount() - begun < SAVE_NO_WAIT_LIMIT_MS);
	g_away = false;
	TEST_CHECK("WriteFile", "and the save before it is still there", save_is('M'));
	save_over_the_old_one_fails();
	test_copy(g_folder, whole);
	XDeleteSaveGame("u:\\", L"lost");
}

/* no call may wait for a disk that is there */
static void failing_disk()
{
	const HANDLE file = open_lasting(g_copy, FILE_FLAG_NO_BUFFERING);
	const DWORD begun = GetTickCount();
	g_fails = true;
	const bool written = writes(file, PIECE, 'x'), read = reads(file, 0, 'a');
	const bool waited = GetTickCount() - begun >= NO_WAIT_LIMIT_MS;
	g_fails = false;
	TEST_CHECK("ReadFile", "a disk that is there and fails: the read fails, and nothing waits", !read && !waited);
	TEST_CHECK("WriteFile", "and so does the write", !written);
	TEST_CHECK("ReadFile", "what can be read again later is right", reads(file, PIECE, 'b'));

	const HANDLE checkpoint = open_lasting(g_checkpoint, FILE_ATTRIBUTE_NORMAL);
	g_fails = true;
	const bool any = writes(checkpoint, PIECE, 'x') || reads(checkpoint, 0, 'a');
	g_fails = false;
	TEST_CHECK("ReadFile", "a checkpoint on such a disk: what it holds counts still", !any && reads(checkpoint, 0, 'a'));
	CloseHandle(checkpoint);
	DeleteFileA(g_checkpoint);

	pull_out();
	g_lacks_the_file = true;
	g_away = false;
	TEST_CHECK("ReadFile", "another disk in its place, without the file: the read fails, and nothing waits", !reads(file, 0, 'a'));
	g_lacks_the_file = false;
	CloseHandle(file);
	DeleteFileA(g_copy);
}

#ifdef __ELF__
/* the folder's lock goes with the disk: the disk that is back has a folder that nobody has locked */
extern "C" int __cdecl flock(int file, int how);

/* whether another program could lock the folder now */
static bool other_copy_takes_the_folder()
{
	const int file = HOST_OPEN(__real_)(g_folder, 0, 0);
	const bool took = file >= 0 && flock(file, 2 | 4 /* alone, no wait */) == 0;
	HOST_CLOSE(__real_)(file);
	return took;
}

/* the disk that is back has its folder made anew, with the same copy in it */
static void folder_is_locked_again()
{
	static const char name[] = "/cache003.map";
	char aside[1200], from[1300], to[1300];
	const HANDLE file = open_lasting(g_copy, FILE_FLAG_NO_BUFFERING);
	const bool before = !other_copy_takes_the_folder();
	pull_out();
	test_copy(aside, g_folder);
	test_copy(aside + test_length(aside), "-away");
	test_copy(from, aside);
	test_copy(from + test_length(from), name);
	test_copy(to, g_folder);
	test_copy(to + test_length(to), name);
	/* The simulated disk is away. Use the host directly to prepare its replacement. */
	const bool ready = HOST_RENAME(__real_)(g_folder, aside) == 0 && HOST_MAKE_FOLDER(__real_)(g_folder, 0777) == 0 &&
		HOST_RENAME(__real_)(from, to) == 0 && other_copy_takes_the_folder();
	TEST_CHECK("XMountSecondaryUtilityDrive", "the replacement folder is free before the disk returns", ready);
	if (!ready)
	{
		plug_in();
		CloseHandle(file);
		return;
	}
	HANDLE back = CreateThread(NULL, 0, plug_in_soon, NULL, 0, NULL);
	const bool good = reads(file, PIECE, 'b');
	TEST_CHECK("XMountSecondaryUtilityDrive", "a folder whose disk is back is this copy's own again",
		before && good && !other_copy_takes_the_folder());
	back_again(back);
	CloseHandle(file);
	DeleteFileA(g_copy);
}
#else
/* (only the Linux disk of this test loses a lock) */
static void folder_is_locked_again()
{
}
#endif

int main()
{
	test_own_root();
	XMountSecondaryUtilityDrive();
	port_host_path("n:", g_folder, sizeof(g_folder));
	copy_is_read_on();
	file_is_refused_as_the_disk_returns();
	copy_in_the_making_begins_anew();
	writes_that_only_seem_to_work();
	flush_that_stays_with_the_old_disk();
	checkpoint_is_not_trusted();
	own_files_wait_with_the_copies("/copy");
	own_files_wait_with_the_copies("/disc.iso");
	dead_file_seems_to_work();
	names_are_remembered();
	window_answers_meanwhile();
	names_wait();
	save_waits_with_the_copies();
	failing_disk();
	folder_is_locked_again();
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
