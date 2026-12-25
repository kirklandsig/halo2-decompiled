/* port/runtime/places_test.cpp: tests of the fixed places (host_memory.h):
   that the program has all of them whatever the host put into one before
   the program's first instruction.

   The host's part is played by the test itself: a function that runs
   before everything else in the program (the loader's own list of such
   functions on Linux, a thread-local callback on Windows, where the
   libraries put into a program get theirs) takes 64 KB at the address
   PORT_TEST_SITS names, in the first so many starts it says. So on Linux
   the program starts again until the address is free. On Windows the new
   process has its places before that function runs, and the function finds
   them held. PORT_TEST_STOPPED (Windows, over the strict system,
   windows/strict_system.c) is the number of new processes that have
   something in the place from their making.

   HALO2_PORT_TEST_MODE says what the run must show, in words port/runtime/
   test.py has with the settings of each run (PLACES_RUNS); test.py also
   reads the lines on the standard error and the exit status, which has to
   come through from the process the program went on in. */

#include "test.h"
#include "test_root.h"
#include "host_memory.h"

extern "C" int __cdecl fflush(void *stream);
extern "C" char *__cdecl getenv(const char *name);
extern "C" long __cdecl strtol(const char *text, char **end, int base);

/* ---- what the host put there ---- */

/* where to sit and in how many of the first starts, "f3800000 1"; this is
   start number so many (0: the first) */
static DWORD sits_at(const char *setting, const char *again)
{
	char *rest;
	if (!setting)
		return 0;
	DWORD address = 0;
	for (; *setting && *setting != ' '; setting++)
		address = address * 16 + (*setting <= '9' ? *setting - '0' : *setting - 'a' + 10);
	return (again ? strtol(again, &rest, 10) : 0) < strtol(setting, &rest, 10) ? address : 0;
}

#ifdef __ELF__
extern "C" void *__cdecl mmap(void *address, unsigned long length, int protection, int flags, int fd, long offset);
extern "C" int __cdecl open(const char *path, int flags, ...);

/* 64 KB of the test's own at an address, or anywhere for a null one; a null pointer where something else is there. It is
   a file's mapping, so that it has a name: the program's own file, readable, private */
