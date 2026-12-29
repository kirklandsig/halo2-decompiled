/* port/runtime/namesakes_test.cpp: the 46 calls the game makes whose names
   a Windows system library also exports (41 in kernel32.dll: files,
   folders, searches, handles, threads, mutexes, semaphores, waits, sleeps,
   the clocks, times, the last error, virtual memory; 5 in ws2_32.dll: the
   socket start-up and four socket calls). The same test runs on Linux and,
   built as a Windows program (port/runtime/test.py --windows --wine),
   under Wine, so it checks on both hosts that the game gets the port's
   own version of each.

   Start at main for the behavior tests. Its last test, test_owners,
   checks the addresses of the functions listed in g_calls.

   Each name gets two checks:
   - where the call lands: the address the game's declaration resolves to
     is inside the program's own image and is not an import stub (a jump
     through an import pointer, FF 25, which is what a Windows link makes
     for a name it takes from a system library, and a Linux link for one
     from a shared library);
   - what it does: the console's behaviour where Windows's namesake behaves
     otherwise: console paths land under HALO2_PORT_ROOT (Windows would
     open a real drive), CloseHandle closes a search (Windows's needs
     FindClose), the tick count starts at the first GetTickCount call and the
     counter runs at 1 GHz (Windows's count from the machine's start, at
     its own rate), the last error is the runtime's, the socket start-up
     is the offline port's (Windows's would start the network). The 5
     socket calls are those of port/online/online_offline.cpp.

   Each check prints "PASS <call> <what>" or "FAIL <call> <what> (line <number>)". */

#include "test.h"
#include "test_root.h"
#include "xtl_net.h"
#include "host_paths.h"

/* the game declares these itself (physlib_processor_clock.cpp, physlib_debug_writer.cpp) */
extern "C" int __stdcall QueryPerformanceCounter(__int64 *count);
extern "C" int __stdcall QueryPerformanceFrequency(__int64 *frequency);
extern "C" void __stdcall OutputDebugStringA(char const *text);

/* the host C library's own (the same names in glibc and msvcrt.dll) */
extern "C" void *__cdecl fopen(const char *path, const char *mode);
extern "C" unsigned int __cdecl fread(void *data, unsigned int size, unsigned int count, void *file);
extern "C" int __cdecl fclose(void *file);

/* the program's own image: its start and the end of its text on Linux, the whole image on Windows */
#ifdef __ELF__
extern "C" char __executable_start[];
extern "C" char etext[];
static const unsigned char *image_start() { return (const unsigned char *)__executable_start; }
static const unsigned char *image_end() { return (const unsigned char *)etext; }
#else
extern "C" char __ImageBase[];
static const unsigned char *image_start() { return (const unsigned char *)__ImageBase; }
/* Returns the address just past the Windows image.
   At offset 0x3c from the image base is the offset of the PE header.
   At offset 0x50 from that header is SizeOfImage, in bytes. */
static const unsigned char *image_end()
{
	const unsigned char *base = image_start();
	unsigned long header = *(const unsigned long *)(base + 0x3c);
	return base + *(const unsigned long *)(base + header + 0x50);
}
#endif

/* the call's address is the program's own code, not an import stub */
static void check_own(const char *name, const void *address)
{
	const unsigned char *code = (const unsigned char *)address;
	bool inside = code >= image_start() && code < image_end();
	bool stub = inside && code[0] == 0xFF && code[1] == 0x25;
	TEST_CHECK(name, "the game's call is the port's own code (in the program's image, not an import stub)", inside && !stub);
}

struct own_call
{
	const char *name;
	const void *address;
};

