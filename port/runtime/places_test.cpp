/* port/runtime/places_test.cpp: test how the runtime gets its fixed memory
   ranges at startup and what happens when a range stays occupied. Start
   with sits_at for what the test puts in the way, and main for the checks.

   Before the runtime starts, the test tries to occupy 64 KB at the address
   in PORT_TEST_SITS. The setting also gives the number of starts to try.
   On Linux a loader callback repeats the attempt on each restart. On Windows
   the runtime reserves the ranges in the new process before its thread-local
   callback runs. PORT_TEST_STOPPED makes windows/strict_system.c refuse
   those reservations for a given number of new processes.

   output_checks.py lists the modes and settings in PLACES_RUNS_LINUX and
   PLACES_RUNS_WINDOWS. The runners check stderr and the exit status,
   including the status passed back from a restarted process.
   PLACES_STATUS there must have the numbers used here: 37 from main,
   41 from end_first_process and 42 from close_first_process. */

#include "test.h"
#include "test_root.h"
#include "host_memory.h"

extern "C" int __cdecl fflush(void *stream);
extern "C" unsigned long __cdecl strtoul(const char *text, char **end, int base);
extern "C" long __cdecl strtol(const char *text, char **end, int base);

/* ---- what the host put there ---- */

enum { HOST_MAPPING_BYTES = 0x10000 };

/* Returns the address the test tries to occupy on this start, or zero for none.
   PORT_TEST_SITS gives the address in hex and the number of starts in decimal,
   counting the first start as zero unless the test supplies a restart count. */
static DWORD sits_at(const char *setting, const char *again)
{
	if (!setting)
		return 0;
	char *count;
	const DWORD address = strtoul(setting, &count, 16);
	const long starts = again ? strtol(again, NULL, 10) : 0;
	return starts < strtol(count, NULL, 10) ? address : 0;
}

#ifdef __ELF__
extern "C" void *__cdecl mmap(void *address, unsigned long length, int protection, int flags, int fd, long offset);
extern "C" int __cdecl open(const char *path, int flags, ...);
extern "C" int __cdecl mkdir(const char *path, unsigned int mode);

#define HOST_PROT_READ 1
#define HOST_MAP_PRIVATE 0x02
#define HOST_MAP_FIXED_NOREPLACE 0x100000
#define HOST_PERSONALITY_QUERY 0xfffffffful
#define HOST_ADDR_NO_RANDOMIZE 0x0040000

/* Map 64 KB of the executable privately so the mapping has a name.
   NULL lets the system choose the address. Return NULL on failure. */
#define OWN_MEMORY "places_test"
static void *own_memory(void *address)
{
	void *got = mmap(address, HOST_MAPPING_BYTES, HOST_PROT_READ, HOST_MAP_PRIVATE | (address ? HOST_MAP_FIXED_NOREPLACE : 0),
		open("/proc/self/exe", 0), 0);
	return got == (void *)-1 ? NULL : got;
}

/* the value of a setting in the list the loader gives: the C library has
   not read its environment yet */
static const char *given(char **list, const char *name)
{
	for (; *list; list++)
	{
		const char *there = *list, *of = name;
		while (*of && *there == *of)
		{
			there++;
			of++;
		}
		if (!*of && *there == '=')
			return there + 1;
	}
	return NULL;
}
static void __cdecl sit(int, char **, char **list)
{
	DWORD address = sits_at(given(list, "PORT_TEST_SITS"), given(list, "HALO2_PORT_START_AGAIN"));
	if (address)
		own_memory((void *)address);
}
__attribute__((section(".preinit_array"), used)) static void (__cdecl *const g_first)(int, char **, char **) = sit;

/* Control whether the runtime can change the process's memory layout.
   test.py links this function in place of personality. Queries still
   go to the system.
   PORT_TEST_NO_PERSONALITY refuses changes, as some containers do.
   PORT_TEST_FIXED_LAYOUT keeps the layout fixed so the system's libraries
   stay clear of all three ranges. With a random layout, a library occupies
   the second view about once in twelve starts. A test that occupies only
   the first view could then lose both. */
extern "C" int __cdecl __real_personality(unsigned long persona);
extern "C" int __cdecl __wrap_personality(unsigned long persona)
{
	if (persona != HOST_PERSONALITY_QUERY && getenv("PORT_TEST_FIXED_LAYOUT"))
		persona |= HOST_ADDR_NO_RANDOMIZE;
	return persona != HOST_PERSONALITY_QUERY && getenv("PORT_TEST_NO_PERSONALITY") ? -1 : __real_personality(persona);
}
/* Takes the place of execve. With PORT_TEST_NO_START it refuses the program a new start. */
extern "C" int __cdecl __real_execve(const char *path, char *const *words, char *const *settings);
extern "C" int __cdecl __wrap_execve(const char *path, char *const *words, char *const *settings)
{
	return getenv("PORT_TEST_NO_START") ? -1 : __real_execve(path, words, settings);
}

