/* port/runtime/windows/start.c: the port's start-up on Windows, the
   program's entry point (link with /ENTRY:port_windows_start). It takes
   the place of the static part of Microsoft's C library, so a Windows
   build of the port needs only the C library DLL and the system DLLs, each
   through an import library (which can be made from the DLL's own export
   list). One more object goes with it, the one for the C library DLL the
   image is linked against: start_msvcrt.c for msvcrt.dll, the older system
   library, or start_ucrtbase.c for ucrtbase.dll, today's.

   In order, the start-up:
   1. sets a crash filter: an exception nothing handles writes its code,
      its address and, for an access violation, the address read or
      written, with the image's callers found on the faulting thread's
      stack (read only inside that stack's bounds), to the standard error,
      and ends the program with status 3 (rather than starting a debugger
      or the system's error window);
   2. asks for the system timer's 1 ms period (winmm.dll's
      timeBeginPeriod): the runtime's sleeps are Windows sleeps, which
      otherwise end only on the timer's default period of about 15.6 ms,
      so a sleep to the next 60 Hz frame (16.7 ms) would take two periods,
      31 ms. The system drops the request when the program ends;
   3. has the C library DLL make the program's arguments and environment
      (the DLL's own file, port_windows_c_library_start);
   4. runs the C++ initializers, the static constructors, that clang lists
      in the .CRT$XC sections (constructors with a priority in .CRT$XCA
      and a number, the rest in .CRT$XCU), between the two markers below:
      the linker sorts the .CRT$XC sections by the text after the $;
   5. calls main with the arguments and the environment. That is the C
      function main (symbol _main); a main under the plain symbol "main",
      as port/link/start.cpp names its own so that ELF builds of every
      target find it, is taken when no _main is defined (the linker's
      alternate name below);
   6. writes out the C library's buffered streams (_flushall) and calls
      exit with main's result. The streams are written before exit, not
      left to it: under Wine a program whose other thread is in its last
      steps when the main thread calls exit can end there and then, before
      the C library has written anything (seen with the runtime's clock and
      threads test on a busy host, about one run in five).

   exit and on_exit. glibc's on_exit registers an exit-time function that
   gets the status exit was called with; port/link/start.cpp registers the
   end of a run with it (the run ends at once with that status, so the
   game's static destructors, registered earlier, never run). The Windows
   C libraries have no on_exit, and their atexit functions get no status.
   So this file defines exit: it keeps the status, then runs the C
   library's exit-time functions and writes its streams (_cexit, as the
   DLL's own exit does) and ends the process with that status. The image's
   objects call exit by its plain name and the linker takes this
   definition, an object, before any import library; nothing may import
   the DLL's exit (__imp__exit), whose import library member would then
   define exit a second time. Each on_exit registration takes one of
   PORT_ON_EXIT_PLACES places, each a function registered with the C
   library's atexit, so it runs in its turn among the atexit functions, as
   on Linux, and gets the kept status (main's result when main returns).

   A timed run: with HALO2_PORT_WINDOWS_SECONDS set to a number of
   seconds, the start-up says on the standard error when it calls main,
   and a thread ends the program with status 5 after that many seconds,
   saying so. port/probe.py's Wine runs use it: the probe never stops a
   Wine process, the program ends itself.

   Every Windows call here is one whose name the game does not use, so no
   import clashes with the runtime's own names (host_windows.h). Plain C;
   only the compiler's own headers. Built only for Windows. */

#ifdef _WIN32

#include <stddef.h>

#define PORT_IMPORT __declspec(dllimport)

/* ---- the C library's calls (both DLLs export these) ---- */

int __cdecl atexit(void (__cdecl *function)(void));
void __cdecl _cexit(void);
int __cdecl _flushall(void);
char *__cdecl getenv(const char *name);
long __cdecl strtol(const char *text, char **end, int base);
int __cdecl _write(int handle, const void *data, unsigned int size);
unsigned long __cdecl _beginthread(void (__cdecl *routine)(void *), unsigned int stack_size, void *argument);