/* every name, through the game's declarations */
static const own_call g_calls[] = {
	{"CloseHandle", (const void *)&CloseHandle},
	{"CompareFileTime", (const void *)&CompareFileTime},
	{"CreateDirectoryA", (const void *)&CreateDirectoryA},
	{"CreateFileA", (const void *)&CreateFileA},
	{"CreateMutexA", (const void *)&CreateMutexA},
	{"CreateSemaphoreA", (const void *)&CreateSemaphoreA},
	{"CreateThread", (const void *)&CreateThread},
	{"DeleteFileA", (const void *)&DeleteFileA},
	{"FileTimeToLocalFileTime", (const void *)&FileTimeToLocalFileTime},
	{"FileTimeToSystemTime", (const void *)&FileTimeToSystemTime},
	{"FindFirstFileA", (const void *)&FindFirstFileA},
	{"FindNextFileA", (const void *)&FindNextFileA},
	{"FlushFileBuffers", (const void *)&FlushFileBuffers},
	{"GetCurrentThreadId", (const void *)&GetCurrentThreadId},
	{"GetDiskFreeSpaceExA", (const void *)&GetDiskFreeSpaceExA},
	{"GetFileAttributesA", (const void *)&GetFileAttributesA},
	{"GetFileAttributesExA", (const void *)&GetFileAttributesExA},
	{"GetFileSize", (const void *)&GetFileSize},
	{"GetLastError", (const void *)&GetLastError},
	{"GetLocalTime", (const void *)&GetLocalTime},
	{"GetSystemTimeAsFileTime", (const void *)&GetSystemTimeAsFileTime},
	{"GetTickCount", (const void *)&GetTickCount},
	{"GlobalMemoryStatus", (const void *)&GlobalMemoryStatus},
	{"OutputDebugStringA", (const void *)&OutputDebugStringA},
	{"QueryPerformanceCounter", (const void *)&QueryPerformanceCounter},
	{"QueryPerformanceFrequency", (const void *)&QueryPerformanceFrequency},
	{"ReadFile", (const void *)&ReadFile},
	{"ReleaseMutex", (const void *)&ReleaseMutex},
	{"ReleaseSemaphore", (const void *)&ReleaseSemaphore},
	{"RemoveDirectoryA", (const void *)&RemoveDirectoryA},
	{"SetEndOfFile", (const void *)&SetEndOfFile},
	{"SetFileAttributesA", (const void *)&SetFileAttributesA},
	{"SetFilePointer", (const void *)&SetFilePointer},
	{"SetLastError", (const void *)&SetLastError},
	{"SetThreadPriority", (const void *)&SetThreadPriority},
	{"Sleep", (const void *)&Sleep},
	{"SwitchToThread", (const void *)&SwitchToThread},
	{"VirtualAlloc", (const void *)&VirtualAlloc},
	{"VirtualFree", (const void *)&VirtualFree},
	{"WaitForSingleObject", (const void *)&WaitForSingleObject},
	{"WriteFile", (const void *)&WriteFile},
	{"WSACleanup", (const void *)&WSACleanup},
	{"WSAGetLastError", (const void *)&WSAGetLastError},
	{"WSAStartup", (const void *)&WSAStartup},
	{"closesocket", (const void *)&closesocket},
	{"ioctlsocket", (const void *)&ioctlsocket},
};

/* Returns true if the value has the form of a runtime handle.
   The value is 0x1000 + 4 * index for one of 4096 slots.
   This check does not tell whether the slot is in use.
   See docs/calls.md, "Handles". */
static bool runtime_handle(HANDLE handle)
{
	unsigned long value = (unsigned long)handle;
	return value >= 0x1000 && value < 0x1000 + 4 * 4096 && (value & 3) == 0;
}

static double seconds_between(__int64 a, __int64 b, __int64 frequency)
{
	return (double)(b - a) / (double)frequency;
}

/* ---- threads ---- */

static HANDLE g_mutex, g_semaphore;
static volatile long g_worker_step;
static volatile DWORD g_worker_id, g_worker_error;

static DWORD __stdcall worker(void *)
{
	g_worker_id = GetCurrentThreadId();
	/* the last error is per thread: this one starts clear */
	g_worker_error = GetLastError();
	SetLastError(77);
	/* waits for the mutex the main thread holds, then takes a count */
	WaitForSingleObject(g_mutex, INFINITE);
	g_worker_step = 1;
	ReleaseMutex(g_mutex);
	WaitForSingleObject(g_semaphore, INFINITE);
	g_worker_step = 2;
	return 0;
}

