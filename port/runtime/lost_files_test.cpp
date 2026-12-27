/* port/runtime/lost_files_test.cpp: tests of a disk that goes away while the
   game has files open on it, and of its return (lost_files.c). main, at the
   end, has one function for each kind of file: the copies of the maps, which
   the game reads for as long as it runs, its checkpoints, the player's own
   maps in a folder and in an image.

   The first part of this file is the disk. The linker puts its stand-ins for
   the host's calls in the runtime's way. While the disk is away it has no
   names, and a file that was open as it went stays dead when it is back.
   The test starts only in a marked folder (test_root.h). */

#include "test.h"
#include "test_root.h"
#include "host_paths.h"

enum { HOST_NO_NAME = 2, HOST_FAILS = 5 }; /* ENOENT and EIO on both */
#ifdef __ELF__
extern "C" int *__cdecl __errno_location(void);
#define HOST_OPEN(prefix) prefix##open64
#define HOST_READ(prefix) prefix##read
#define HOST_WRITE(prefix) prefix##write
#define HOST_FLUSH(prefix) prefix##fsync
#ifdef PORT_ARM64_32
#define HOST_STATUS(prefix) prefix##stat64
typedef long long host_count;
#else
#define HOST_STATUS(prefix) prefix##__stat64_time64
typedef int host_count;
#endif
static int host_error(int e)
{
	*__errno_location() = e;
	return -1;
}
#else
extern "C" int *__cdecl _errno(void);
extern "C" unsigned long *__cdecl __doserrno(void);
#define HOST_OPEN(prefix) prefix##port_host_open
#define HOST_READ(prefix) prefix##_read
#define HOST_WRITE(prefix) prefix##_write
#define HOST_FLUSH(prefix) prefix##_commit
#define HOST_STATUS(prefix) prefix##port_host_stat
typedef int host_count;
static int host_error(int e)
{
	enum { DEVICE_IS_NOT_CONNECTED = 1167 };
	*_errno() = e;
	*__doserrno() = e == HOST_FAILS ? DEVICE_IS_NOT_CONNECTED : 0;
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
static volatile bool g_fails;            /* it is there, and every read and write of its files fails */
static volatile bool g_lacks_the_file;   /* it is there, and its files are not */
static volatile bool g_open[FILES], g_dead[FILES]; /* the files on it; those that were open as it went */
static volatile int g_error = HOST_FAILS; /* what a read of a dead file gives */
static volatile LONG g_flushes_of_dead;
static volatile bool g_flush_held;       /* a flush takes until this is taken back */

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

/* whether the stand-in disk has no such name now */
static bool names_nothing(const char *path)
{
	const int place = on_the_disk(path);
	return place >= 0 && (g_away || (place && g_lacks_the_file));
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
	const int file = HOST_OPEN(__real_)(path, flags, mode);
	if (file >= 0 && file < FILES)
	{
		g_open[file] = on_the_disk(path) == 1;
		g_dead[file] = false;
	}
	return file;
}

extern "C" int __cdecl HOST_STATUS(__real_)(const char *path, void *status);
extern "C" int __cdecl HOST_STATUS(__wrap_)(const char *path, void *status)
{
	return names_nothing(path) ? host_error(HOST_NO_NAME) : HOST_STATUS(__real_)(path, status);
}

/* whether a call on this open file fails */
static bool fails(int file)
{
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

#ifdef __ELF__
/* (on Windows the runtime makes this call of the one above) */
extern "C" host_count __cdecl __real_pread64(int file, void *bytes, unsigned int size, long long place);
extern "C" host_count __cdecl __wrap_pread64(int file, void *bytes, unsigned int size, long long place)
{
	return read_fails(file, size) ? host_error(HOST_FAILS) : __real_pread64(file, bytes, size, place);
}
#else
/* a file in the image of the disc is read by this call */
extern "C" host_count __cdecl __real_port_host_read_at(int file, void *bytes, unsigned int size, long long place);
extern "C" host_count __cdecl __wrap_port_host_read_at(int file, void *bytes, unsigned int size, long long place)
{
	return read_fails(file, size) ? host_error(HOST_FAILS) : __real_port_host_read_at(file, bytes, size, place);
}
#endif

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
	if (!fails(file))
		return HOST_WRITE(__real_)(file, bytes, size);
	return g_swallows ? (host_count)size : host_error(HOST_FAILS);
}

extern "C" int __cdecl HOST_FLUSH(__real_)(int file);
extern "C" int __cdecl HOST_FLUSH(__wrap_)(int file)
{
	while (g_flush_held)
		Sleep(1);
	if (!fails(file))
		return HOST_FLUSH(__real_)(file);
	_InterlockedIncrement(&g_flushes_of_dead);
	return host_error(HOST_FAILS);
}

#ifdef __ELF__
extern "C" int __cdecl close(int file);
#define host_close close
#else
extern "C" int __cdecl _close(int file);
#define host_close _close
#endif

enum {
	AWAY_MS = 300,           /* how long the disk is away in pull_out_for_a_moment */
	NO_WAIT_LIMIT_MS = 2000  /* a call that took less did not wait for a disk */
};

/* the disk goes: every file that is open on it stays dead */
static void pull_out()
{
	g_away = true;
	for (int i = 0; i < FILES; i++)
		g_dead[i] = g_dead[i] || g_open[i];
}

/* a thread that brings the disk back after AWAY_MS */
static DWORD WINAPI plug_in_soon(void *)
{
	Sleep(AWAY_MS);
	g_away = false;
	return 0;
}

/* the disk goes now, and is back while the test's next call waits for it */
static HANDLE pull_out_for_a_moment()
{
	pull_out();
	return CreateThread(NULL, 0, plug_in_soon, NULL, 0, NULL);
}

/* waits for that thread to end */
static void back_again(HANDLE thread)
{
	WaitForSingleObject(thread, INFINITE);
	CloseHandle(thread);
}

/* ---- the game's files ---- */

enum { HEADER = 0x800, PIECE = 0x1000, MAP = 0x100000 };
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

/* a file for the length of a game, with a page of each letter from 'a' on */
static HANDLE open_lasting(const char *name, DWORD flags)
{
	const HANDLE file = test_open(name, GENERIC_READ | GENERIC_WRITE, OPEN_ALWAYS, flags);
	for (int i = 0; i < 8; i++)
		writes(file, i * PIECE, (char)('a' + i));
	FlushFileBuffers(file);
	return file;
}

/* a read of the map's copy after each of Linux's own errors for a network that was down. A Windows program has the
   error of any lost disk (HOST_FAILS) for all of them */
static void check_network_errors(HANDLE file)
{
#ifdef __ELF__
	static const int network_errors[] = {110, 112, 107}; /* ETIMEDOUT, EHOSTDOWN, ENOTCONN */
	bool good = true;
	for (int i = 0; i < 3; i++)
	{
		pull_out();
		g_away = false;
		g_error = network_errors[i];
		good = reads(file, 5 * PIECE, 'f') && good;
	}
	g_error = HOST_FAILS;
	TEST_CHECK("ReadFile", "a network that was down, in Linux's own words for it", good);
#else
	(void)file;
#endif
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
	TEST_CHECK("ReadFile", "and the next one goes on behind it", good);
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

/* the game makes a copy anew when one write of it fails: what was written before may be lost */
static void copy_in_the_making_begins_anew()
{
	static char piece[MAP];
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

/* a disk that goes away can keep a flush for a long time: the game's file thread must not stand still for that */
static void flush_that_stays_with_the_old_disk()
{
	static char piece[MAP];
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

/* the file's first bytes on the disk are others than those that the game wrote: these have gone with the system's memory */
static void spoil_the_start(const char *name)
{
	char path[1100];
	port_host_path(name, path, sizeof(path));
	const int file = HOST_OPEN(__real_)(path, 1 /* to write */, 0);
	HOST_WRITE(__real_)(file, "lost", 4);
	host_close(file);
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

/* the player's own maps: the game reads them only to copy one, and plays on without */
static void own_files_wait_with_the_copies()
{
	char data[1200], whole[1100];
	CreateDirectoryA("n:\\data", NULL);
	CloseHandle(open_lasting("n:\\data\\own.map", FILE_ATTRIBUTE_NORMAL));
	test_copy(whole, g_folder);
	test_copy(data, g_folder);
	test_copy(data + test_length(data), "/data");
	setenv("HALO2_PORT_DRIVE_D", data, 1);
	const HANDLE file = test_open("d:\\own.map", GENERIC_READ, OPEN_EXISTING);
	const bool before = reads(file, 0, 'a');
	test_copy(g_folder, data); /* a disk of their own */
	pull_out();
	const bool away = reads(file, PIECE, 'b');
	TEST_CHECK("ReadFile", "one of the player's own maps whose disk alone is away: the read fails, and does not wait for it",
		before && !away);
	const HANDLE none = test_open("d:\\own.map", GENERIC_READ, OPEN_EXISTING);
	TEST_CHECK("CreateFileA", "and so does an open", none == INVALID_HANDLE_VALUE);
	g_away = false;
	TEST_CHECK("ReadFile", "and is right once the disk is there", reads(file, PIECE, 'b'));

	test_copy(g_folder, whole); /* the disk of the copies */
	HANDLE back = pull_out_for_a_moment();
	TEST_CHECK("ReadFile", "one on the disk of the copies: the read waits for it, and is right", reads(file, 2 * PIECE, 'c'));
	back_again(back);
	back = pull_out_for_a_moment();
	const HANDLE other = test_open("d:\\own.map", GENERIC_READ, OPEN_EXISTING);
	TEST_CHECK("CreateFileA", "and so does an open", other != INVALID_HANDLE_VALUE && reads(other, 0, 'a'));
	back_again(back);
	CloseHandle(other);
	CloseHandle(file);
	setenv("HALO2_PORT_DRIVE_D", "", 1);
	DeleteFileA("n:\\data\\own.map");
	RemoveDirectoryA("n:\\data");
}

/* whether the next page of the image's map is read, by two of its letters */
static bool reads_image_page(HANDLE file)
{
	DWORD done = 0;
	test_fill(g_page, 0, sizeof(g_page));
	return ReadFile(file, g_page, PIECE, &done, NULL) && done == PIECE && g_page[0] == 'd' && g_page[3] == 'h';
}

/* the same maps in the image of the player's disc, n:\stick\disc.iso, which disc_checks.py has made */
static void image_waits_with_the_copies()
{
	static const char map[] = "d:\\maps\\a.map";
	char image[1200], stick[1100], whole[1100];
	test_copy(whole, g_folder);
	test_copy(stick, g_folder);
	test_copy(stick + test_length(stick), "/stick");
	test_copy(image, stick);
	test_copy(image + test_length(image), "/disc.iso");
	test_copy(g_folder, stick); /* a disk of its own */
	setenv("HALO2_PORT_DRIVE_D", image, 1);
	const HANDLE file = test_open(map, GENERIC_READ, OPEN_EXISTING);
	const bool before = reads_image_page(file);
	pull_out();
	const DWORD begun = GetTickCount();
	DWORD done;
	const bool away = SetFilePointer(file, 0, NULL, FILE_BEGIN) == 0 && ReadFile(file, g_page, PIECE, &done, NULL);
	TEST_CHECK("ReadFile", "a map in the image of the disc whose disk alone is away: the read fails, and does not wait for it",
		before && !away && GetTickCount() - begun < NO_WAIT_LIMIT_MS);
	g_away = false;
	TEST_CHECK("ReadFile", "and is right once the disk is there", reads_image_page(file));
	test_copy(g_folder, whole); /* the disk of the copies */
	HANDLE back = pull_out_for_a_moment();
	const bool good = SetFilePointer(file, 0, NULL, FILE_BEGIN) == 0 && reads_image_page(file);
	TEST_CHECK("ReadFile", "one on the disk of the copies: the read waits for it, and is right", good);
	back_again(back);
	CloseHandle(file);
	setenv("HALO2_PORT_DRIVE_D", "", 1);
}

/* a file such as a font: the system may still answer for a part of it after its disk went */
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
extern "C" int __cdecl rename(const char *from, const char *to);
extern "C" int __cdecl mkdir(const char *path, unsigned int mode);
extern "C" int __cdecl flock(int file, int how);

/* whether another program could lock the folder now */
static bool other_copy_takes_the_folder()
{
	const int file = HOST_OPEN(__real_)(g_folder, 0, 0);
	const bool took = file >= 0 && flock(file, 2 | 4 /* alone, no wait */) == 0;
	close(file);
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
	rename(g_folder, aside);
	mkdir(g_folder, 0777);
	test_copy(from, aside);
	test_copy(from + test_length(from), name);
	test_copy(to, g_folder);
	test_copy(to + test_length(to), name);
	rename(from, to);
	HANDLE back = CreateThread(NULL, 0, plug_in_soon, NULL, 0, NULL);
	const bool good = reads(file, PIECE, 'b');
	TEST_CHECK("XMountSecondaryUtilityDrive", "a folder whose disk is back is this copy's own again",
		before && good && !other_copy_takes_the_folder());
	back_again(back);
	CloseHandle(file);
	DeleteFileA(g_copy);
}
#else
/* (the runtime tries the lock again on Linux alone) */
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
	copy_in_the_making_begins_anew();
	writes_that_only_seem_to_work();
	flush_that_stays_with_the_old_disk();
	checkpoint_is_not_trusted();
	own_files_wait_with_the_copies();
	image_waits_with_the_copies();
	dead_file_seems_to_work();
	failing_disk();
	folder_is_locked_again();
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