/* ---- the system's (kernel32.dll, winmm.dll; standard calls) ---- */

PORT_IMPORT __declspec(noreturn) void __stdcall ExitProcess(unsigned int status);
PORT_IMPORT void *__stdcall SetUnhandledExceptionFilter(long (__stdcall *filter)(void *information));
PORT_IMPORT unsigned long __stdcall SleepEx(unsigned long milliseconds, int alertable);
PORT_IMPORT unsigned int __stdcall timeBeginPeriod(unsigned int milliseconds);

/* the image's own first byte, its PE header behind it (the linker's) */
extern char __ImageBase[];

/* ---- the C library DLL's own start: start_msvcrt.c or start_ucrtbase.c ---- */

/* has the DLL make the program's arguments and environment; 0, or -1 when
   it could not */
int __cdecl port_windows_c_library_start(int *argc, char ***argv, char ***environment);

/* ---- main ---- */

/* the C function main; a main under the plain symbol "main" stands in for
   it when the image defines no _main */
int __cdecl main(int argc, char **argv, char **environment);
#pragma comment(linker, "/alternatename:_main=main")

/* ---- the C++ initializers: the two markers ---- */

typedef void (__cdecl *port_initializer)(void);
#pragma section(".CRT$XCA", read)
#pragma section(".CRT$XCZ", read)
__declspec(allocate(".CRT$XCA")) __attribute__((used))
static const port_initializer port_first_initializer = 0;
__declspec(allocate(".CRT$XCZ")) __attribute__((used))
static const port_initializer port_last_initializer = 0;

/* ---- text to the standard error, without the C library's print calls
   (ucrtbase.dll exports none of the old ones; its own are inline in
   Microsoft's headers) ---- */

static void port_say(const char *text)
{
	size_t length = 0;
	while (text[length])
		length++;
	_write(2, text, (unsigned int)length);
}

/* "0x" and eight hex digits at text */
static char *port_hex(char *text, unsigned long value)
{
	int i;
	*text++ = '0';
	*text++ = 'x';
	for (i = 28; i >= 0; i -= 4)
		*text++ = "0123456789abcdef"[(value >> i) & 15];
	return text;
}

static char *port_text(char *at, const char *text)
{
	while (*text)
		*at++ = *text++;
	return at;
}

/* ---- 1. the crash filter ---- */

static long __stdcall port_crashed(void *information)
{
	/* EXCEPTION_POINTERS: the record (its code at offset 0, its address
	   at 12, its word count at 16 and, for an access violation, whether
	   it wrote at 20 and the address it reached for at 24) and the
	   context (x86: the stack pointer at 0xc4) */
	unsigned long *record = ((unsigned long **)information)[0];
	unsigned char *context = ((unsigned char **)information)[1];
	unsigned long *stack = *(unsigned long **)(context + 0xc4);
	/* the image's size, from its PE header (SizeOfImage) */
	unsigned long base = (unsigned long)__ImageBase;
	unsigned long size = *(unsigned long *)(__ImageBase + *(unsigned long *)(__ImageBase + 0x3c) + 80);
	/* the faulting thread's stack (the filter runs on that thread): its
	   top and its lowest committed address, from the thread information
	   block (NT_TIB: StackBase at 4, StackLimit at 8). The scan below stays
	   inside it, so a crash near the top of a stack, or with the stack
	   pointer itself bad, does not fault again in here */
	unsigned long stack_upper, stack_limit;
	char text[600], *at = text;
	int found = 0, i;
	__asm__ volatile("movl %%fs:4, %0" : "=r"(stack_upper));
	__asm__ volatile("movl %%fs:8, %0" : "=r"(stack_limit));
	at = port_text(at, "port windows: crash: exception ");
	at = port_hex(at, record[0]);
	at = port_text(at, " at ");
	at = port_hex(at, record[3]);
	at = port_text(at, " (image base ");
	at = port_hex(at, base);
	at = port_text(at, ")");
	if (record[0] == 0xc0000005ul && record[4] >= 2)
	{
		at = port_text(at, record[5] ? "; writing " : "; reading ");
		at = port_hex(at, record[6]);
	}
	/* words on the stack that point into the image: the callers, most
	   recent first, when the crash is in a system DLL (some may be stale) */
	if ((unsigned long)stack < stack_limit || (unsigned long)stack >= stack_upper)
		stack = 0;
	for (i = 0; stack && i < 4096 && found < 8 && (unsigned long)&stack[i] < stack_upper; i++)
	{
		unsigned long word = stack[i];
		if (word > base + 0x1000 && word < base + size)
		{
			at = port_text(at, found ? " " : "; stack: ");
			at = port_hex(at, word);
			found++;
		}
	}
	*at = 0;
	port_say(text);
	port_say("\n");
	ExitProcess(3);
}