/* Checks the runtime's tick count, performance counter and sleep interval.
   The tick count starts at the first GetTickCount call (Windows's counts from the machine's start). */
static void test_clock()
{
	DWORD first_tick = GetTickCount();
	__int64 frequency = 0, before = 0, after = 0;
	QueryPerformanceFrequency(&frequency);
	TEST_CHECK("GetTickCount", "counts from the runtime's start (the first read is under 1 s)", first_tick < 1000);
	TEST_CHECK("QueryPerformanceFrequency", "the port's rate, 1,000,000,000 a second (Windows's is its own)",
		frequency == 1000000000);
	QueryPerformanceCounter(&before);
	Sleep(50); /* The check allows 5 ms of tolerance and accepts 45 ms or more. */
	QueryPerformanceCounter(&after);
	TEST_CHECK("Sleep", "waits at least the time asked", seconds_between(before, after, frequency) >= 0.045);
	TEST_CHECK("QueryPerformanceCounter", "runs forward at its rate", after > before && seconds_between(before, after, frequency) < 5);
	TEST_CHECK("GetTickCount", "moves with the clock", GetTickCount() - first_tick >= 40);
	SwitchToThread();
	TEST_CHECK("SwitchToThread", "returns", true);
	OutputDebugStringA("namesakes_test: OutputDebugStringA reaches the standard error\n");
	TEST_CHECK("OutputDebugStringA", "returns (the text goes to the standard error)", true);
}

static const DWORD MAIN_THREAD_ERROR = 1234;

static void test_last_error()
{
	SetLastError(MAIN_THREAD_ERROR);
	TEST_CHECK("SetLastError", "sets the runtime's last error", GetLastError() == MAIN_THREAD_ERROR);
	TEST_CHECK("GetLastError", "reads it back", GetLastError() == MAIN_THREAD_ERROR);
}

/* Checks threads, a mutex and a semaphore, whose handles are of the runtime's
   table. Run test_last_error first to set this thread's MAIN_THREAD_ERROR. */
static void test_threads()
{
	g_mutex = CreateMutexA(NULL, TRUE, NULL);
	g_semaphore = CreateSemaphoreA(NULL, 0, 4, NULL);
	TEST_CHECK("CreateMutexA", "a handle of the runtime's table, owned by the caller", runtime_handle(g_mutex));
	TEST_CHECK("CreateSemaphoreA", "a handle of the runtime's table", runtime_handle(g_semaphore));
	WaitForSingleObject(g_mutex, INFINITE); /* taken again by its owner */
	ReleaseMutex(g_mutex);
	HANDLE thread = CreateThread(NULL, 0x4000, worker, NULL, 0, NULL);
	TEST_CHECK("CreateThread", "a handle of the runtime's table", runtime_handle(thread));
	SetThreadPriority(thread, 1);
	TEST_CHECK("SetThreadPriority", "returns", true);
	Sleep(100);
	TEST_CHECK("WaitForSingleObject", "a mutex its owner holds keeps the other thread waiting", g_worker_step == 0);
	ReleaseMutex(g_mutex);
	for (int i = 0; i < 200 && g_worker_step != 1; i++)
		Sleep(10);
	TEST_CHECK("ReleaseMutex", "the last release lets the waiting thread take it", g_worker_step == 1);
	TEST_CHECK("GetCurrentThreadId", "another thread has another id, never 0",
		g_worker_id != 0 && GetCurrentThreadId() != 0 && g_worker_id != GetCurrentThreadId());
	TEST_CHECK("GetLastError", "per thread: a new thread's starts clear, its own does not reach this one",
		g_worker_error == 0 && GetLastError() == MAIN_THREAD_ERROR);
	LONG previous = -1;
	ReleaseSemaphore(g_semaphore, 1, &previous);
	TEST_CHECK("ReleaseSemaphore", "gives the count it had", previous == 0);
	WaitForSingleObject(thread, INFINITE);
	TEST_CHECK("WaitForSingleObject", "a thread's wait ends when the thread does", g_worker_step == 2);
	TEST_CHECK("CloseHandle", "closes a thread, a mutex and a semaphore",
		CloseHandle(thread) && CloseHandle(g_mutex) && CloseHandle(g_semaphore));
}