/* Takes the place of memfd_create. With PORT_TEST_NO_SHARED_MEMORY it fails with EPERM, as in some
   sandboxes. The host then gives no memory that two addresses can show. */
extern "C" int __cdecl __real_memfd_create(const char *name, unsigned int flags);
extern "C" int __cdecl __wrap_memfd_create(const char *name, unsigned int flags)
{
	if (!getenv("PORT_TEST_NO_SHARED_MEMORY"))
		return __real_memfd_create(name, flags);
	host_errno() = 1;
	return -1;
}
extern "C" int __cdecl prctl(int option, ...);
static bool randomised() { return !(__real_personality(HOST_PERSONALITY_QUERY) & HOST_ADDR_NO_RANDOMIZE); }
#else
extern "C" __declspec(dllimport) void *__stdcall GetCurrentProcess(void);
extern "C" __declspec(dllimport) void *__stdcall VirtualAllocEx(void *process, void *address, unsigned long size,
	unsigned long type, unsigned long protection);
enum { HOST_MEM_RESERVE = 0x2000, HOST_PAGE_NOACCESS = 1 };
enum { HOST_PROCESS_BASIC_INFORMATION = 0 };
enum { HOST_RTLD_NOW = 2, HOST_PROCESS_TERMINATE = 1, HOST_EVENT_CLOSE = 2 };

/* Reserve 64 KB without access and return its address. Pass NULL to let
   Windows choose the address. Return NULL if the reservation fails,
   including when something already occupies the requested address. */
#define OWN_MEMORY "other memory of the program"
static void *own_memory(void *address)
{
	return VirtualAllocEx(GetCurrentProcess(), address, HOST_MAPPING_BYTES, HOST_MEM_RESERVE, HOST_PAGE_NOACCESS);
}

extern "C" int __cdecl _write(int file, const void *data, unsigned int size);
extern "C" __declspec(dllimport) int __stdcall TerminateProcess(void *process, unsigned int status);
extern "C" __declspec(dllimport) long __stdcall NtWaitForSingleObject(void *handle, unsigned char alertable,
	const long long *timeout);
extern "C" void *__cdecl port_host_dlopen(const char *name, int flags);
extern "C" void *__cdecl port_host_dlsym(void *library, const char *name);

/* the process that started this one (the last of the six words of
   PROCESS_BASIC_INFORMATION is its id), with the rights given */
static void *the_starter(unsigned long rights)
{
	unsigned long words[6] = {0};
	void *(__stdcall *open)(unsigned long rights, int inherit, unsigned long id);
	long (__stdcall *look)(void *process, int kind, void *information, unsigned long size, unsigned long *got);
	*(void **)&open = port_host_dlsym(port_host_dlopen("kernel32.dll", HOST_RTLD_NOW), "OpenProcess");
	*(void **)&look = port_host_dlsym(port_host_dlopen("ntdll.dll", HOST_RTLD_NOW), "NtQueryInformationProcess");
	if (!open || !look || look(GetCurrentProcess(), HOST_PROCESS_BASIC_INFORMATION, words, sizeof(words), NULL) < 0)
		return NULL;
	return open(rights, 0, words[5]);
}

/* Ask Windows to terminate the parent process with the given status,
   as Task Manager does. Return true if Windows accepts the request. */
static bool end_the_starter(unsigned int status)
{
	void *starter = the_starter(HOST_PROCESS_TERMINATE);
	return starter && TerminateProcess(starter, status);
}

/* Simulates the parent receiving the console close event first, then ends it with status.
   Returns 1 if the parent's CtrlRoutine thread finished in time, 0 if the wait failed
   or timed out, and -1 if the test could not start the thread or end the parent. */
