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
      stops the gamepads' motors (below) and ends the program with status
      3 (rather than starting a debugger or the system's error window);
   2. asks for the system timer's 1 ms period (winmm.dll's
      timeBeginPeriod): the runtime's sleeps are Windows sleeps, which
      otherwise end only on the timer's default period of about 15.6 ms,
      so a sleep to the next 60 Hz frame (16.7 ms) would take two periods,
      31 ms. The system drops the request when the program ends;
   3. has the C library DLL make the program's arguments and environment
      (the DLL's own file, port_windows_c_library_start);
   4. sets a handler for the console's events (Ctrl+C and the others,
      below), so the program ends through exit when one comes;
   5. runs the C++ initializers, the static constructors, that clang lists
      in the .CRT$XC sections (constructors with a priority in .CRT$XCA
      and a number, the rest in .CRT$XCU), between the two markers below:
      the linker sorts the .CRT$XC sections by the text after the $;
   6. calls main with the arguments and the environment. That is the C
      function main (symbol _main); a main under the plain symbol "main",
      as port/link/start.cpp names its own so that ELF builds of every
      target find it, is taken when no _main is defined (the linker's
      alternate name below);
   7. writes out the C library's buffered streams (_flushall) and calls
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
   Only one thread ends the program: a thread that calls exit while
   another is already in it waits there until the process ends (the C
   library would give the second an empty list at once, and it would end
   the process while the first one's exit-time functions were still
   running).

   Ctrl+C. By the system's default a console program ends at once on
   Ctrl+C, Ctrl+Break, the console window's closing, a log-off or a
   shutdown: no exit-time function runs, so the gamepads' motors would be
   left running (the runtime stops them at exit), the sound output's file
   unfinished. The start-up's handler says which event came on the
   standard error and ends the program through exit, with the status the
   system's default gives (0xc000013a). The system calls a handler on a
   thread it makes for the event and holds the next event back until the
   handler returns. So for Ctrl+C and Ctrl+Break the handler starts a
   thread of the program's own to call exit and returns at once: a second
   press then reaches the handler again, which leaves it to the system's
   default, and the process ends there and then (the way out when an
   exit-time function never finishes). For the other events the system
   ends the process as soon as the handler returns, and after a few
   seconds whatever it does, so exit runs on the event's own thread. The
   game's threads keep running while the exit-time functions run, as they
   do when a thread of the game's calls exit.

   A timed run: with HALO2_PORT_WINDOWS_SECONDS set to a number of
   seconds, the start-up says on the standard error when it calls main,
   and a thread ends the program with status 5 after that many seconds,
   saying so. port/probe.py's Wine runs use it: the probe never stops a
   Wine process, the program ends itself.

   The gamepads' motors. The runtime stops them at exit (an exit-time
   function, input.c), and a host may leave a gamepad's motors running
   after the program that started them has ended. The crash report and
   the time limit end the program with no exit-time function, so each
   stops them itself first, through the gamepad backend's
   port_windows_gamepads_motors_off (gamepad_windows.c), which takes no
   lock: the thread that crashed may hold one. The name is a weak one
   here, so an image without the backend (the start-up's own test, the
   compiler layer's runtime test) links and has nothing to stop. Not
   after a stack overflow: the filter then runs on what is left of the
   stack, and only writes its line.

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
PORT_IMPORT int __stdcall SetConsoleCtrlHandler(int (__stdcall *handler)(unsigned long event), int add);
PORT_IMPORT void *__stdcall OpenThread(unsigned long access, int inherit, unsigned long id);
/* ntdll.dll's wait and close: the usual ones are names the game uses */
PORT_IMPORT long __stdcall NtWaitForSingleObject(void *handle, unsigned char alertable, const long long *timeout);
PORT_IMPORT long __stdcall NtClose(void *handle);
PORT_IMPORT unsigned int __stdcall timeBeginPeriod(unsigned int milliseconds);

/* ---- the gamepad backend's motor stop (port/runtime/gamepad_windows.c;
   host_input.h): a weak name, null in an image without the backend ---- */

void __cdecl port_windows_gamepads_motors_off(void) __attribute__((weak));

static void port_motors_off(void)
{
	if (port_windows_gamepads_motors_off)
		port_windows_gamepads_motors_off();
}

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
	/* the motors, but not after a stack overflow (0xc00000fd) */
	if (record[0] != 0xc00000fdul)
		port_motors_off();
	ExitProcess(3);
}