static void test_file()
{
	HANDLE file = test_open("y:\\names\\file.bin", GENERIC_READ | GENERIC_WRITE, CREATE_NEW);
	TEST_CHECK("CreateFileA", "opens a console path, as a handle of the runtime's table", runtime_handle(file));
	DWORD count = 0;
	TEST_CHECK("WriteFile", "writes", WriteFile(file, "console", 7, &count, NULL) && count == 7);
	FlushFileBuffers(file);
	TEST_CHECK("FlushFileBuffers", "returns", true);
	TEST_CHECK("SetFilePointer", "moves to a position (and clears the last error)",
		SetFilePointer(file, 2, NULL, FILE_BEGIN) == 2 && GetLastError() == ERROR_SUCCESS);
	char data[8] = {0};
	TEST_CHECK("ReadFile", "reads at the position; a short count at the end still succeeds",
		ReadFile(file, data, 8, &count, NULL) && count == 5 && test_same(data, "nsole"));
	DWORD high = 1;
	TEST_CHECK("GetFileSize", "the size", GetFileSize(file, &high) == 7 && high == 0);
	SetFilePointer(file, 3, NULL, FILE_BEGIN);
	TEST_CHECK("SetEndOfFile", "cuts the file at the position", SetEndOfFile(file) && GetFileSize(file, NULL) == 3);
	TEST_CHECK("CloseHandle", "closes a file", CloseHandle(file) != FALSE);
}

/* the console path is a file under the root: read it with the host's own C library at the place port_host_path names */
static void test_host_file()
{
	char host_path[1024];
	void *stream = port_host_path("Y:\\NAMES\\FILE.BIN", host_path, sizeof(host_path)) == 0 ? fopen(host_path, "rb") : NULL;
	char host_data[8] = {0};
	unsigned int host_count = stream ? fread(host_data, 1, sizeof(host_data), stream) : 0;
	if (stream)
		fclose(stream);
	const char *root = getenv("HALO2_PORT_ROOT");
	bool under_root = root && root[0];
	for (unsigned long i = 0; under_root && root[i]; i++)
		under_root = host_path[i] == root[i] || ((host_path[i] == '/' || host_path[i] == '\\') && (root[i] == '/' || root[i] == '\\'));
	TEST_CHECK("CreateFileA", "the file is under HALO2_PORT_ROOT, found again without regard to case",
		under_root && host_count == 3 && test_same(host_data, "con"));
}

/* Return the 100 ns count stored in the two halves of a file time. */
static unsigned __int64 file_time_units(const FILETIME &time)
{
	return ((unsigned __int64)time.dwHighDateTime << 32) | time.dwLowDateTime;
}

static const __int64 units_per_minute = 60 * 10000000ll;

static void test_attributes()
{
	WIN32_FILE_ATTRIBUTE_DATA attributes;
	test_fill(&attributes, 0, sizeof(attributes));
	FILETIME now;
	GetSystemTimeAsFileTime(&now);
	unsigned __int64 now_units = file_time_units(now);
	bool read_attributes = GetFileAttributesExA("y:\\names\\file.bin", GetFileExInfoStandard, &attributes) != FALSE;
	unsigned __int64 written = file_time_units(attributes.ftLastWriteTime);
	TEST_CHECK("GetFileAttributesExA", "the size and a write time within a minute of now",
		read_attributes && attributes.nFileSizeLow == 3 && written <= now_units + units_per_minute && written + units_per_minute >= now_units);
	TEST_CHECK("SetFileAttributesA", "takes NORMAL", SetFileAttributesA("y:\\names\\file.bin", FILE_ATTRIBUTE_NORMAL) != FALSE);
	TEST_CHECK("GetFileAttributesA", "a file is FILE_ATTRIBUTE_NORMAL", GetFileAttributesA("y:\\names\\file.bin") == FILE_ATTRIBUTE_NORMAL);
}

