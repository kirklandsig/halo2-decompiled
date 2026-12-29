/* port/runtime/host_edges_test.cpp: tests of the runtime's edges (files.c,
   file_search.c, handles.c, clock_threads.c, times.c, paths.c, errors.c,
   memory.c): a handle
   closed while another thread is in a call on it, a stale one, reads and
   writes at and past a file's end, waits with no time and with a little, a
   thread that ends while others wait for it, the odd forms of a path, and
   memory in sizes about a page; on ARM also what the program says of a
   division by zero (arm_faults.c). It goes through the game's declarations.
   Start at main for the list of tests in the order they run.

   On Linux a named pipe in the game's folder keeps a call under way.
   A read waits for more bytes and a write waits for room. The tests
   poll the pipe before closing the handle. If polling fails or times
   out, they proceed without knowing whether the call is waiting. */

#include "test.h"
#include "test_root.h"

#ifdef __ELF__
extern "C" int __cdecl mkfifo(const char *path, unsigned int mode);
extern "C" int __cdecl open(const char *path, int flags, ...);
extern "C" int __cdecl close(int descriptor);
extern "C" int __cdecl read(int descriptor, void *buffer, unsigned int size);
extern "C" int __cdecl write(int descriptor, const void *buffer, unsigned int size);
extern "C" int __cdecl ioctl(int descriptor, unsigned long request, ...);
extern "C" int __cdecl fcntl(int descriptor, int command, ...);
extern "C" int __cdecl stat64(const char *path, void *status);
enum { HOST_READ_WRITE = 2, HOST_NONBLOCK = 04000, HOST_BYTES_WAITING = 0x541b /* FIONREAD */,
	HOST_PIPE_SIZE = 1032 /* F_GETPIPE_SZ: 64 KB, or less where many pipes are open */,
	PAST_THE_PIPE = 0x18000 /* more than any of them */ };
#endif

#define INVALID_ATTRIBUTES 0xFFFFFFFF /* GetFileAttributesA failed */

static char g_root[512];

/* the host path of a name under the test's root, good until the next call */
static const char *host(const char *relative)
{
	static char path[1024];
	test_copy(path, g_root);
	test_copy(path + test_length(path), "/");
	test_copy(path + test_length(path), relative);
	return path;
}

static HANDLE start(unsigned long(__stdcall *routine)(void *), void *parameter)
{
	return CreateThread(NULL, 0x4000, routine, parameter, 0, NULL);
}

/* Wait up to timeout_ms for each worker and close its handle even on timeout. */
static void wait_and_close_threads(const HANDLE *threads, int count, DWORD timeout_ms)
{
	for (int i = 0; i < count; i++)
	{
		WaitForSingleObject(threads[i], timeout_ms);
		CloseHandle(threads[i]);
	}
}

enum { WAIT_LIMIT_MS = 20000 };

/* Poll once a millisecond until the flag is set or time runs out.
   Return true if the flag is set on the final check. */
static bool wait_for_flag(volatile long *flag, long milliseconds)
{
	DWORD begin = GetTickCount();
	while (!*flag && GetTickCount() - begin < (DWORD)milliseconds)
		Sleep(1);
	return *flag != 0;
}

/* long enough, on a busy machine, for a thread that has said it is about
   to wait to be waiting (used where nothing shows the wait itself) */
enum { SETTLE = 300 };

static char g_bytes[0x40000];
static char g_back[0x40000];

/* ---- a file closed while a call on it is under way ---- */

#ifdef __ELF__
struct pipe_call
{
	HANDLE file;
	bool writing;
	DWORD size;
	DWORD count;
	BOOL result;
	volatile long done;
};

/* Open the pipe for a read or write that must finish even if the handle closes. */
static pipe_call make_pipe_call(bool writing, DWORD size)
{
	pipe_call call = {};
	call.file = test_open("z:\\flight\\pipe", GENERIC_READ | GENERIC_WRITE, OPEN_EXISTING);
	call.writing = writing;
	call.size = size;
	return call;
}

static unsigned long __stdcall pipe_thread(void *parameter)
{
	pipe_call *call = (pipe_call *)parameter;
	if (call->writing)
		call->result = WriteFile(call->file, g_bytes, call->size, &call->count, NULL);
	else
		call->result = ReadFile(call->file, g_back, call->size, &call->count, NULL);
	call->done = 1;
	return 0;
}

/* whether the pipe holds the wanted number of bytes before time is up */
static bool pipe_holds(int descriptor, int wanted)
{
	enum { PIPE_POLL_ATTEMPTS = 20000 };
	int waiting = -1;
	for (long i = 0; i < PIPE_POLL_ATTEMPTS && waiting != wanted; i++)
	{
		if (i)
			Sleep(1);
		if (ioctl(descriptor, HOST_BYTES_WAITING, &waiting) != 0)
			return false;
	}
	return waiting == wanted;
}

/* Checks that a read under way when its file is closed still ends with its
   own file's bytes. The read has half of its bytes when the file is closed
   and another file is opened. The other file's position must not move. */
static void a_read_in_flight(int descriptor)
{
	HANDLE other, thread;
	DWORD count;

	test_fill(g_back, 0, 64);
	pipe_call call = make_pipe_call(false, 8);
	write(descriptor, "abcd", 4);
	thread = start(pipe_thread, &call);
	pipe_holds(descriptor, 0); /* the call has the first four and waits for more */
	TEST_CHECK("CloseHandle", "closes a file a read is under way on", CloseHandle(call.file) != 0);
	TEST_CHECK("ReadFile", "a new call on the closed file fails at once", !ReadFile(call.file, g_bytes, 1, &count, NULL) && count == 0);
	other = test_open("z:\\flight\\other.bin", GENERIC_READ | GENERIC_WRITE, CREATE_ALWAYS);
	WriteFile(other, "XXXXXXXX", 8, &count, NULL);
	SetFilePointer(other, 0, NULL, FILE_BEGIN);
	write(descriptor, "ef", 2);
	pipe_holds(descriptor, 0); /* taken: the call goes on to the last two */
	Sleep(SETTLE);
	write(descriptor, "gh", 2);
	wait_for_flag(&call.done, WAIT_LIMIT_MS);
	bool same = call.done && call.result && call.count == 8;
	for (long i = 0; i < 8; i++)
		same = same && g_back[i] == "abcdefgh"[i];
	TEST_CHECK("ReadFile", "a read under way when its file is closed ends with its own file's bytes", same);
	TEST_CHECK("ReadFile", "and leaves the position of a file opened meanwhile alone", SetFilePointer(other, 0, NULL, FROM_CURRENT_POSITION) == 0);
	CloseHandle(other);
	wait_and_close_threads(&thread, 1, WAIT_LIMIT_MS);
}

