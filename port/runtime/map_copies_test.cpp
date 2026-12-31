/* port/runtime/map_copies_test.cpp: Tests what is different about the
   game's copies of the player's maps (map_copies.c): their length, which some
   disks would write out as zeros, and their way to the disk, a flush at a time
   beside the game. It also tests how the runtime measures the time the game
   waits for the thread that writes them (game_waits.c).

   Start at main for the order of the tests. See copies_on_each_disk for when
   map copies reach disk, copy_lengths for their length and game_waits for
   the waits.

   The linker puts stand-ins in the place of the host's write, flush, clock
   and length: a disk is as slow, as full or as broken as a check wants it.
   The test starts only in a marked folder (test_root.h). */

#include "test.h"
#include "test_root.h"
#include "host_waits.h"

/* the host's flush, counted, and made to fail when asked (the linker puts it
   in the runtime's way). The runtime calls it on two threads */
static volatile LONG g_flushes, g_flushes_here, g_flushes_done; /* all, those on the game's own thread, successful simulated flushes */
static volatile bool g_fail_flush;
static volatile int g_flush_ms = -1; /* milliseconds that a simulated flush takes; -1: the host's own flush runs */
static volatile bool g_flush_held;   /* while set, a simulated flush on the runtime's thread does not end */
static volatile bool g_held_fails;   /* the next simulated flush on that thread fails at its end, once */
static volatile LONG g_written, g_on_disk; /* megabytes: those written, and of them those that a finished simulated flush covers */
static DWORD g_game_thread;
enum { HOST_FAILS = 5 }; /* EIO on both */
#ifdef __ELF__
#define HOST_WRITE(prefix) prefix##write
#define HOST_FLUSH(prefix) prefix##fsync
static void host_fails() { host_errno() = HOST_FAILS; }
#else
#define HOST_WRITE(prefix) prefix##_write
#define HOST_FLUSH(prefix) prefix##_commit
extern "C" unsigned long *__cdecl __doserrno(void);
enum { HOST_BAD_DESCRIPTOR = 9 }; /* EBADF */
static void host_fails()
{
	host_errno() = HOST_FAILS;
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
	/* The C library reports a bad descriptor when Windows denies the flush. */
	host_errno() = HOST_BAD_DESCRIPTOR;
	*__doserrno() = ERROR_ACCESS_DENIED;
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

/* Move the file pointer to the requested length and set the end there. */
static bool set_file_length(HANDLE file, DWORD length)
{
	return SetFilePointer(file, (LONG)length, NULL, FILE_BEGIN) == length && SetEndOfFile(file);
}

/* The file of a map's copy, as the game opens it (cache_files_open_slots,
   cache_file_reads.cpp): its whole length first, then as many bytes as a map
   has, its header last. */
enum { WHOLE = 0x5000000, MAP = 0x180000, HEADER = 0x800 };
/* Allow a small extension on creation and one allocation trial on reopening (port_length_costs). */
enum { NEW_COPY_LIMIT = 2 << 20, ALLOCATION_TRIAL = 1 << 20, REOPENED_COPY_LIMIT = HEADER + MAP + ALLOCATION_TRIAL };
enum { MAP_SIGNATURE = 0x68656164, MAP_VERSION = 8 };
static const char g_copy[] = "n:\\cache003.map";
static char g_page[0x1000]; /* what is read back of it */

static HANDLE open_unbuffered(const char *name)
{
	return test_open(name, GENERIC_READ | GENERIC_WRITE, OPEN_ALWAYS, FILE_FLAG_NO_BUFFERING);
}

/* reads ASKED bytes from POSITION on into g_page, which held 'k' before: whether COUNT of them came */
static bool page_at(HANDLE file, DWORD position, DWORD asked, DWORD count)
{
	DWORD done = 0;
	test_fill(g_page, 'k', sizeof(g_page));
	return SetFilePointer(file, (LONG)position, NULL, FILE_BEGIN) == position && ReadFile(file, g_page, asked, &done, NULL) && done == count;
}

/* Check that the game sees the full length of a map copy without asking
   the disk to allocate it all. A memory stick can write out the empty
   space when a file grows. Check that unwritten bytes read as zeros,
   reads stop at the end and the copy keeps its length when reopened. */
static void copy_on_a_stick()
{
	static char piece[0x80000];
	static const DWORD header[3] = {MAP_SIGNATURE, MAP_VERSION, HEADER + MAP};
	DWORD count = 0;
	g_longest_length = 0;
	HANDLE file = open_unbuffered(g_copy);
	bool good = GetFileSize(file, NULL) == 0 && set_file_length(file, WHOLE) && GetFileSize(file, NULL) == WHOLE;
	TEST_CHECK("SetEndOfFile", "a map's copy on a disk that writes empty room out: it has the length, and the disk is not given it",
		good && g_longest_length <= NEW_COPY_LIMIT);
	test_fill(piece, 'm', sizeof(piece));
	SetFilePointer(file, 0, NULL, FILE_BEGIN);
	WriteFile(file, piece, HEADER, &count, NULL);
	good = page_at(file, 0, sizeof(g_page), sizeof(g_page)) && test_bytes_equal(g_page, HEADER, 'm') &&
		test_bytes_equal(g_page + HEADER, sizeof(g_page) - HEADER, 0) &&
		SetFilePointer(file, 0, NULL, FROM_CURRENT_POSITION) == sizeof(g_page);
	TEST_CHECK("ReadFile", "there, across what was written: zeros after it, and the position goes on", good);
	good = page_at(file, WHOLE - 0x10, 0x20, 0x10) && test_bytes_equal(g_page, 0x10, 0) && test_bytes_equal(g_page + 0x10, 0x10, 'k') &&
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
	good = GetFileSize(file, NULL) == WHOLE && g_longest_length <= REOPENED_COPY_LIMIT && page_at(file, 0, HEADER, HEADER) &&
		memcmp(g_page, header, sizeof(header[0])) == 0 && g_page[HEADER - 1] == 'm';
	TEST_CHECK("GetFileSize", "such a copy at the next start: the whole length, and the map is in it", good);
	CloseHandle(file);
}

/* Tests the length of a copy on a disk that does not write empty room out. It opens the file that copy_on_a_stick left
   short: the game sees the whole length, and SetEndOfFile gives it to the disk. A Windows disk with too little room for
   all copies is not given it. A copy that is shorter than its own map keeps its real length. Deletes the file at the end. */
static void copy_on_any_other_disk()
{
	g_longest_length = 0;
	HANDLE file = open_unbuffered(g_copy);
	bool good = GetFileSize(file, NULL) == WHOLE && !g_longest_length;
	TEST_CHECK("GetFileSize", "a short copy on any other disk, where a folder was moved to: the whole length too", good);
	good = set_file_length(file, WHOLE) && GetFileSize(file, NULL) == WHOLE && g_longest_length == WHOLE;
	TEST_CHECK("SetEndOfFile", "a map's copy on any other disk: it gets the whole length", good);
#ifndef __ELF__
	good = set_file_length(file, HEADER + MAP);
	g_little_room = true;
	g_longest_length = 0;
	good = good && set_file_length(file, WHOLE) && GetFileSize(file, NULL) == WHOLE && !g_longest_length;
	g_little_room = false;
	TEST_CHECK("SetEndOfFile", "a Windows disk with too little room for all copies: it is not given the length", good);
#endif
	set_file_length(file, HEADER);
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
	const bool good = set_file_length(file, WHOLE / 16) && GetFileSize(file, NULL) == WHOLE / 16 && g_longest_length == WHOLE / 16;
	TEST_CHECK("SetEndOfFile", "any other file on a disk that writes empty room out has its length on it", good);
	CloseHandle(file);
	DeleteFileA("z:\\test\\other.bin");
	g_fills_room = false;
}

/* ---- the way to the disk ---- */

/* a map's copy: opened unbuffered and flushed at its end. The test writes
   1 MB at a time. The game writes up to 256 KB at a time by default.
   On the console the bytes are on the disk as they are written;
   here a thread of the runtime's flushes them 4 MB and more at a time
   beside the game's, which reads the textures and sounds too. The write
   that begins a flush waits for its end where the disk is quick about it.
   On a slow disk a write waits a moment once 16 MB more are behind, and
   for the flush only at 32. A file opened the usual way is flushed when
   the game asks, and not before */

/* Unbuffered map copies on three kinds of disk and an ordinary buffered file. */
enum copy_case { QUICK, BUFFERED_FILE, SLOW, STOPPED, COPY_CASES };
enum { FLUSH_START_MB = 4, MAX_PENDING_MB = 32 };
/* A held flush covers the first batch. One more megabyte after this makes the writer wait. */
enum { BEFORE_WAIT_MB = FLUSH_START_MB + MAX_PENDING_MB - 1 };
enum { WRITE_WAIT_THRESHOLD_MS = 500 };

struct copy_run
{
	int background_flushes, game_thread_flushes; /* during the writes */
	int final_flushes, unflushed_mb; /* calls by the game at the end and data still pending afterwards */
	DWORD longest;                /* longest write in milliseconds */
	bool wrote;
};
static int g_begun_by_a_write, g_done_with_it; /* flushes on the quick disk; those that were done when the write returned */
static unsigned char g_piece[1 << 20];

static HANDLE open_copy(DWORD way)
{
	return test_open("z:\\test\\copy.bin", GENERIC_READ | GENERIC_WRITE, OPEN_ALWAYS, way);
}

static bool write_copy(HANDLE file, DWORD size)
{
	DWORD count;
	return WriteFile(file, g_piece, size, &count, NULL) && count == size;
}

/* Write just enough of the copy to request a background flush. */
static void start_flush(HANDLE file)
{
	for (int i = 0; i < FLUSH_START_MB; i++)
		write_copy(file, sizeof(g_piece));
}

/* Writes a copy a megabyte at a time to the kind of disk or file that WHICH names, then flushes it as the game does at its
   end. Puts the counts of flushes and the longest write into RUN. On the slow disk a flush takes 600 ms, so a write that
   waits for a whole one is over WRITE_WAIT_THRESHOLD_MS. */
static void fill_copy(HANDLE file, copy_case which, copy_run *run)
{
	/* (the held disk: up to the last write that may go on without it) */
	const int pieces = which == STOPPED ? BEFORE_WAIT_MB : 30;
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
	run->game_thread_flushes = g_flushes_here;
	run->background_flushes = g_flushes - run->game_thread_flushes;
	g_flush_held = g_clock_set_back = false;
	FlushFileBuffers(file);
	run->final_flushes = g_flushes_here - run->game_thread_flushes;
	run->unflushed_mb = g_written - g_on_disk;
	g_flush_ms = -1;
}

/* a flush that fails on the way, on the other thread: one of the next writes tells it */
static void failed_flush_on_the_way(HANDLE file)
{
	g_fail_flush = true;
	start_flush(file);
	bool failed = false;
	for (int i = 0; i < 12000 && !failed; i++)
	{
		Sleep(5);
		failed = !write_copy(file, HEADER);
	}
	g_fail_flush = false;
	FlushFileBuffers(file);
	write_copy(file, HEADER);
	TEST_CHECK("WriteFile", "an unbuffered file: a flush on the way that fails makes a later write fail", failed);
}

/* Checks that a failed flush on an unbuffered file makes the next write
   fail once. A buffered file accepts both writes. The game ignores the
   flush result and then writes the header that marks the copy complete. */
static void failed_flush_before_the_header(HANDLE file, copy_case which)
{
	g_fail_flush = true;
	FlushFileBuffers(file);
	g_fail_flush = false;
	const bool first = write_copy(file, HEADER), second = write_copy(file, HEADER);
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
		for (int again = 0; again < 4 && slow_disk && run.wrote && run.longest >= WRITE_WAIT_THRESHOLD_MS; again++)
			fill_copy(file, which, &run);
		wrote = wrote && run.wrote;
		if (which == QUICK)
			failed_flush_on_the_way(file);
		if (which == QUICK || which == BUFFERED_FILE)
			failed_flush_before_the_header(file, which);
		CloseHandle(file);
		TEST_CHECK("DeleteFileA", "the file of a copy, closed right after its last flush", DeleteFileA("z:\\test\\copy.bin"));
	}
	const copy_run &quick = runs[QUICK], &buffered = runs[BUFFERED_FILE], &slow = runs[SLOW], &stopped = runs[STOPPED];
	printf("     30 MB: %d flushes beside the game on a quick disk, %d on a slow one; the longest write %lu, %lu and %lu ms on one that is held up\n",
		quick.background_flushes, slow.background_flushes, quick.longest, slow.longest, stopped.longest);
	TEST_CHECK("WriteFile", "30 MB into an unbuffered file: flushed on the way, and never by the thread that writes",
		wrote && quick.background_flushes >= 5 && slow.background_flushes >= 1 && stopped.background_flushes == 1 &&
			!quick.game_thread_flushes && !slow.game_thread_flushes && !stopped.game_thread_flushes);
	/* (more than half: a busy PC may make a quick flush a slow one) */
	TEST_CHECK("WriteFile", "a quick disk: the write that begins a flush returns when that is done", g_begun_by_a_write >= 5 && 2 * g_done_with_it > g_begun_by_a_write);
	TEST_CHECK("WriteFile", "no write waits for a slow disk's flush, also when the calendar's clock is set back, nor for one that never ends",
		slow.longest < WRITE_WAIT_THRESHOLD_MS && stopped.longest < WRITE_WAIT_THRESHOLD_MS);
	TEST_CHECK("FlushFileBuffers", "no writes remain pending after the game flushes",
		quick.final_flushes == 1 && slow.final_flushes == 1 && stopped.final_flushes == 1 &&
			!quick.unflushed_mb && !slow.unflushed_mb && !stopped.unflushed_mb);
	TEST_CHECK("WriteFile", "30 MB into any other file: flushed when the game asks alone",
		buffered.background_flushes + buffered.game_thread_flushes == 0 && buffered.final_flushes == 1);
}