/* a search, closed with CloseHandle as the game closes it */
static void test_search()
{
	WIN32_FIND_DATA found;
	HANDLE find = FindFirstFileA("y:\\names\\*", &found);
	int names = 0;
	bool saw_file = false;
	if (find != INVALID_HANDLE_VALUE)
	{
		do
		{
			names++;
			saw_file = saw_file || test_same(found.cFileName, "file.bin");
		} while (FindNextFileA(find, &found));
	}
	TEST_CHECK("FindFirstFileA", "lists the folder (with . and ..)", find != INVALID_HANDLE_VALUE && saw_file && names == 3);
	TEST_CHECK("FindNextFileA", "ends with ERROR_NO_MORE_FILES", GetLastError() == ERROR_NO_MORE_FILES);
	TEST_CHECK("CloseHandle", "closes a search (Windows's needs FindClose)", find != INVALID_HANDLE_VALUE && CloseHandle(find));
}

static void test_missing()
{
	TEST_CHECK("CreateFileA", "a missing file in a folder that exists: ERROR_FILE_NOT_FOUND",
		test_open("y:\\missing.bin", GENERIC_READ, OPEN_EXISTING, 0) == INVALID_HANDLE_VALUE &&
		GetLastError() == ERROR_FILE_NOT_FOUND);
	TEST_CHECK("CreateFileA", "a missing folder: ERROR_PATH_NOT_FOUND",
		test_open("y:\\no\\such.bin", GENERIC_READ, OPEN_EXISTING, 0) == INVALID_HANDLE_VALUE &&
		GetLastError() == ERROR_PATH_NOT_FOUND);
}

/* files: console paths land under HALO2_PORT_ROOT, never on a host drive */
static void test_files()
{
	BOOL made = CreateDirectoryA("y:\\names", NULL);
	TEST_CHECK("CreateDirectoryA", "makes a folder on a console drive", made != FALSE);
	TEST_CHECK("GetFileAttributesA", "a folder is FILE_ATTRIBUTE_DIRECTORY",
		GetFileAttributesA("y:\\names") == FILE_ATTRIBUTE_DIRECTORY);
	test_file();
	test_host_file();
	test_attributes();
	test_search();
	ULARGE_INTEGER available, total, free_bytes;
	available.QuadPart = total.QuadPart = free_bytes.QuadPart = 0;
	TEST_CHECK("GetDiskFreeSpaceExA", "the free space of a console drive's host folder",
		GetDiskFreeSpaceExA("y:\\", &available, &total, &free_bytes) && total.QuadPart > 0 && available.QuadPart <= total.QuadPart);
	TEST_CHECK("DeleteFileA", "deletes", DeleteFileA("y:\\names\\file.bin") && GetFileAttributesA("y:\\names\\file.bin") == 0xFFFFFFFF);
	TEST_CHECK("RemoveDirectoryA", "removes the empty folder", RemoveDirectoryA("y:\\names") && GetFileAttributesA("y:\\names") == 0xFFFFFFFF);
	test_missing();
}

static void test_times()
{
	FILETIME now;
	GetSystemTimeAsFileTime(&now);
	unsigned __int64 now_units = file_time_units(now);
	TEST_CHECK("GetSystemTimeAsFileTime", "100 ns units since 1601: now is between 2020 and 2100",
		now_units > 132223104000000000ull && now_units < 157469184000000000ull);
	SYSTEMTIME local;
	test_fill(&local, 0, sizeof(local));
	GetLocalTime(&local);
	TEST_CHECK("GetLocalTime", "a date and time of today", local.wYear >= 2020 && local.wYear < 2100 &&
		local.wMonth >= 1 && local.wMonth <= 12 && local.wDay >= 1 && local.wDay <= 31 && local.wHour < 24);
	FILETIME a, b;
	a.dwLowDateTime = 1; a.dwHighDateTime = 2;
	b.dwLowDateTime = 2; b.dwHighDateTime = 2;
	TEST_CHECK("CompareFileTime", "exactly -1, 0 and 1",
		CompareFileTime(&a, &b) == -1 && CompareFileTime(&b, &a) == 1 && CompareFileTime(&a, &a) == 0);
}