/* a write that has filled the pipe when the file is closed and another file is opened: the rest must not go to that
   file */
static void a_write_in_flight(int descriptor)
{
	HANDLE other, thread;

	pipe_call call = make_pipe_call(true, PAST_THE_PIPE);
	thread = start(pipe_thread, &call);
	pipe_holds(descriptor, fcntl(descriptor, HOST_PIPE_SIZE)); /* the pipe is full: the call waits for room */
	CloseHandle(call.file);
	other = test_open("z:\\flight\\other.bin", GENERIC_READ | GENERIC_WRITE, CREATE_ALWAYS);
	long got = 0;
	DWORD begin = GetTickCount();
	while (got < PAST_THE_PIPE && GetTickCount() - begin < WAIT_LIMIT_MS)
	{
		int n = read(descriptor, g_back + got, PAST_THE_PIPE - got);
		if (n > 0)
			got += n;
		else if (call.done)
			break;
		else
			Sleep(1);
	}
	wait_for_flag(&call.done, WAIT_LIMIT_MS);
	bool same = call.done && call.result && call.count == PAST_THE_PIPE && got == PAST_THE_PIPE;
	for (long i = 0; i < got; i++)
		same = same && g_back[i] == g_bytes[i];
	TEST_CHECK("WriteFile", "a write under way when its file is closed goes to its own file whole", same);
	TEST_CHECK("WriteFile", "and writes nothing into a file opened meanwhile", GetFileSize(other, NULL) == 0);
	CloseHandle(other);
	wait_and_close_threads(&thread, 1, WAIT_LIMIT_MS);
}

static void closed_in_flight()
{
	CreateDirectoryA("z:\\flight", NULL);
	mkfifo(host("z/flight/pipe"), 0600);
	const int descriptor = open(host("z/flight/pipe"), HOST_READ_WRITE | HOST_NONBLOCK);
	a_read_in_flight(descriptor);
	a_write_in_flight(descriptor);
	close(descriptor);
	DeleteFileA("z:\\flight\\pipe");
	DeleteFileA("z:\\flight\\other.bin");
}
#endif

/* ---- stale handles, and one handle closed by two threads ---- */

enum { CLOSE_ROUNDS = 2000 };
static HANDLE g_shared_handle;
static HANDLE g_round_done; /* counts the attempts to close the handle in a round */
static volatile long g_go;
static volatile long g_closed[2];

static unsigned long __stdcall closing_thread(void *parameter)
{
	long self = (long)parameter;
	for (long round = 1; round <= CLOSE_ROUNDS; round++)
	{
		while (g_go < round)
			SwitchToThread();
		if (CloseHandle(g_shared_handle))
			g_closed[self] = g_closed[self] + 1;
		ReleaseSemaphore(g_round_done, 1, NULL);
	}
	return 0;
}

static void stale_handles()
{
	DWORD count;
	HANDLE first = test_open("z:\\first.bin", GENERIC_WRITE, CREATE_ALWAYS);
	CloseHandle(first);
	HANDLE second = test_open("z:\\second.bin", GENERIC_WRITE, CREATE_ALWAYS);
	TEST_CHECK("CloseHandle", "a second close of a closed file fails, a new file open since", !CloseHandle(first));
	TEST_CHECK("CloseHandle", "and leaves the new file open", WriteFile(second, g_bytes, 4, &count, NULL) && count == 4);
	CloseHandle(second);

	/* the table's 4096 places, all used and freed more than once */
	bool all = true;
	for (long i = 0; i < 10000; i++)
	{
		HANDLE handle = CreateSemaphoreA(NULL, 0, 1, NULL);
		all = all && handle != NULL && handle != INVALID_HANDLE_VALUE && CloseHandle(handle);
	}
	TEST_CHECK("CreateSemaphoreA", "10000 handles one after another, each closed", all);
	{
		static HANDLE held[4200];
		long made = 0;
		while (made < 4200 && (held[made] = CreateSemaphoreA(NULL, 0, 1, NULL)) != NULL)
			made++;
		bool refused = made < 4200 && GetLastError() != 0;
		bool apart = true;
		for (long i = 1; i < made; i++)
			apart = apart && held[i] != held[i - 1] && held[i] != held[0];
		TEST_CHECK("CreateSemaphoreA", "a full table refuses the next, and gives no handle twice", refused && made > 4000 && apart);
		bool freed = made > 0 && CloseHandle(held[made / 2]);
		HANDLE again = CreateSemaphoreA(NULL, 0, 1, NULL);
		TEST_CHECK("CloseHandle", "frees a place in a full table", freed && again == held[made / 2]);
		for (long i = 0; i < made; i++)
			CloseHandle(held[i]);
	}

	g_round_done = CreateSemaphoreA(NULL, 0, 2, NULL);
	const HANDLE closers[] = {start(closing_thread, (void *)0), start(closing_thread, (void *)1)};
	bool one_each_round = true;
	for (long round = 1; round <= CLOSE_ROUNDS; round++)
	{
		g_shared_handle = CreateMutexA(NULL, FALSE, NULL);
		g_go = round;
		WaitForSingleObject(g_round_done, INFINITE);
		WaitForSingleObject(g_round_done, INFINITE);
		one_each_round = one_each_round && g_closed[0] + g_closed[1] == round;
	}
	wait_and_close_threads(closers, 2, INFINITE);
	TEST_CHECK("CloseHandle", "of two threads that close one handle, one succeeds in each round", one_each_round);
	CloseHandle(g_round_done);
}

/* ---- an object closed while another thread waits on it ---- */

struct wait_call
{
	HANDLE object;
	DWORD milliseconds;
	DWORD waited;
	DWORD error;
	volatile long started;
	volatile long done;
};