static int close_the_starter(unsigned int status)
{
	void *routine = NULL, *thread;
	void *(__stdcall *make)(void *process, void *rules, unsigned long stack, void *begin, void *argument,
		unsigned long flags, unsigned long *id);
	const long long two_seconds = -20000000;
	static const char *const libraries[] = {"kernel32.dll", "kernelbase.dll"};
	void *starter = the_starter(0x43b); /* a thread made in it, its memory, a look at it, its end */
	for (int i = 0; i < 2 && !routine; i++)
		routine = port_host_dlsym(port_host_dlopen(libraries[i], HOST_RTLD_NOW), "CtrlRoutine");
	*(void **)&make = port_host_dlsym(port_host_dlopen("kernel32.dll", HOST_RTLD_NOW), "CreateRemoteThread");
	thread = starter && routine && make ? make(starter, NULL, 0, routine, (void *)HOST_EVENT_CLOSE, 0, NULL) : NULL;
	if (!thread)
		return -1;
	const long waited = NtWaitForSingleObject(thread, 0, &two_seconds);
	return TerminateProcess(starter, status) ? waited == 0 : -1;
}

/* the strict system's (windows/strict_system.c): a weak name, null in a
   program without it */
extern "C" int port_strict_stopped __attribute__((weak));

/* whether the test took the address in this start */
static bool g_sits;

static void __stdcall sit(void *, unsigned long reason, void *)
{
	if (reason != 1) /* the process's beginning */
		return;
	DWORD address = sits_at(getenv("PORT_TEST_SITS"), getenv("HALO2_PORT_START_AGAIN"));
	if (address)
		g_sits = own_memory((void *)address) != NULL;
	const char *stopped = getenv("PORT_TEST_STOPPED");
	if (stopped && &port_strict_stopped)
		port_strict_stopped = strtol(stopped, NULL, 10);
}
#pragma section(".CRT$XLC", read)
extern "C" __declspec(allocate(".CRT$XLC")) __attribute__((used))
void (__stdcall *const port_test_sits_first)(void *, unsigned long, void *) = sit;
#endif

/* ---- the checks ---- */

/* Return true if the text ends in " sits there" and has at least one
   character before that suffix, as port_host_place_holder requires. */
static bool says_who(const char *text)
{
	static const char end[] = " sits there";
	const unsigned long length = test_length(text), suffix = sizeof(end) - 1;
	return length > suffix && test_same(text + (length - suffix), end);
}

/* Graphics memory follows the game block. Both views show the same physical bytes. */
static const DWORD game_physical_start = 0x61000;
static const DWORD game_physical_end = 0x3145000;
static const DWORD graphics_limit = 0x4000000;
static const DWORD game_length = game_physical_end - game_physical_start;
static BYTE *const game_base = (BYTE *)(0x80000000 | game_physical_start);
static BYTE *const g_first_view = (BYTE *)(0x80000000 | game_physical_end);
static BYTE *const g_second_view = (BYTE *)(0xf0000000 | game_physical_end);
static const DWORD g_view_length = graphics_limit - game_physical_end;
/* The smallest range holds one graphics view. Check its length in whole 64 KB units. */
static const DWORD g_minimum_range = g_view_length & ~(HOST_MAPPING_BYTES - 1ul);

/* The view numbers index the list from port_host_places. Entry zero is the game's memory. */
enum missing_view { NO_MISSING_VIEW, MISSING_FIRST_VIEW, MISSING_SECOND_VIEW };

/* Check the ranges and their reservations. Return whether the first view is held. */
static bool check_list(missing_view lacking)
{
	int places_count, held = 0;
	const port_host_place *places = port_host_places(&places_count);
	bool whole = places_count == 3 && places[0].start <= game_base && places[2].start <= g_second_view;
	for (int i = 0; i < places_count; i++)
	{
		held += places[i].held;
		whole = whole && places[i].what && places[i].length >= g_minimum_range;
	}
	/* the game's memory and the first view, with no room between them */
	whole = whole && (BYTE *)places[0].start + places[0].length == (BYTE *)places[1].start &&
		(BYTE *)places[1].start + places[1].length == g_first_view + g_view_length &&
		(BYTE *)places[2].start + places[2].length == g_second_view + g_view_length;
	TEST_CHECK("port_host_places", "lists the game's memory and the graphics memory's two places", whole);
	if (!lacking)
		TEST_CHECK("port_host_places", "the program has every place", held == places_count);
	else if (places_count == 3)
	{
		/* A library may occupy another range as well as the one the test took. */
		TEST_CHECK("port_host_places", "lists the occupied view as unavailable", !places[lacking].held);
#ifndef __ELF__
		/* The game's last bytes share a reservation unit with the first view. */
		if (!places[MISSING_FIRST_VIEW].held)
			TEST_CHECK("port_host_places", "releases the game's place with the first view", !places[0].held);
#endif
		if (!places[MISSING_FIRST_VIEW].held && !places[MISSING_SECOND_VIEW].held)
			printf("both graphics views are taken\n");
	}
	return places_count == 3 && places[MISSING_FIRST_VIEW].held;
}