/* ---- exit and on_exit ---- */

static volatile int port_exit_status;

void __cdecl exit(int status)
{
	port_exit_status = status;
	_cexit();
	_flushall();
	ExitProcess((unsigned int)status);
}

typedef void (__cdecl *port_on_exit_function)(int status, void *data);

#define PORT_ON_EXIT_PLACES 4

static struct
{
	port_on_exit_function function;
	void *data;
} port_on_exit_places[PORT_ON_EXIT_PLACES];
static int port_on_exit_used;

static void port_on_exit_call(int place)
{
	port_on_exit_places[place].function(port_exit_status, port_on_exit_places[place].data);
}

static void __cdecl port_on_exit_0(void) { port_on_exit_call(0); }
static void __cdecl port_on_exit_1(void) { port_on_exit_call(1); }
static void __cdecl port_on_exit_2(void) { port_on_exit_call(2); }
static void __cdecl port_on_exit_3(void) { port_on_exit_call(3); }

static void (__cdecl *const port_on_exit_runners[PORT_ON_EXIT_PLACES])(void) = {
	port_on_exit_0, port_on_exit_1, port_on_exit_2, port_on_exit_3
};

/* 0, or -1 when the function is null or every place is taken */
int __cdecl on_exit(port_on_exit_function function, void *data)
{
	int place;
	if (!function)
		return -1;
	place = __atomic_fetch_add(&port_on_exit_used, 1, __ATOMIC_SEQ_CST);
	if (place >= PORT_ON_EXIT_PLACES)
		return -1;
	port_on_exit_places[place].function = function;
	port_on_exit_places[place].data = data;
	return atexit(port_on_exit_runners[place]) == 0 ? 0 : -1;
}

/* ---- a timed run ---- */

static void __cdecl port_watchdog(void *seconds)
{
	char digits[12], *at = digits + sizeof(digits);
	unsigned long left = (unsigned long)(size_t)seconds;
	SleepEx((unsigned long)(size_t)seconds * 1000u, 0);
	*--at = 0;
	do
		*--at = (char)('0' + left % 10);
	while ((left /= 10) != 0);
	port_say("port windows: still running after ");
	port_say(at);
	port_say(" s; the program ends itself\n");
	ExitProcess(5);
}

/* ---- the entry point ---- */

void __cdecl port_windows_start(void)
{
	const port_initializer *p;
	const char *limit;
	long seconds = 0;
	int argc = 0, status;
	char **argv = 0, **environment = 0;

	SetUnhandledExceptionFilter(port_crashed);
	timeBeginPeriod(1);
	if (port_windows_c_library_start(&argc, &argv, &environment) != 0)
	{
		port_say("port windows: the C library could not make the program's arguments\n");
		ExitProcess(255);
	}
	limit = getenv("HALO2_PORT_WINDOWS_SECONDS");
	if (limit)
		seconds = strtol(limit, 0, 10);
	if (seconds > 0)
		_beginthread(port_watchdog, 0, (void *)(size_t)seconds);
	for (p = &port_first_initializer + 1; p < &port_last_initializer; p++)
		if (*p)
			(*p)();
	if (seconds > 0)
		port_say("port windows: start-up done; calling main\n");
	status = main(argc, argv, environment);
	_flushall();
	exit(status);
}

#endif