static unsigned long __stdcall waiting_thread(void *parameter)
{
	wait_call *call = (wait_call *)parameter;
	DWORD begin = GetTickCount();
	SetLastError(0);
	call->started = 1;
	WaitForSingleObject(call->object, call->milliseconds);
	call->error = GetLastError();
	call->waited = GetTickCount() - begin;
	call->done = 1;
	return 0;
}

static HANDLE start_wait(wait_call *call, HANDLE object, DWORD milliseconds)
{
	call->object = object;
	call->milliseconds = milliseconds;
	call->waited = 0;
	call->error = 0;
	call->started = call->done = 0;
	HANDLE thread = start(waiting_thread, call);
	wait_for_flag(&call->started, WAIT_LIMIT_MS);
	Sleep(SETTLE);
	return thread;
}

static volatile long g_release;

static unsigned long __stdcall held_thread(void *parameter)
{
	(void)parameter;
	wait_for_flag(&g_release, WAIT_LIMIT_MS);
	return 0;
}

/* closes the object under a wait of two seconds; whether the close
   succeeded and the wait ran to its end, with no error */
static bool closed_under_wait(HANDLE object, DWORD *close_time)
{
	wait_call call;
	HANDLE waiter = start_wait(&call, object, 2000);
	DWORD begin = GetTickCount();
	bool closed = CloseHandle(object) != 0;
	*close_time = GetTickCount() - begin;
	bool ended = wait_for_flag(&call.done, WAIT_LIMIT_MS);
	wait_and_close_threads(&waiter, 1, WAIT_LIMIT_MS);
	return closed && ended && call.waited >= 1990 && call.error == 0;
}

static void closed_under_waits()
{
	DWORD close_time = 0;
	bool kept = closed_under_wait(CreateSemaphoreA(NULL, 0, 10, NULL), &close_time);
	TEST_CHECK("CloseHandle", "a semaphore another thread waits on closes at once", close_time < 1000);
	TEST_CHECK("WaitForSingleObject", "a wait on a semaphore closed meanwhile runs to its time", kept);

	/* (a mutex the main thread owns, so the other thread waits) */
	HANDLE mutex = CreateMutexA(NULL, TRUE, NULL);
	kept = closed_under_wait(mutex, &close_time);
	TEST_CHECK("CloseHandle", "a mutex another thread waits on closes at once", close_time < 1000);
	TEST_CHECK("WaitForSingleObject", "a wait on a mutex closed meanwhile runs to its time", kept);

	/* a thread's handle closed under a wait: the wait ends with the thread */
	wait_call call;
	g_release = 0;
	HANDLE thread = start(held_thread, NULL);
	HANDLE waiter = start_wait(&call, thread, INFINITE);
	DWORD begin = GetTickCount();
	bool closed = CloseHandle(thread) != 0;
	close_time = GetTickCount() - begin;
	bool waiting = !call.done;
	g_release = 1;
	bool ended = wait_for_flag(&call.done, WAIT_LIMIT_MS);
	TEST_CHECK("CloseHandle", "a running thread's handle another thread waits on closes at once", closed && close_time < 1000);
	TEST_CHECK("WaitForSingleObject", "a wait on a thread whose handle is closed meanwhile ends with the thread",
		waiting && ended && call.error == 0);
	wait_and_close_threads(&waiter, 1, WAIT_LIMIT_MS);
}

/* ---- waits ---- */

static HANDLE g_items;
enum { TAKERS = 4, TAKES_PER_THREAD = 5000, TOTAL_TAKES = TAKERS * TAKES_PER_THREAD };
static volatile long g_taken[TAKERS];

static unsigned long __stdcall taking_thread(void *parameter)
{
	long self = (long)parameter;
	for (long i = 0; i < TAKES_PER_THREAD; i++)
	{
		WaitForSingleObject(g_items, INFINITE);
		g_taken[self] = g_taken[self] + 1;
	}
	return 0;
}

static void waits_on_a_semaphore()
{
	/* no time at all: a try, and back at once */
	HANDLE semaphore = CreateSemaphoreA(NULL, 1, 5, NULL);
	LONG previous = -1;
	DWORD begin = GetTickCount();
	WaitForSingleObject(semaphore, 0);
	WaitForSingleObject(semaphore, 0);
	WaitForSingleObject(semaphore, 0);
	ReleaseSemaphore(semaphore, 1, &previous);
	TEST_CHECK("WaitForSingleObject", "with no time takes a count that is there, and no more", previous == 0);
	ReleaseSemaphore(semaphore, 1, &previous);
	TEST_CHECK("ReleaseSemaphore", "counts on from there", previous == 1);
	TEST_CHECK("WaitForSingleObject", "with no time comes back at once", GetTickCount() - begin < 1000);
	SetLastError(0);
	ReleaseSemaphore(semaphore, 4, &previous);
	TEST_CHECK("ReleaseSemaphore", "a release that would pass the maximum changes nothing", previous == 2 && GetLastError() != 0);
	ReleaseSemaphore(semaphore, 3, &previous);
	TEST_CHECK("ReleaseSemaphore", "one that reaches it does", previous == 2);
	SetLastError(0);
	ReleaseSemaphore(semaphore, 0, NULL);
	TEST_CHECK("ReleaseSemaphore", "a release of nothing is refused", GetLastError() != 0);
	CloseHandle(semaphore);

	/* a little time, to its end */
	semaphore = CreateSemaphoreA(NULL, 0, 5, NULL);
	begin = GetTickCount();
	WaitForSingleObject(semaphore, 120);
	DWORD waited = GetTickCount() - begin;
	TEST_CHECK("WaitForSingleObject", "a wait of 120 ms on an empty semaphore ends after them", waited >= 119 && waited < WAIT_LIMIT_MS);
	CloseHandle(semaphore);
}

/* Checks that the owner can take a mutex twice and that another thread
   waits until the second release. test_refused_releases in
   clock_threads_test.cpp checks that only the owner can release it. */