/* Checks the two conversions of a known file time: to a date and time, and to
   local time. The known time is 2000-01-01 12:34:56.789 UTC. */
static void test_known_time()
{
	unsigned __int64 known = 125912036967890000ull;
	FILETIME known_time;
	known_time.dwLowDateTime = (DWORD)known;
	known_time.dwHighDateTime = (DWORD)(known >> 32);
	SYSTEMTIME parts;
	test_fill(&parts, 0, sizeof(parts));
	TEST_CHECK("FileTimeToSystemTime", "2000-01-01 12:34:56",
		FileTimeToSystemTime(&known_time, &parts) && parts.wYear == 2000 && parts.wMonth == 1 && parts.wDay == 1 &&
		parts.wHour == 12 && parts.wMinute == 34 && parts.wSecond == 56);
	FILETIME shifted = {};
	bool converted = FileTimeToLocalFileTime(&known_time, &shifted) != FALSE;
	__int64 offset = (__int64)(file_time_units(shifted) - known);
	TEST_CHECK("FileTimeToLocalFileTime", "moves by the host's offset from UTC (whole minutes, at most 14 hours)",
		converted && offset % units_per_minute == 0 && offset <= 14 * 60 * units_per_minute && offset >= -14 * 60 * units_per_minute);
}

static void test_memory()
{
	unsigned char *block = (unsigned char *)VirtualAlloc(NULL, 0x10000, MEM_COMMIT, PAGE_READWRITE);
	bool zero = block != NULL;
	for (int i = 0; zero && i < 0x10000; i += 0x1000)
		zero = block[i] == 0;
	if (block)
		block[0x8000] = 1;
	TEST_CHECK("VirtualAlloc", "committed, zero-filled, writable memory", zero && block[0x8000] == 1);
	TEST_CHECK("VirtualFree", "releases it", block && VirtualFree(block, 0, MEM_RELEASE));
	TEST_CHECK("VirtualFree", "refuses an address it did not hand out", !VirtualFree((void *)g_calls, 0, MEM_RELEASE));
	MEMORYSTATUS status;
	test_fill(&status, 0, sizeof(status));
	GlobalMemoryStatus(&status);
	TEST_CHECK("GlobalMemoryStatus", "the free memory, at most the port's 1 GB", status.dwAvailPhys > 0 && status.dwAvailPhys <= 0x40000000);
}

/* the socket calls: the offline port's (port/online/online_offline.cpp) */
static void test_sockets()
{
	WSADATA wsa;
	TEST_CHECK("WSAStartup", "the offline port's answer: not started (nonzero; Windows's starts and gives 0)", WSAStartup(0x0202, &wsa) != 0);
	TEST_CHECK("WSAGetLastError", "the offline port's reason, WSAEHOSTUNREACH", WSAGetLastError() == WSAEHOSTUNREACH);
	DWORD nonblocking = 1;
	TEST_CHECK("ioctlsocket", "fails offline", ioctlsocket(5, FIONBIO, &nonblocking) == -1);
	TEST_CHECK("closesocket", "fails offline", closesocket(5) == -1);
	TEST_CHECK("WSACleanup", "succeeds (Windows's fails when nothing was started)", WSACleanup() == 0);
}

/* where each call lands */
static void test_owners()
{
	for (unsigned long i = 0; i < sizeof(g_calls) / sizeof(g_calls[0]); i++)
		check_own(g_calls[i].name, g_calls[i].address);
	printf("namesakes: %lu calls checked\n", (unsigned long)(sizeof(g_calls) / sizeof(g_calls[0])));
}

int main()
{
	test_own_root();
	test_clock();
	test_last_error();
	test_threads();
	test_files();
	test_times();
	test_known_time();
	test_memory();
	test_sockets();
	test_owners();
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