/* ---- exit and on_exit ---- */

static volatile int port_exit_status;

/* the calling thread's id, from its thread information block (the
   system's call for it is a name the game uses) */
static unsigned long port_thread_id(void)
{
	unsigned long id;
	__asm__ volatile("movl %%fs:0x24, %0" : "=r"(id));
	return id;
}

/* the thread that is ending the program; 0 while none is */
static volatile unsigned long port_exit_thread;

void __cdecl exit(int status)
{
	unsigned long me = port_thread_id(), first = 0;
	/* one thread ends the program. Another that calls exit meanwhile (the
	   main thread returning from main while a console event's thread runs
	   the exit-time functions, or the other way round) waits here for the
	   process to end: the C library would hand it an empty list at once,
	   and it would end the process under the first one's exit-time
	   functions. An exit-time function that calls exit itself goes on */
	if (!__atomic_compare_exchange_n(&port_exit_thread, &first, me, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST) && first != me)
		for (;;)
			SleepEx(0xfffffffful, 0);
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

/* ---- 4. Ctrl+C and the console's other events ---- */

/* the status the system's default handler ends a program with */
#define PORT_STATUS_CONSOLE_EVENT 0xc000013aul

static volatile int port_console_events;

/* the thread that ends the program after Ctrl+C or Ctrl+Break. It first
   waits, a second at most, until the event's thread is gone (the handler
   has returned by then). Under Wine a process that exits while one of its
   threads is in its last steps can end with status 0 in place of its own:
   without the wait 30 of 900 such runs did, with sixteen running at once,
   and none of 900 with it */
static void __cdecl port_console_end(void *event_thread)
{
	if (event_thread)
	{
		long long second = -10000000; /* from now, in units of 100 ns */
		NtWaitForSingleObject(event_thread, 0, &second);
		NtClose(event_thread);
	}
	exit((int)PORT_STATUS_CONSOLE_EVENT);
}

/* The system calls this on a thread it makes for the event, with the list
   of handlers locked: until it returns, the next event's thread waits.
   Events: 0 Ctrl+C, 1 Ctrl+Break, 2 the console window closed, 5 the user
   logs off, 6 the system shuts down. */
static int __stdcall port_console_event(unsigned long event)
{
	char text[80], *at = text;
	if (__atomic_fetch_add(&port_console_events, 1, __ATOMIC_SEQ_CST) != 0)
		/* a second event while the first is still ending the program: the
		   system's own handler, which ends the process there and then */
		return 0;
	at = port_text(at, "port windows: ");
	at = port_text(at, event == 0 ? "Ctrl+C" : event == 1 ? "Ctrl+Break" : event == 2 ? "the console closed" :
		"the session ends");
	at = port_text(at, "; the program ends through exit\n");
	*at = 0;
	port_say(text);
	if (event <= 1)
	{
		/* Ctrl+C, Ctrl+Break: a thread of the program's own ends it, and
		   this one returns "handled", so a second press reaches the lines
		   above. The new thread gets a handle to this one (0x100000: the
		   right to wait for it) */
		void *self = OpenThread(0x00100000ul, 0, port_thread_id());
		if (_beginthread(port_console_end, 0, self) != (unsigned long)-1)
			return 1;
		if (self)
			NtClose(self);
	}
	/* the other events: the system ends the process when the handler
	   returns (and after a few seconds whatever it does), so the
	   exit-time functions run here, on the event's own thread */
	exit((int)PORT_STATUS_CONSOLE_EVENT);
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
	port_motors_off();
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
	SetConsoleCtrlHandler(port_console_event, 1);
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