static void waits_on_a_mutex()
{
	HANDLE mutex = CreateMutexA(NULL, TRUE, NULL);
	WaitForSingleObject(mutex, INFINITE);
	wait_call call;
	HANDLE waiter = start_wait(&call, mutex, INFINITE);
	ReleaseMutex(mutex);
	Sleep(SETTLE);
	bool still = !call.done;
	ReleaseMutex(mutex);
	TEST_CHECK("ReleaseMutex", "a mutex taken twice is free after the second release", still && wait_for_flag(&call.done, WAIT_LIMIT_MS));
	wait_and_close_threads(&waiter, 1, INFINITE);
	CloseHandle(mutex);
}

/* no release is lost and none counts twice: four threads take 20000 */
static void many_releases()
{
	g_items = CreateSemaphoreA(NULL, 0, TOTAL_TAKES, NULL);
	HANDLE takers[TAKERS];
	for (long i = 0; i < TAKERS; i++)
		takers[i] = start(taking_thread, (void *)i);
	for (long i = 0; i < TOTAL_TAKES;)
	{
		long n = 1 + i % 7;
		if (n > TOTAL_TAKES - i)
			n = TOTAL_TAKES - i;
		ReleaseSemaphore(g_items, n, NULL);
		i += n;
		if (i % 64 < 7)
			SwitchToThread();
	}
	wait_and_close_threads(takers, TAKERS, INFINITE);
	LONG previous = -1;
	ReleaseSemaphore(g_items, 1, &previous);
	TEST_CHECK("ReleaseSemaphore", "wakes a waiting thread for each count (four threads, 20000 counts)",
		g_taken[0] + g_taken[1] + g_taken[2] + g_taken[3] == TOTAL_TAKES && previous == 0);
	CloseHandle(g_items);
}

/* Checks that a thread's end wakes every thread that waits on it, and that
   a wait that begins after the end returns. Also checks that a wait of 60 ms
   on a running thread ends after that time. Leaves g_release at 1. */
static void a_threads_end()
{
	g_release = 0;
	HANDLE thread = start(held_thread, NULL);
	DWORD begin = GetTickCount();
	WaitForSingleObject(thread, 0);
	WaitForSingleObject(thread, 60);
	DWORD waited = GetTickCount() - begin;
	TEST_CHECK("WaitForSingleObject", "a wait of 60 ms on a running thread ends after them", waited >= 59 && waited < WAIT_LIMIT_MS);
	static wait_call calls[3];
	HANDLE waiters[3];
	for (long i = 0; i < 3; i++)
		waiters[i] = start_wait(&calls[i], thread, INFINITE);
	bool all = !calls[0].done && !calls[1].done && !calls[2].done;
	g_release = 1;
	for (long i = 0; i < 3; i++)
	{
		all = wait_for_flag(&calls[i].done, WAIT_LIMIT_MS) && all;
		wait_and_close_threads(&waiters[i], 1, INFINITE);
	}
	TEST_CHECK("WaitForSingleObject", "a thread's end wakes every thread that waits on it", all);
	WaitForSingleObject(thread, INFINITE);
	WaitForSingleObject(thread, INFINITE);
	TEST_CHECK("WaitForSingleObject", "a wait on a thread that has ended returns, each time", true);
	CloseHandle(thread);
}

/* Checks that the handles of 200 threads can be closed while the threads run
   or end. g_release must be 1, as a_threads_end leaves it, so that each
   thread ends at once. Also checks that a wait on no handle returns with an
   error. */
static void threads_closed_at_once()
{
	bool all = true;
	for (long i = 0; i < 200; i++)
	{
		HANDLE one = start(held_thread, NULL);
		all = all && one != NULL && CloseHandle(one);
	}
	TEST_CHECK("CreateThread", "200 threads, each handle closed while its thread runs or as it ends", all);
	SetLastError(0);
	WaitForSingleObject(NULL, 0);
	TEST_CHECK("WaitForSingleObject", "on no handle returns, with the error set", GetLastError() != 0);
}

/* ---- positions, sizes and ends ---- */

static bool bytes_are(const char *bytes, long count, char value)
{
	for (long i = 0; i < count; i++)
		if (bytes[i] != value)
			return false;
	return true;
}

#ifdef __ELF__
#ifdef __arm__
#define ROOM_WORD 16
#else
#define ROOM_WORD 14
#endif
/* Returns the number of bytes allocated on disk for a new file after
   setting its length without writing to it. Returns -1 on failure. */
static long room_of_length(long length)
{
	enum { BYTES_PER_STAT_BLOCK = 512 };
	long status[32]; /* the host's struct: its count of 512-byte blocks at +0x38, on ARM at +0x40 */
	HANDLE file = test_open("z:\\length.bin", GENERIC_READ | GENERIC_WRITE, CREATE_ALWAYS);
	bool set = SetFilePointer(file, length, NULL, FILE_BEGIN) == (DWORD)length && SetEndOfFile(file) && GetFileSize(file, NULL) == (DWORD)length;
	long room = set && stat64(host("z/length.bin"), status) == 0 ? status[ROOM_WORD] * BYTES_PER_STAT_BLOCK : -1;
	CloseHandle(file);
	DeleteFileA("z:\\length.bin");
	return room;
}
#endif

static void pieces_of_a_file(HANDLE file)
{
	DWORD count = 77;
	TEST_CHECK("ReadFile", "an empty file: success with 0", ReadFile(file, g_back, 16, &count, NULL) && count == 0);
	TEST_CHECK("WriteFile", "no bytes: success with 0, the size kept", WriteFile(file, g_bytes, 0, &count, NULL) && count == 0 &&
		GetFileSize(file, NULL) == 0);
	/* pieces of odd sizes at odd places, over a page's and a block's end */
	bool whole = true;
	for (long at = 0; at < 0x3000;)
	{
		long size = 1 + (at * 7 + 13) % 1021;
		if (size > 0x3000 - at)
			size = 0x3000 - at;
		whole = whole && WriteFile(file, g_bytes + at, size, &count, NULL) && count == (DWORD)size;
		at += size;
	}
	for (long at = 1; at < 0x3000; at += 1371)
	{
		long size = 0x3000 - at < 4099 ? 0x3000 - at : 4099;
		whole = whole && SetFilePointer(file, at, NULL, FILE_BEGIN) == (DWORD)at && ReadFile(file, g_back, size, &count, NULL) &&
			count == (DWORD)size;
		for (long i = 0; i < size; i++)
			whole = whole && g_back[i] == g_bytes[at + i];
	}
	TEST_CHECK("ReadFile", "pieces of odd sizes at odd places, across pages", whole);
}