#define OWN_MEMORY "places_test"
static void *own_memory(void *address)
{
	void *got = mmap(address, 0x10000, 1, 0x02 | (address ? 0x100000 : 0), open("/proc/self/exe", 0), 0);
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

/* a host that does not let the program choose its layout, as in some
   containers (the link gives the runtime this function; test.py) */
extern "C" int __cdecl __real_personality(unsigned long persona);
extern "C" int __cdecl __wrap_personality(unsigned long persona)
{
	return persona != 0xffffffff && getenv("PORT_TEST_NO_PERSONALITY") ? -1 : __real_personality(persona);
}
extern "C" int __cdecl prctl(int option, ...);
static bool randomised() { return !(__real_personality(0xffffffff) & 0x0040000); }
#else
extern "C" __declspec(dllimport) void *__stdcall GetCurrentProcess(void);
extern "C" __declspec(dllimport) void *__stdcall VirtualAllocEx(void *process, void *address, unsigned long size,
	unsigned long type, unsigned long protection);
/* 64 KB of the test's own at an address, or anywhere for a null one, reserved without access; a null pointer where
   something else is there */
#define OWN_MEMORY "other memory of the program"
static void *own_memory(void *address)
{
	return VirtualAllocEx(GetCurrentProcess(), address, 0x10000, 0x2000, 1);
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
	*(void **)&open = port_host_dlsym(port_host_dlopen("kernel32.dll", 2), "OpenProcess");
	*(void **)&look = port_host_dlsym(port_host_dlopen("ntdll.dll", 2), "NtQueryInformationProcess");
	if (!open || !look || look(GetCurrentProcess(), 0, words, sizeof(words), NULL) < 0)
		return NULL;
	return open(rights, 0, words[5]);
}

/* ends it, as a list of tasks does */
static bool end_the_starter(unsigned int status)
{
	void *starter = the_starter(1);
	return starter && TerminateProcess(starter, status);
}

/* the text window's closing, for the process that started this one alone,
   as if the system asked it first: the system's own routine for a console
   event (kernel32.dll's or kernelbase.dll's, at the same address in every
   process) on a thread made in it, and its end once that has returned, or
   after two seconds. Whether it returned: 1, 0, or -1 where the test could
   not do it */
static int close_the_starter(unsigned int status)
{
	void *routine = NULL, *thread;
	void *(__stdcall *make)(void *process, void *rules, unsigned long stack, void *begin, void *argument, unsigned long flags,
		unsigned long *id);
	const long long two_seconds = -20000000;
	static const char *const libraries[] = {"kernel32.dll", "kernelbase.dll"};
	void *starter = the_starter(0x43b); /* a thread made in it, its memory, a look at it, its end */
	for (int i = 0; i < 2 && !routine; i++)
		routine = port_host_dlsym(port_host_dlopen(libraries[i], 2), "CtrlRoutine");
	*(void **)&make = port_host_dlsym(port_host_dlopen("kernel32.dll", 2), "CreateRemoteThread");
	thread = starter && routine && make ? make(starter, NULL, 0, routine, (void *)2, 0, NULL) : NULL;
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
	char *rest;
	if (getenv("PORT_TEST_STOPPED") && &port_strict_stopped)
		port_strict_stopped = strtol(getenv("PORT_TEST_STOPPED"), &rest, 10);
}
#pragma section(".CRT$XLC", read)
extern "C" __declspec(allocate(".CRT$XLC")) __attribute__((used))
void (__stdcall *const port_test_sits_first)(void *, unsigned long, void *) = sit;
#endif

/* ---- the checks ---- */

/* "WHO sits there", as port_host_place_holder says it, with a WHO */
static bool says_who(const char *text)
{
	static const char end[] = " sits there";
	int length = 0, i = 0;
	while (text[length])
		length++;
	length -= sizeof(end) - 1;
	if (length <= 0)
		return false;
	while (end[i] && text[length + i] == end[i])
		i++;
	return !end[i];
}

/* the graphics memory's two places */
static BYTE *const g_first_view = (BYTE *)0x83145000, *const g_second_view = (BYTE *)0xf3145000;
static const DWORD g_view_length = 0x4000000 - 0x3145000;

/* LACKING: something sits in the second one, and the program had its last start (test.py) */
static void check_list(bool lacking)
{
	int places_count, held = 0;
	const port_host_place *places = port_host_places(&places_count);
	bool whole = places_count == 3 && places[0].start <= (void *)0x80061000 && places[2].start <= g_second_view;
	for (int i = 0; i < places_count; i++)
	{
		held += places[i].held;
		whole = whole && places[i].what && places[i].length >= 0xeb0000;
	}
	/* the game's memory and the first view, with no room between them */
	whole = whole && (BYTE *)places[0].start + places[0].length == (BYTE *)places[1].start &&
		(BYTE *)places[1].start + places[1].length == (BYTE *)0x84000000 &&
		(BYTE *)places[2].start + places[2].length == (BYTE *)0xf4000000;
	TEST_CHECK("port_host_places", "lists the game's memory and the graphics memory's two places", whole);
	TEST_CHECK("port_host_places", lacking ? "says which one is lacking" : "the program has every one",
		lacking ? held == 2 && !places[2].held : held == places_count);
}

/* the program started again until it had its places: AGAIN times */
static void check_starts(int again, const char *there, int count, char **words)
{
	const char *wanted = getenv("PORT_TEST_AGAIN");
	char *rest;
	if (wanted)
	{
		/* "3", or "3+" where the host's own libraries may be in the way once
		   more */
		const long least = strtol(wanted, &rest, 10);
		TEST_CHECK("port_host_places_again", "the program started again as often as it took",
			again == least || (*rest == '+' && again > least));
	}
	if (again)
		TEST_CHECK("port_host_places_again", "and says what sat there", there && says_who(there));
	TEST_CHECK("port_host_places_again", "leaves no word of it for a program this one starts",
		!getenv("HALO2_PORT_START_AGAIN") || !*getenv("HALO2_PORT_START_AGAIN"));
	/* test.py's words (TEST_WORDS) */
	TEST_CHECK("port_host_places_again", "the program has its words whole", count == 4 && test_same(words[1], "a word") &&
		test_same(words[2], "a \"quoted\\ one\\") && test_same(words[3], ""));
}

#ifdef __ELF__
/* by which kind of start: with a fixed layout first, and laid out anew where that did not help */
static void check_layout(int again, const char *mode, bool lacking)
{
	char name[16] = "";
	prctl(16 /* PR_GET_NAME */, name);
	TEST_CHECK("port_host_places_again", "the list of tasks has the program by its own name", test_same(name, "places_test"));
	if (test_same(mode, "stack"))
		TEST_CHECK("port_host_places_again", "with the stack's size lowered, not by a layout of another kind", !randomised());
	else if (lacking)
		TEST_CHECK("port_host_places_again", "after the last start no other part of the program makes one", !randomised());
	else if (again == 1 && !getenv("PORT_TEST_NO_PERSONALITY"))
		TEST_CHECK("port_host_places_again", "first by a start with a fixed layout", !randomised());
	else if (again > 1)
		TEST_CHECK("port_host_places_again", "by starts laid out anew where one with a fixed layout did not help", randomised());
	if (getenv("PORT_TEST_NO_PERSONALITY"))
		TEST_CHECK("port_host_places_again", "without leave to choose the layout, by starts laid out anew", randomised());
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

static void check_lacking_place()
{
	const int mapped = port_host_map_twin(g_first_view, g_second_view, g_view_length);
	/* asked twice, and said once (test.py) */
	TEST_CHECK("port_host_map_twin", "taken, with nothing mapped", mapped == PORT_HOST_TWIN_TAKEN &&
		port_host_map_twin(g_first_view, g_second_view, g_view_length) == PORT_HOST_TWIN_TAKEN && port_host_map_twin(g_first_view, NULL, g_view_length) == 0);
}

/* what sits in a range, asked of one that only the test's own memory can hold: the system chooses where it lies. (In a
   fixed place one of the system's libraries may have been first) */
static void check_holder()
{
	char words[96];
	void *own = own_memory(NULL);
	port_host_place_holder(own, 0x10000, words, sizeof(words));
	TEST_CHECK("port_host_place_holder", "says what sits in a place", own && test_same(words, OWN_MEMORY " sits there"));
}

/* ---- the ends a run is asked for ---- */

#ifndef __ELF__
static void end_first_process()
{
	if (!end_the_starter(41))
		printf("FAIL port_host_places_again the first process could not be ended\n");
	fflush(NULL);
	Sleep(2000);
	/* (whoever started the test may have read its output by now; the
	   standard error is read later, test.py) */
	_write(2, "the second process still runs\n", 30);
}

static void close_first_process()
{
	const int returned = close_the_starter(42);
	Sleep(500);
	_write(2, "the second process goes on\n", 27);
	if (returned != 1)
		_write(2, returned ? "the event could not be made\n" : "the first process did not answer\n", returned ? 28 : 33);
}
#endif

static void wait_for_interrupt()
{
	printf("waiting for Ctrl+C\n");
	fflush(NULL);
	for (;;)
		Sleep(1000);
}

/* the game's first call for its memory: the program ends here where the
   graphics memory has no place */
static bool game_memory(bool lacking)
{
	XPhysicalAlloc(0x3145000 - 0x61000, 0x61000, 0, PAGE_READWRITE);
	if (lacking)
	{
		printf("FAIL XPhysicalAlloc ends a program that lacks the graphics memory's place\n");
		return false;
	}
	((BYTE *)0x80061000)[0] = ((BYTE *)0x83144fff)[0] = 1;
	return true;
}

int main(int count, char **words)
{
	test_own_root();
	const char *mode = getenv("HALO2_PORT_TEST_MODE"), *there = NULL;
	mode = mode ? mode : "";
	const bool lacking = test_same(mode, "lacking");
	const int again = port_host_places_again(&there);
#ifdef __ELF__
	printf("on Linux, %d more starts\n", again);
#else
	printf("on Windows, %d more starts\n", again);
#endif
	check_list(lacking);
	check_starts(again, there, count, words);
#ifdef __ELF__
	check_layout(again, mode, lacking);
#else
	if (again && !lacking)
		TEST_CHECK("port_host_places", "what is put into the program in a start of its own finds them held", !g_sits);
#endif
	if (lacking)
		check_lacking_place();
	else
		check_both_places();
	check_holder();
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
	if (!game_memory(lacking))
		return 1;
	return test_same(mode, "status") ? 37 : test_failures != 0;
}