/* 31 MB ahead of a disk that is held up: the next write waits for it */
static void copy_ahead_of_its_disk()
{
	HANDLE file = open_copy(FILE_FLAG_NO_BUFFERING);
	bool wrote = true;
	g_flush_ms = 0;
	g_flush_held = true;
	for (int i = 0; i < BEFORE_WAIT_MB; i++)
		wrote = write_copy(file, sizeof(g_piece)) && wrote;
	const DWORD begun = GetTickCount();
	HANDLE disk = CreateThread(NULL, 0, disk_goes_on, NULL, 0, NULL);
	wrote = write_copy(file, sizeof(g_piece)) && wrote;
	TEST_CHECK("WriteFile", "32 MB ahead of a disk that is held up: the next write waits until it goes on", wrote && !g_flush_held && GetTickCount() - begun >= 250);
	WaitForSingleObject(disk, INFINITE);
	CloseHandle(disk);
	FlushFileBuffers(file); /* and none of this file's runs on into the next check */
	g_flush_ms = -1;
	CloseHandle(file);
	DeleteFileA("z:\\test\\copy.bin");
}

/* Check how the game learns of a failed background flush when it calls
   FlushFileBuffers while that flush is still running. If a map write
   fails first, the later flush failure costs no further writes. Both
   header writes succeed. Otherwise only the first header write fails. */