/* Checks reads and writes across and past the end of a file, how the
   file grows, and which seeks fail. FILE must contain the 0x3000 bytes
   that pieces_of_a_file writes. It is 0x9000 bytes long afterward. */
static void past_a_files_end(HANDLE file)
{
	DWORD count = 0;
	test_fill(g_back, 'k', 64);
	SetFilePointer(file, 0x3000 - 5, NULL, FILE_BEGIN);
	bool right = ReadFile(file, g_back, 32, &count, NULL) && count == 5 && bytes_are(g_back + 5, 27, 'k');
	TEST_CHECK("ReadFile", "across the end: the bytes there are, the buffer's rest as it was", right);
	right = SetFilePointer(file, 0x5000, NULL, FILE_BEGIN) == 0x5000 && ReadFile(file, g_back, 32, &count, NULL) && count == 0 &&
		GetFileSize(file, NULL) == 0x3000 && SetFilePointer(file, 0, NULL, FROM_CURRENT_POSITION) == 0x5000;
	TEST_CHECK("SetFilePointer", "past the end: a read there gives 0, the size and the position stay", right);
	right = WriteFile(file, g_bytes, 3, &count, NULL) && count == 3 && GetFileSize(file, NULL) == 0x5003 &&
		SetFilePointer(file, 0x3000, NULL, FILE_BEGIN) == 0x3000 && ReadFile(file, g_back, 0x2000, &count, NULL) &&
		count == 0x2000 && bytes_are(g_back, 0x2000, 0);
	TEST_CHECK("WriteFile", "past the end grows the file, with zeros between", right);
	right = SetFilePointer(file, 0x9000, NULL, FILE_BEGIN) == 0x9000 && SetEndOfFile(file) && GetFileSize(file, NULL) == 0x9000 &&
		SetFilePointer(file, 0x5003, NULL, FILE_BEGIN) == 0x5003 && ReadFile(file, g_back, 0x4000, &count, NULL) &&
		count == 0x9000 - 0x5003 && bytes_are(g_back, 0x9000 - 0x5003, 0);
	TEST_CHECK("SetEndOfFile", "grows a file with zeros (the game sizes its cache files so)", right);
#ifdef __ELF__
	/* the room on the disk, which Windows gives with the length */
	enum { CHECKPOINT = 0x40b000, SMALL_MAP_COPY = 0x5000000 };
	TEST_CHECK("SetEndOfFile", "a file for a level's checkpoints has its room on the disk before it is written",
		room_of_length(CHECKPOINT) >= CHECKPOINT);
	const long copy = room_of_length(SMALL_MAP_COPY);
	TEST_CHECK("SetEndOfFile", "a copy of a map takes its room as it is written", copy >= 0 && copy < 0x100000);
#endif
	SetLastError(0);
	right = SetFilePointer(file, 0, NULL, 9) == INVALID_SET_FILE_POINTER && GetLastError() != 0;
	TEST_CHECK("SetFilePointer", "a method it does not know fails, with an error", right);
	SetFilePointer(file, 100, NULL, FILE_BEGIN);
	LONG high = -1;
	right = SetFilePointer(file, -200, &high, FROM_CURRENT_POSITION) == INVALID_SET_FILE_POINTER && GetLastError() != 0 &&
		SetFilePointer(file, 0, NULL, FROM_CURRENT_POSITION) == 100;
	TEST_CHECK("SetFilePointer", "a move before the start fails and moves nothing", right);
}

/* Checks that reading a write-only file and writing a read-only file
   both fail, transfer zero bytes and set an error. Also checks that a
   read-only file keeps its size, a file handle cannot continue a search,
   and a closed handle cannot give the file size. The file edges.bin must have
   the 0x9000 bytes that past_a_files_end leaves. */
static void the_wrong_way()
{
	HANDLE file = test_open("z:\\edges.bin", GENERIC_WRITE, OPEN_EXISTING);
	SetLastError(0);
	DWORD count = 77;
	TEST_CHECK("ReadFile", "of a file open for writing alone fails with 0 and an error",
		!ReadFile(file, g_back, 4, &count, NULL) && count == 0 && GetLastError() != 0);
	CloseHandle(file);
	file = test_open("z:\\edges.bin", GENERIC_READ, OPEN_EXISTING);
	SetLastError(0);
	count = 77;
	TEST_CHECK("WriteFile", "to a file open for reading alone fails with 0 and an error",
		!WriteFile(file, g_bytes, 4, &count, NULL) && count == 0 && GetLastError() != 0);
	SetLastError(0);
	TEST_CHECK("SetEndOfFile", "of a file open for reading alone fails with an error, the size kept",
		!SetEndOfFile(file) && GetLastError() != 0 && GetFileSize(file, NULL) == 0x9000);
	SetLastError(0);
	TEST_CHECK("FindNextFileA", "on a file's handle fails", !FindNextFileA(file, (WIN32_FIND_DATA *)g_back) && GetLastError() != 0);
	CloseHandle(file);
	SetLastError(0);
	TEST_CHECK("GetFileSize", "on a closed handle fails with an error", GetFileSize(file, NULL) == INVALID_FILE_SIZE && GetLastError() != 0);
}

/* Checks that OPEN_ALWAYS preserves the file's size and TRUNCATE_EXISTING
   empties an existing file but cannot create one. The file edges.bin must
   still have the 0x9000 bytes that past_a_files_end leaves. */
static void opened_again()
{
	HANDLE file = test_open("z:\\edges.bin", GENERIC_READ | GENERIC_WRITE, OPEN_ALWAYS);
	TEST_CHECK("CreateFileA", "OPEN_ALWAYS keeps a file's bytes", GetFileSize(file, NULL) == 0x9000);
	CloseHandle(file);
	file = test_open("z:\\edges.bin", GENERIC_WRITE, TRUNCATE_EXISTING);
	TEST_CHECK("CreateFileA", "TRUNCATE_EXISTING empties it", file != INVALID_HANDLE_VALUE && GetFileSize(file, NULL) == 0);
	CloseHandle(file);
	DeleteFileA("z:\\edges.bin");
	TEST_CHECK("CreateFileA", "TRUNCATE_EXISTING makes no file",
		test_open("z:\\edges.bin", GENERIC_WRITE, TRUNCATE_EXISTING) == INVALID_HANDLE_VALUE && GetLastError() == ERROR_FILE_NOT_FOUND);
}