/* Check the restart count and, after a restart, the description of what
   occupied the range. Check that the program keeps its arguments and
   clears the restart setting so a child does not inherit it. */
static void check_starts(int again, const char *there, int count, char **words)
{
	const char *wanted = getenv("PORT_TEST_AGAIN");
	char *rest;
	if (wanted)
	{
		/* "3" requires exactly three restarts. "3+" allows three or more
		   because the host's libraries may also occupy a required range. */
		const long least = strtol(wanted, &rest, 10);
		TEST_CHECK("port_host_places_again", "the program started again as often as it took",
			again == least || (*rest == '+' && again > least));
	}
	if (again)
		TEST_CHECK("port_host_places_again", "and says what sat there", there && says_who(there));
	TEST_CHECK("port_host_places_again", "leaves no word of it for a program this one starts",
		!getenv("HALO2_PORT_START_AGAIN") || !*getenv("HALO2_PORT_START_AGAIN"));
	/* A restart must preserve every argument, including the empty one (output_checks.py, TEST_WORDS). */
	TEST_CHECK("port_host_places_again", "the program has its words whole",
		count == 4 && test_same(words[1], "a word") && test_same(words[2], "a \"quoted\\ one\\") &&
		test_same(words[3], ""));
}

#ifdef __ELF__
/* Checks which kind of start the program had: with a fixed layout first, and laid out anew where that did not help.
   It also checks that the list of tasks has the program's own name, and that a refused start leaves the
   stack's size as it was. */
static void check_layout(int again, const char *mode)
{
	char name[16] = "";
	prctl(16 /* PR_GET_NAME */, name);
	TEST_CHECK("port_host_places_again", "the list of tasks has the program by its own name",
		test_same(name, "places_test"));

	if (test_same(mode, "stack"))
		TEST_CHECK("port_host_places_again", "with the stack's size lowered, not by a layout of another kind",
			!randomised());
	else if (test_same(mode, "no-start"))
	{
		host_limit stack[2] = {0, 0};
		getrlimit(3 /* the stack's room */, stack);
		TEST_CHECK("port_host_places_again", "a new start that is refused leaves the stack's size as it was",
			stack[0] == 200 << 20 /* output_checks.py, PLACES_STACK */);
	}
	else if (again == 1 && !getenv("PORT_TEST_NO_PERSONALITY"))
		TEST_CHECK("port_host_places_again", "first by a start with a fixed layout", !randomised());
	else if (again > 1 && !getenv("PORT_TEST_FIXED_LAYOUT"))
		TEST_CHECK("port_host_places_again", "by starts laid out anew where one with a fixed layout did not help",
			randomised());

	if (getenv("PORT_TEST_NO_PERSONALITY"))
		TEST_CHECK("port_host_places_again", "without leave to choose the layout, by starts laid out anew",
			randomised());
}
#endif

static void check_both_places()
{
	const int mapped = port_host_map_twin(g_first_view, g_second_view, g_view_length);
	TEST_CHECK("port_host_map_twin", "maps the block at both places", mapped == 0);
	if (mapped == 0)
	{
		g_first_view[0x700000] = 7;
		TEST_CHECK("port_host_map_twin", "and both show it", g_second_view[0x700000] == 7);
	}
}

static void check_lacking_place(bool first_held)
{
	const int mapped = port_host_map_twin(g_first_view, g_second_view, g_view_length);
	/* Two failed attempts must produce one warning (output_checks.py).
	   Where the first view has its place, check that we can still map it alone. */
	TEST_CHECK("port_host_map_twin", "taken, with nothing mapped", mapped == PORT_HOST_TWIN_TAKEN &&
		port_host_map_twin(g_first_view, g_second_view, g_view_length) == PORT_HOST_TWIN_TAKEN &&
		port_host_map_twin(g_first_view, NULL, g_view_length) == (first_held ? 0 : PORT_HOST_TWIN_TAKEN));
}

/* Checks that the mapping fails both times when the places are there and the host gives no memory for them.
   The two failures must produce one warning (output_checks.py). */
static void check_refused_memory()
{
	TEST_CHECK("port_host_map_twin", "fails where the host refuses the memory",
		port_host_map_twin(g_first_view, g_second_view, g_view_length) == -1 &&
		port_host_map_twin(g_first_view, g_second_view, g_view_length) == -1);
}

/* Check that port_host_place_holder identifies the test's own memory.
   Let the system choose the address so a system library cannot already
   occupy the range we ask about. */