static void flush_beside_a_failing_one(bool write_fails)
{
	HANDLE file = open_copy(FILE_FLAG_NO_BUFFERING);
	g_flushes = 0;
	g_flush_ms = 0;
	g_flush_held = g_held_fails = true;
	start_flush(file);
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
	const bool header = write_copy(file, HEADER), again = write_copy(file, HEADER);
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
	start_flush((HANDLE)file);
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

/* Returns true if kind gets the most recorded wait time on any attempt.
   Sets *whole if that attempt was also counted as described in waited_for.
   Try up to ten times because a busy PC can delay either thread. A wait
   that is really counted twice or in part fails every time.
   Finish any earlier flush before each attempt so the next write
   can start a flush of its own to wait for. */
static bool waited_for_kind(DWORD (WINAPI *work)(void *), HANDLE file, int kind, bool *whole)
{
	bool right_kind = false;
	for (int i = 0; i < 10; i++)
	{
		if (file)
			FlushFileBuffers(file);
		if (waited_for(work, file, whole) != kind)
			continue;
		right_kind = true;
		if (*whole)
			return true;
	}
	*whole = false;
	return right_kind;
}

static void game_waits()
{
	bool whole[4];
	port_game_waits before, after;
	HANDLE checkpoint = test_open("n:\\savegame1.bin", GENERIC_READ | GENERIC_WRITE, OPEN_ALWAYS);
	HANDLE copy = open_unbuffered("z:\\cache001.map");
	write_copy(checkpoint, sizeof(g_piece));
	port_host_game_waits(&before);
	TEST_CHECK("SwitchToThread", "a wait for the checkpoint is counted as one", waited_for_kind(read_for_a_while, checkpoint, PORT_WORK_CHECKPOINT, &whole[0]));
	g_flush_ms = 100;
	TEST_CHECK("SwitchToThread", "waiting for a map copy to reach disk", waited_for_kind(write_a_copy_that_flushes, copy, PORT_WORK_COPY, &whole[1]));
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
	/* Two calls with work between them are no wait. The work here is four sleeps of 20 ms, 80000000 ns together. */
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
enum { FLUSH_WAIT_LIMIT_MS = 150 };
enum { TEST_FLUSH_MS = 60, MIN_WAITED_MS = TEST_FLUSH_MS - 5, NEAR_LIMIT_FLUSH_MS = FLUSH_WAIT_LIMIT_MS - 10 };

/* Checks that a map write stops waiting for its background flush when
   the game waits for the file thread. The game's final flush still waits
   for that flush to finish. The next write waits normally again. */
static void copy_gives_way_to_the_game()
{
	HANDLE copy = open_unbuffered("z:\\cache001.map");
	bool whole;
	DWORD alone;
	/* nobody waits: the write that begins the flush stays for it */
	g_flushes_done = g_flushes = 0;
	g_flush_ms = TEST_FLUSH_MS;
	DWORD begun = GetTickCount();
	write_a_copy_that_flushes(copy);
	alone = GetTickCount() - begun;
	/* Check that the write returns while its flush is still running and
	   before the normal wait limit. The game is waiting for the file
	   thread. The flush takes just under that limit. Retry because a busy
	   PC can delay the write past the limit. */
	bool went_on = false;
	for (int i = 0; i < 60 && !went_on; i++)
	{
		FlushFileBuffers(copy);
		g_flushes_done = g_flushes = 0;
		g_flush_ms = NEAR_LIMIT_FLUSH_MS;
		waited_for(write_a_copy_that_flushes, copy, &whole);
		went_on = g_flush_left && g_write_ms < FLUSH_WAIT_LIMIT_MS;
	}
	printf("     a write that begins a flush of %d ms: %lu ms; one of %d ms with the game waiting: %lu ms\n",
		TEST_FLUSH_MS, alone, NEAR_LIMIT_FLUSH_MS, g_write_ms);
	TEST_CHECK("WriteFile", "the write that begins a flush waits for it while the game does not wait", alone >= MIN_WAITED_MS);
	TEST_CHECK("WriteFile", "and goes on without it when the game stands and waits", went_on);
	/* the flush runs to its end, and the game's own waits for all of it */
	FlushFileBuffers(copy);
	TEST_CHECK("FlushFileBuffers", "the flush that was left goes to its end, and the last one waits for it", g_flushes_done == g_flushes && g_flushes == 2);
	/* no slow disk for that: the next write waits again */
	g_flush_ms = TEST_FLUSH_MS;
	begun = GetTickCount();
	write_a_copy_that_flushes(copy);
	TEST_CHECK("WriteFile", "after a flush left for the game the next one is waited for", GetTickCount() - begun >= MIN_WAITED_MS);
	g_flush_ms = -1;
	FlushFileBuffers(copy);
	CloseHandle(copy);
	DeleteFileA("z:\\cache001.map");
}

int main()
{
	test_own_root();
	CreateDirectoryA("z:\\test", NULL);
	copies_on_each_disk();
	copy_ahead_of_its_disk();
	game_waits();
	copy_gives_way_to_the_game();
	flush_beside_a_failing_one(false);
	flush_beside_a_failing_one(true);
	copy_lengths();
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