static void positions()
{
	HANDLE file = test_open("z:\\edges.bin", GENERIC_READ | GENERIC_WRITE, CREATE_ALWAYS);
	pieces_of_a_file(file);
	past_a_files_end(file);
	CloseHandle(file);
	the_wrong_way();
	opened_again();
}

/* ---- names ---- */

static char g_found_name[MAX_PATH]; /* the last name found in any search */

static long count_found(const char *pattern)
{
	WIN32_FIND_DATA found;
	long count = 0;
	HANDLE find = FindFirstFileA(pattern, &found);
	if (find == INVALID_HANDLE_VALUE)
		return 0;
	do
	{
		count++;
		test_copy(g_found_name, found.cFileName);
	} while (FindNextFileA(find, &found));
	CloseHandle(find);
	return count;
}

/* Create or truncate the file. Return true if both open and close succeed. */
static bool make_empty_file(const char *path)
{
	HANDLE file = test_open(path, GENERIC_WRITE, CREATE_ALWAYS);
	return file != INVALID_HANDLE_VALUE && CloseHandle(file);
}

#ifdef __ELF__
#define HOST_RLIMIT_NOFILE 7

/* Checks that the game hears of an error, and not that a file (a save, say)
   is not there, when the host can open nothing more. Such a host cannot list
   a folder either, so a name there in another case cannot be found. The exact
   name needs no list. The files Names\Inner\File.Bin and kept.bin must be
   on z: already. */
static void names_with_no_descriptor()
{
	host_limit limits[2] = {};
	const bool saved = getrlimit(HOST_RLIMIT_NOFILE, limits) == 0;
	const host_limit none[2] = {0, limits[1]};
	SetLastError(0);
	const bool limited = saved && setrlimit(HOST_RLIMIT_NOFILE, none) == 0;
	DWORD attributes = GetFileAttributesA("z:\\NAMES\\inner\\FILE.BIN"), error = GetLastError();
	DWORD exact = GetFileAttributesA("z:\\kept.bin");
	const bool restored = saved && setrlimit(HOST_RLIMIT_NOFILE, limits) == 0;
	TEST_CHECK("GetFileAttributesA", "a name in another case, the host unable to list its folder: an error, not \"not found\"",
		limited && restored && attributes == INVALID_ATTRIBUTES && error != 0 && error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND);
	TEST_CHECK("GetFileAttributesA", "the exact name needs no list", limited && restored && exact == FILE_ATTRIBUTE_NORMAL);
	TEST_CHECK("GetFileAttributesA", "and the other case is found again once the host can",
		GetFileAttributesA("z:\\NAMES\\inner\\FILE.BIN") == FILE_ATTRIBUTE_NORMAL);
}
#endif

/* Check that an empty path names nothing, even when the title's drive exists. */
static void check_empty_names()
{
	WIN32_FILE_ATTRIBUTE_DATA data;
	CreateDirectoryA("d:\\", NULL);
	SetLastError(0);
	TEST_CHECK("GetFileAttributesA", "an empty name is no file and no folder",
		GetFileAttributesA("") == INVALID_ATTRIBUTES && GetLastError() == ERROR_PATH_NOT_FOUND);
	TEST_CHECK("GetFileAttributesExA", "an empty name fails", !GetFileAttributesExA("", GetFileExInfoStandard, &data));
	SetLastError(0);
	TEST_CHECK("CreateFileA", "an empty name is a path not found",
		test_open("", GENERIC_READ, OPEN_EXISTING) == INVALID_HANDLE_VALUE && GetLastError() == ERROR_PATH_NOT_FOUND);
	TEST_CHECK("RemoveDirectoryA", "an empty name removes nothing",
		!RemoveDirectoryA("") && GetFileAttributesA("d:\\") != INVALID_ATTRIBUTES);
}

/* Check that names match regardless of case at every level. An exact
   match takes priority. The search finds three entries, including
   "." and ".." alongside File.Bin. */
static void check_name_case()
{
	CreateDirectoryA("z:\\Names", NULL);
	CreateDirectoryA("z:\\Names\\Inner", NULL);
	make_empty_file("z:\\nAMES\\iNNER\\File.Bin");
	TEST_CHECK("GetFileAttributesA", "names match without regard to case at every level",
		GetFileAttributesA("Z:\\NAMES\\INNER\\FILE.BIN") == FILE_ATTRIBUTE_NORMAL && count_found("z:\\names\\inner\\*.*") == 3);
}

/* Check trailing, repeated and mixed separators on the paths made by check_name_case. */
static void check_path_separators()
{
	TEST_CHECK("GetFileAttributesA", "separators at a folder's end, and two together",
		(GetFileAttributesA("z:\\Names\\") & FILE_ATTRIBUTE_DIRECTORY) && GetFileAttributesA("z:\\Names\\") != INVALID_ATTRIBUTES &&
		GetFileAttributesA("z:\\\\Names\\\\Inner\\\\File.Bin") == FILE_ATTRIBUTE_NORMAL);
	TEST_CHECK("GetFileAttributesA", "the host's separator in a console path",
		GetFileAttributesA("z:/Names\\Inner/File.Bin") == FILE_ATTRIBUTE_NORMAL);
	TEST_CHECK("FindFirstFileA", "a search with the host's separator after a console one", count_found("z:\\Names\\Inner/*.bin") == 1);
}

/* Check that "." and ".." work inside a drive and cannot escape its root. */
static void check_dot_components()
{
	TEST_CHECK("GetFileAttributesA", "\"..\" and \".\" inside a path",
		GetFileAttributesA("z:\\Names\\.\\Other\\..\\Inner\\File.Bin") == FILE_ATTRIBUTE_NORMAL);
	make_empty_file("z:\\Names\\..\\..\\..\\kept.bin");
	TEST_CHECK("CreateFileA", "\"..\" past the drive's root stays on the drive", GetFileAttributesA("z:\\kept.bin") == FILE_ATTRIBUTE_NORMAL);
#ifdef __ELF__
	names_with_no_descriptor();
#endif
	make_empty_file("z:\\..\\d\\out.bin");
	TEST_CHECK("CreateFileA", "\"..\" reaches no other drive's folder", GetFileAttributesA("d:\\out.bin") == INVALID_ATTRIBUTES);
}