static void check_holder()
{
	char words[96];
	void *own = own_memory(NULL);
	port_host_place_holder(own, HOST_MAPPING_BYTES, words, sizeof(words));
	TEST_CHECK("port_host_place_holder", "says what sits in a place", own && test_same(words, OWN_MEMORY " sits there"));
}

#ifdef __ELF__
/* the same for a file in folders with long names, whose line in the system's list of mappings has over 600 letters */
static void check_long_holder()
{
	char path[1200], words[96];
	const char *root = getenv("HALO2_PORT_ROOT");
	test_copy(path, root);
	for (int folder = 0; folder < 3; folder++)
	{
		char *end = path + test_length(path);
		*end = '/';
		test_fill(end + 1, 'f', 200);
		end[201] = 0;
		mkdir(path, 0755);
	}
	test_copy(path + test_length(path), "/a library.so");
	void *there = mmap(NULL, HOST_MAPPING_BYTES, HOST_PROT_READ, HOST_MAP_PRIVATE, open(path, 0x42 /* made, to read and write */, 0644), 0);
	port_host_place_holder(there, HOST_MAPPING_BYTES, words, sizeof(words));
	TEST_CHECK("port_host_place_holder", "names the file, however long its folders' names are",
		there != (void *)-1 && test_same(words, "a library.so sits there"));
}
#endif

/* ---- the ends a run is asked for ---- */

#ifndef __ELF__
/* Write the diagnostic to standard error before the process exits. */
static void write_diagnostic(const char *text)
{
	_write(2, text, test_length(text));
}

static void end_first_process()
{
	if (!end_the_starter(41))
		printf("FAIL port_host_places_again the first process could not be ended\n");
	fflush(NULL);
	Sleep(2000);
	/* The second process should already be gone. windows_tests.py waits
	   before reading stderr so it can catch this line if the process survives. */
	write_diagnostic("the second process still runs\n");
}

static void close_first_process()
{
	const int returned = close_the_starter(42);
	Sleep(500);
	write_diagnostic("the second process goes on\n");
	if (returned != 1)
		write_diagnostic(returned ? "the event could not be made\n" : "the first process did not answer\n");
}
#endif

static void wait_for_interrupt()
{
	printf("waiting for Ctrl+C\n");
	fflush(NULL);
	for (;;)
		Sleep(1000);
}

/* Make the game's first memory allocation. If graphics memory is missing,
   the call must end the program. Return false if it returns in that case.
   Otherwise write to the first and last bytes to check that both are
   accessible and return true. */
static bool game_memory(bool no_graphics)
{
	XPhysicalAlloc(game_length, game_physical_start, 0, PAGE_READWRITE);
	if (no_graphics)
	{
		printf("FAIL XPhysicalAlloc ends a program that lacks the graphics memory\n");
		return false;
	}
	game_base[0] = game_base[game_length - 1] = 1;
	return true;
}

int main(int count, char **words)
{
	test_own_root();
	const char *mode = getenv("HALO2_PORT_TEST_MODE"), *there = NULL;
	mode = mode ? mode : "";
	const missing_view lacking = test_same(mode, "lacking") || test_same(mode, "no-start") ? MISSING_SECOND_VIEW :
		test_same(mode, "lacking-first") ? MISSING_FIRST_VIEW : NO_MISSING_VIEW;
	const bool refused = test_same(mode, "refused");
	const int again = port_host_places_again(&there);
#ifdef __ELF__
	printf("on Linux, %d more starts\n", again);
#else
	printf("on Windows, %d more starts\n", again);
#endif
	const bool first_held = check_list(lacking);
	if (test_same(mode, "no-start") && getenv("PORT_TEST_SITS"))
		TEST_CHECK("port_host_places", "the first view is occupied too", !first_held);
	check_starts(again, there, count, words);
#ifdef __ELF__
	check_layout(again, mode);
#else
	if (again && !lacking)
		TEST_CHECK("port_host_places", "what is put into the program in a start of its own finds them held", !g_sits);
#endif
	if (lacking)
		check_lacking_place(first_held);
	else if (refused)
		check_refused_memory();
	else
		check_both_places();
	check_holder();
#ifdef __ELF__
	check_long_holder();
#endif
	printf("done %s\n", test_failures ? "with failures" : "ok");
	fflush(NULL);
#ifndef __ELF__
	if (test_same(mode, "ended"))
		end_first_process();
	if (test_same(mode, "closed"))
		close_first_process();
#endif
	if (test_same(mode, "crash"))
		*(volatile int *)16 = 1;
	if (test_same(mode, "interrupt"))
		wait_for_interrupt();
	if (!game_memory(lacking || refused))
		return 1;
	return test_same(mode, "status") ? 37 : test_failures != 0;
}