/* Check literal brackets, single-character matches and stars in search patterns. */
static void check_search_patterns()
{
	make_empty_file("z:\\Names\\[a]b.bin");
	make_empty_file("z:\\Names\\ab.bin");
	TEST_CHECK("FindFirstFileA", "brackets in a pattern stand for themselves",
		count_found("z:\\Names\\[a]*.bin") == 1 && test_same(g_found_name, "[a]b.bin"));
	TEST_CHECK("FindFirstFileA", "one letter for each question mark", count_found("z:\\Names\\?b.bin") == 1 && count_found("z:\\Names\\?.bin") == 0);
	TEST_CHECK("FindFirstFileA", "stars that must go back over a name", count_found("z:\\Names\\*b*.b*n") == 2);
}

/* Check a long filename, an oversized component and a path too long to map. */
static void check_long_names()
{
	static char path[2048];
	test_copy(path, "z:\\Names\\");
	unsigned long at = test_length(path);
	test_fill(path + at, 'n', 200);
	path[at + 200] = 0;
	TEST_CHECK("CreateFileA", "a name of 200 letters",
		make_empty_file(path) && GetFileAttributesA(path) == FILE_ATTRIBUTE_NORMAL && DeleteFileA(path));
	test_fill(path + at, 'n', 300);
	path[at + 300] = 0;
	SetLastError(0);
	TEST_CHECK("CreateFileA", "a name no host folder can hold fails as a bad name",
		test_open(path, GENERIC_WRITE, CREATE_ALWAYS) == INVALID_HANDLE_VALUE && GetLastError() == ERROR_INVALID_NAME);
	for (unsigned long i = at; i < 1900; i++)
		path[i] = i % 100 ? 'n' : '\\';
	path[1900] = 0;
	SetLastError(0);
	TEST_CHECK("GetFileAttributesA", "a path too long to map fails as a bad name",
		GetFileAttributesA(path) == INVALID_ATTRIBUTES && GetLastError() == ERROR_INVALID_NAME);
}

/* Check that kept.bin cannot serve as a folder and that each delete call rejects the wrong type. */
static void check_file_and_folder_types()
{
	SetLastError(0);
	TEST_CHECK("CreateFileA", "a name below a file is a path not found",
		test_open("z:\\kept.bin\\x.bin", GENERIC_READ, OPEN_EXISTING) == INVALID_HANDLE_VALUE && GetLastError() == ERROR_PATH_NOT_FOUND);
	TEST_CHECK("DeleteFileA", "leaves a folder alone", !DeleteFileA("z:\\Names") && GetLastError() == ERROR_ACCESS_DENIED);
	TEST_CHECK("RemoveDirectoryA", "leaves a file alone",
		!RemoveDirectoryA("z:\\kept.bin") && GetFileAttributesA("z:\\kept.bin") != INVALID_ATTRIBUTES);
}

/* Run in order. The later checks use the Names folder and kept.bin made here. */
static void names()
{
	check_empty_names();
	check_name_case();
	check_path_separators();
	check_dot_components();
	check_search_patterns();
	check_long_names();
	check_file_and_folder_types();
}

/* ---- the clock, from several threads ---- */

static volatile long g_clock_faults;

/* Checks that the clock moves forward or stays still between readings.
   Unsigned subtraction gives a small difference even when the counter
   wraps to zero. A difference greater than half the counter's range
   minus one counts as a backward step. */
static unsigned long __stdcall clock_thread(void *parameter)
{
	(void)parameter;
	DWORD previous = GetTickCount();
	for (long i = 0; i < 200000; i++)
	{
		DWORD now = GetTickCount();
		if (now - previous > 0x7fffffff)
			g_clock_faults = g_clock_faults + 1;
		previous = now;
	}
	return 0;
}

static void clocks()
{
	HANDLE threads[4];
	for (long i = 0; i < 4; i++)
		threads[i] = start(clock_thread, NULL);
	wait_and_close_threads(threads, 4, INFINITE);
	TEST_CHECK("GetTickCount", "never moves back in any of four threads", g_clock_faults == 0);

	/* file times: the parts of a known time, and the local time
	   within a day of it */
	FILETIME time, local;
	SYSTEMTIME parts;
	/* 2004-11-09 00:00:00 UTC is 1099958400 seconds after 1970: from 1601,
	   in units of 100 ns, 0x01c4c5ef0e3dc000 */
	time.dwHighDateTime = 0x01c4c5ef;
	time.dwLowDateTime = 0x0e3dc000;
	bool right = FileTimeToSystemTime(&time, &parts) && parts.wYear == 2004 && parts.wMonth == 11 && parts.wDay == 9 &&
		parts.wHour == 0 && parts.wMinute == 0 && parts.wSecond == 0;
	TEST_CHECK("FileTimeToSystemTime", "the parts of a known time", right);
	/* A day is about 201 units of the high word. Adding 202 before the
	   unsigned comparison accepts differences from -202 through 201,
	   so local time can fall on either side of UTC. */
	TEST_CHECK("FileTimeToLocalFileTime", "within a day of the time itself", FileTimeToLocalFileTime(&time, &local) &&
		local.dwHighDateTime - time.dwHighDateTime + 202 < 404);
}

/* ---- memory: sizes about a page, parts of a block, four threads ---- */

static volatile long g_memory_faults;

/* Checks that each new block starts with zeros at both ends and keeps
   the marks this thread writes there until it checks them again.
   If another thread overwrites a mark before that check, the test
   detects the shared storage. */
static unsigned long __stdcall memory_thread(void *parameter)
{
	long self = (long)parameter;
	for (long round = 0; round < 300; round++)
	{
		long *blocks[4];
		for (long i = 0; i < 4; i++)
		{
			long words = 1024 * (i + 1);
			blocks[i] = (long *)VirtualAlloc(NULL, words * 4, MEM_COMMIT, PAGE_READWRITE);
			if (!blocks[i] || blocks[i][0] != 0 || blocks[i][words - 1] != 0)
			{
				g_memory_faults = g_memory_faults + 1;
				return 0;
			}
			blocks[i][0] = blocks[i][words - 1] = self * 1000 + i;
		}
		for (long i = 0; i < 4; i++)
			if (blocks[i][0] != self * 1000 + i || blocks[i][1024 * (i + 1) - 1] != self * 1000 + i ||
				!VirtualFree(blocks[i], 0, MEM_RELEASE))
				g_memory_faults = g_memory_faults + 1;
	}
	return 0;
}

static void memory()
{
	enum { ZERO_INITIALIZE = 0x40000000 };
	static const long sizes[] = {1, 0xfff, 0x1000, 0x1001, 0xffff, 0x10000, 0x10001};
	enum { SIZES = sizeof(sizes) / sizeof(sizes[0]) };
	char *blocks[SIZES];
	bool whole = true, apart = true;
	for (long i = 0; i < SIZES; i++)
	{
		blocks[i] = (char *)VirtualAlloc(NULL, sizes[i], MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);
		whole = whole && blocks[i] != NULL && ((DWORD)blocks[i] & 0xfff) == 0 && bytes_are(blocks[i], sizes[i], 0);
		if (blocks[i])
			test_fill(blocks[i], (int)i + 1, sizes[i]);
	}
	for (long i = 0; i < SIZES; i++)
		apart = apart && blocks[i] && bytes_are(blocks[i], sizes[i], (char)(i + 1));
	TEST_CHECK("VirtualAlloc", "sizes about a page and about 64 KB: whole, zero-filled, on a page", whole);
	TEST_CHECK("VirtualAlloc", "none lies in another", apart);

	char *block = blocks[SIZES - 1];
	SetLastError(0);
	bool refused = !VirtualFree(block + 0x1000, 0, MEM_RELEASE) && GetLastError() != 0 && !VirtualFree(block, 0x1000, MEM_RELEASE);
	TEST_CHECK("VirtualFree", "part of a block is refused, and the block stays", refused && bytes_are(block, 0x10001, SIZES));
	bool freed = true;
	for (long i = 0; i < SIZES; i++)
		freed = VirtualFree(blocks[i], 0, MEM_RELEASE) && freed;
	TEST_CHECK("VirtualFree", "frees each whole", freed && !VirtualFree(block, 0, MEM_RELEASE));
	SetLastError(0);
	refused = VirtualAlloc(NULL, 0, MEM_COMMIT, PAGE_READWRITE) == NULL && GetLastError() != 0;
	SetLastError(0);
	refused = refused && VirtualAlloc(NULL, 0xffffffff, MEM_COMMIT, PAGE_READWRITE) == NULL && GetLastError() != 0;
	SetLastError(0);
	refused = refused && VirtualAlloc(NULL, 0xf0000000, MEM_COMMIT, PAGE_READWRITE) == NULL && GetLastError() != 0;
	TEST_CHECK("VirtualAlloc", "no bytes, and more than there is: NULL, with an error", refused);

	whole = true;
	for (long size = 0; size < 70; size++)
	{
		char *small = (char *)XMemAllocDefault(size, ZERO_INITIALIZE);
		whole = whole && small && ((DWORD)small & 15) == 0 && bytes_are(small, size, 0);
		if (small)
			test_fill(small, 0xee, size);
		XMemFreeDefault(small, 0);
	}
	XMemFreeDefault(NULL, 0);
	TEST_CHECK("XMemAllocDefault", "each size from 0 to 69 on 16 bytes, zero-filled over freed blocks", whole);

	HANDLE threads[4];
	for (long i = 0; i < 4; i++)
		threads[i] = start(memory_thread, (void *)(i + 1));
	wait_and_close_threads(threads, 4, INFINITE);
	TEST_CHECK("VirtualAlloc", "four threads at once are given no address twice", g_memory_faults == 0);
}

/* ---- a division by zero on ARM ---- */

#if defined(__ELF__) && defined(__arm__)
extern "C" int __cdecl pipe(int *ends);
extern "C" int __cdecl dup2(int from, int to);
extern "C" int __cdecl fork(void);
extern "C" int __cdecl waitpid(int child, int *status, int options);
extern "C" void __cdecl _exit(int status);
extern "C" char *__cdecl strstr(const char *text, const char *part);
enum { HOST_SIGFPE = 8 };

/* a whole number divided by zero in a child process, and what that writes: a 32-bit program ends by the signal with a
   report, and a 64-bit one goes on with 0 for the answer */
static void a_division_by_zero()
{
	static char report[8192];
	unsigned int length = 0;
	int ends[2], status = -1, count;
	volatile int zero = 0;
	pipe(ends);
	int child = fork();
	if (!child)
	{
		dup2(ends[1], 2);
		_exit(5 / zero);
	}
	close(ends[1]);
	while (length < sizeof(report) - 1 && (count = read(ends[0], report + length, sizeof(report) - 1 - length)) > 0)
		length += (unsigned int)count;
	close(ends[0]);
	waitpid(child, &status, 0);
#ifndef PORT_ARM64_32
	TEST_CHECK("port_host_fault_stack", "a division by zero ends the program by its signal, and the report says what it was",
		(status & 0x7f) == HOST_SIGFPE && strstr(report, "port runtime: the game crashed: an arithmetic fault, mostly a whole "
		"number divided by zero, at 0x") == report);
#else
	TEST_CHECK("port_host_fault_stack", "a division by zero is no fault, and its answer is 0", status == 0 && !length);
#endif
}
#endif

int main()
{
	test_own_root();
	test_copy(g_root, getenv("HALO2_PORT_ROOT"));
	for (long i = 0; i < (long)sizeof(g_bytes); i++)
		g_bytes[i] = (char)(i * 31 + (i >> 8) + 1);
	CreateDirectoryA("z:\\", NULL);
	positions();
	names();
	stale_handles();
	waits_on_a_semaphore();
	waits_on_a_mutex();
	many_releases();
	a_threads_end();
	threads_closed_at_once();
	closed_under_waits();
#ifdef __ELF__
	closed_in_flight();
#endif
	clocks();
	memory();
#if defined(__ELF__) && defined(__arm__)
	a_division_by_zero();
#endif
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
