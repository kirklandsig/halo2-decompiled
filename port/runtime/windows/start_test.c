/* port/runtime/windows/start_test.c: the test of the port's Windows
   start-up (start.c, with start_msvcrt.c or start_ucrtbase.c). A plain C
   program that port/runtime/test.py --windows --wine links with the
   start-up for each C library DLL and runs under Wine, once for each mode
   (HALO2_PORT_TEST_MODE), with the arguments "first" and "two words" and
   HALO2_PORT_TEST_VALUE=start in its environment. It prints one line per
   check ("ok ..." or "FAIL ...") and one line per exit-time function
   ("exit-time ..."); test.py checks the lines, their order and the exit
   status:

   - no mode: the static constructors ran before main, in their priority
     order (101, 102, then the rest), and the first of them already saw
     the environment; main got the arguments and the environment; on_exit
     refuses a null function; the C library DLL the program is linked
     against (HALO2_PORT_TEST_LIBRARY, which test.py sets) is named and,
     for ucrtbase.dll, holds the start-up's abort setting: no fault
     reported to the system (port_library_checks below). Then main
     registers an atexit function (as the game's static destructors are
     registered, before), an on_exit
     function and another atexit function (as the port's own are, after),
     and calls exit(7): the later atexit function runs first, then the
     on_exit function with status 7 and its data, then the earlier one,
     and the program ends with status 7;
   - "return": main registers an on_exit function and returns 9, which the
     function gets and the program ends with;
   - "end": as port/link/start.cpp ends a run: the on_exit function writes
     the streams and ends the process at once with the status (_exit), so
     the atexit function registered after it runs, the one before it does
     not, and the status is exit's, 5;
   - "places": four on_exit functions are taken, a fifth refused (-1); at
     exit(0) the four run, the last registered first;
   - "crash": a write to address 16: the crash filter's line and status 3;
   - "crash-thread": the same on a thread of its own, whose stack ends a
     few words above the crash, so the filter's scan of the stack must stop
     at the stack's top (as the main thread's under Windows);
   - "crash-deep": the write four calls below main, each call with 20 KB
     of zeroed variables: the report names the five callers (the three
     functions above the one that crashed, main and the start-up), which
     lie further up the stack than the first 4096 words;
   - "overflow": main calls a function that calls itself, each call with
     1,000 bytes of variables, until the main thread's stack is gone: the
     crash filter's line for the exception 0xc00000fd, with its twelve
     callers, written once (by the filter's own thread, in the room the
     start-up keeps at the stack's bottom), and status 3;
   - "abort": the C library's abort ends the program with status 3;
   - "timed" (with HALO2_PORT_WINDOWS_SECONDS=1): main registers its
     exit-time functions and sleeps 30 s; the start-up says it calls main,
     and after 1 s says where the main thread is and ends the program
     through exit: the functions run, on a thread that is not the main
     one, on_exit gets 5, and the program ends with 5;
   - "timed-hang": the same, but an exit-time function does not finish (it
     sleeps 30 s): the start-up's fallback ends the process with 5 a few
     seconds later, and the function's last line is never written;
   - "timed-threads": as "timed", with a thread of the test's waiting
     (it sleeps 30 s) with the word 0x7e57c0de on its stack, a few words
     above its stack pointer: at the limit the start-up lists every thread
     but its own, the main thread among them, each with its instruction
     and stack pointers, its stack's top and its words (256 unless
     HALO2_PORT_WINDOWS_STACK_WORDS says), and one line holds the word;
     test.py checks the lines' form and count;
   - "timed-words": the same with HALO2_PORT_WINDOWS_STACK_WORDS=3: no
     thread's line gives more than 3 words, the main thread's exactly 3;
   - "timed-return" (with HALO2_PORT_WINDOWS_SECONDS=30): main returns 3 at
     once, while the time limit's thread waits: the program ends with 3
     and nothing about the limit is said;
   - "two-exits": a thread calls exit(11), and one of its exit-time
     functions takes 0.3 s; the main thread calls exit(12) meanwhile. One
     thread ends the program: the slow function finishes, the on_exit
     function that runs after it still gets 11, and the status is 11;
   - "exit-in-exit": an exit-time function calls exit(13) itself: the
     program ends with 13 and does not wait for itself;
   - "interrupt": main registers its exit-time functions, says it waits,
     and sleeps; test.py types Ctrl+C at the program's console. The
     start-up's handler says so on the standard error and ends the
     program through exit: the functions run, on a thread that is neither
     the main one nor the event's, on_exit gets the status Windows gives
     a program ended by Ctrl+C (0xc000013a, printed as -1073741510), and
     the program ends with it;
   - "interrupt-hang": the same, but an exit-time function does not finish
     (it sleeps 30 s); test.py types Ctrl+C a second time, which ends the
     process there and then: the function's last line is never written;
   - "interrupt-main": Ctrl+C typed while an exit-time function of the main
     thread's own exit(14) is running (1.5 s): the handler's exit waits for
     the first one, so the function finishes, on_exit gets 14 and the
     status is 14;
   - "host-interrupt": main registers its exit-time functions and calls
     port_host_interrupt twice: the program ends as after Ctrl+C (the
     functions on another thread, on_exit gets 0xc000013a, that status),
     with the interrupt's line once on the standard error;
   - "break" and "close": a thread of the test's calls the system's own
     routine for a console event (kernel32.dll's export, the code the
     system's event thread runs: it calls the program's handlers) with
     event 1, Ctrl+Break, or 2, the console window closed. The handler
     names the event; after Ctrl+Break the exit-time functions run on
     another thread, as after Ctrl+C; after the close they run on the
     event's own thread, since the system ends the process when the
     handler returns.

   Built a second time with PORT_TEST_PLAIN_MAIN, which gives main the
   plain symbol "main" (as port/link/start.cpp does) in place of the C
   name _main: the start-up takes it through its alternate name, and the
   checks are the same. Built only for Windows. */

#ifdef _WIN32

int __cdecl printf(const char *format, ...);
char *__cdecl getenv(const char *name);
int __cdecl strcmp(const char *a, const char *b);
void __cdecl exit(int status);
void __cdecl _exit(int status);
void __cdecl abort(void);
int __cdecl atexit(void (__cdecl *function)(void));
int __cdecl _flushall(void);
int __cdecl on_exit(void (__cdecl *function)(int status, void *data), void *data);
__declspec(dllimport) unsigned long __stdcall SleepEx(unsigned long milliseconds, int alertable);
unsigned long __cdecl _beginthread(void (__cdecl *routine)(void *), unsigned int stack_size, void *argument);
__declspec(dllimport) void *__stdcall LoadLibraryA(const char *name);
__declspec(dllimport) void *__stdcall GetProcAddress(void *library, const char *name);
void *__cdecl memset(void *data, int value, unsigned int size);
/* the start-up's own (start.c; port/runtime/host_faults.h) */
void __cdecl port_host_interrupt(void);

static int port_failures;

static void port_check(int good, const char *what)
{
	printf("%s %s\n", good ? "ok" : "FAIL", what);
	if (!good)
		port_failures++;
}

/* ---- the static constructors: the order they ran in ---- */

static int port_order[8], port_ran;
static int port_saw_environment;

__attribute__((constructor(101))) static void port_first(void)
{
	const char *value = getenv("HALO2_PORT_TEST_VALUE");
	port_saw_environment = value && strcmp(value, "start") == 0;
	port_order[port_ran++] = 101;
}

__attribute__((constructor(102))) static void port_second(void)
{
	port_order[port_ran++] = 102;
}

__attribute__((constructor)) static void port_plain(void)
{
	port_order[port_ran++] = 65535;
}

/* ---- exit-time functions ---- */

static int port_marker;

static void __cdecl port_before(void)
{
	printf("exit-time atexit registered before on_exit\n");
}

static void __cdecl port_after(void)
{
	printf("exit-time atexit registered after on_exit\n");
}

static void __cdecl port_on_exit(int status, void *data)
{
	printf("exit-time on_exit status %d data %s\n", status, data == &port_marker ? "ok" : "wrong");
}

static void __cdecl port_end(int status, void *data)
{
	printf("exit-time end status %d data %s\n", status, data == &port_marker ? "ok" : "wrong");
	_flushall();
	_exit(status);
}

/* ---- two threads in exit, and the console's events ---- */

/* the calling thread's id, from its thread information block */
static unsigned long port_thread(void)
{
	unsigned long id;
	__asm__ volatile("movl %%fs:0x24, %0" : "=r"(id));
	return id;
}

static unsigned long port_main_thread, port_event_thread;

static void __cdecl port_where(void)
{
	unsigned long id = port_thread();
	printf("exit-time thread: %s\n", id == port_main_thread ? "main" : id == port_event_thread ? "the event's" : "another");
}

static void __cdecl port_slow(void)
{
	printf("exit-time slow function begins\n");
	_flushall();
	SleepEx(300, 0);
	printf("exit-time slow function done\n");
	_flushall();
}

static void __cdecl port_exit_11(void *argument)
{
	(void)argument;
	exit(11);
}

static void __cdecl port_exits_again(void)
{
	printf("exit-time function calls exit\n");
	_flushall();
	exit(13);
}

/* does not finish in the test's time */
static void __cdecl port_hangs(void)
{
	printf("exit-time function begins and does not finish\n");
	_flushall();
	SleepEx(30000, 0);
	printf("exit-time function done\n");
	_flushall();
}

/* still running when test.py's Ctrl+C comes */
static void __cdecl port_waits(void)
{
	printf("exit-time function waits for Ctrl+C\n");
	_flushall();
	SleepEx(1500, 0);
	printf("exit-time function done\n");
	_flushall();
}

/* the system's routine for a console event, called as the system's event
   thread calls it */
static void __cdecl port_event(void *event)
{
	static const char *const libraries[2] = {"kernel32.dll", "kernelbase.dll"};
	unsigned long (__stdcall *routine)(void *event) = 0;
	int i;
	port_event_thread = port_thread();
	for (i = 0; i < 2 && !routine; i++)
	{
		void *library = LoadLibraryA(libraries[i]);
		if (library)
			routine = (unsigned long (__stdcall *)(void *))GetProcAddress(library, "CtrlRoutine");
	}
	if (!routine)
	{
		printf("FAIL the system's routine for a console event was not found\n");
		_flushall();
		return;
	}
	routine(event);
	printf("the system's routine returned\n");
	_flushall();
}

static int port_places[5];

static void __cdecl port_place(int status, void *data)
{
	printf("exit-time place %d status %d\n", (int)((int *)data - port_places), status);
}

/* ---- what the C library DLL holds of the start-up's settings ---- */

/* With ucrtbase.dll the start-up has abort report no fault to the system
   (start_ucrtbase.c). The DLL says what it holds: _set_abort_behavior
   with a mask of 0 changes nothing and returns the setting (bit 1: write
   the abort message, bit 2: report a fault). The DLL is the one test.py
   names in HALO2_PORT_TEST_LIBRARY (Wine's own DLLs may load the other
   one into the process too), found with LoadLibraryA, which gives an
   already loaded DLL's handle: the image imports it, so it is loaded
   before the start-up runs (the test imports only calls that the
   runtime's files import too, whose import library names carry their
   argument bytes). Wine's DLL keeps the setting as Microsoft's does, so
   a start-up that left the call out fails here; what Microsoft's abort
   then does is for a run on Windows. msvcrt.dll has no such setting, and
   neither DLL of Wine's says what kind of program it holds (both
   _query_app_type and __get_app_type end the program there as calls
   Wine does not have): test.py's trace of the start-up's calls covers
   the rest */
static void port_library_checks(void)
{
	const char *name = getenv("HALO2_PORT_TEST_LIBRARY");
	void *library;
	unsigned int (__cdecl *abort_behavior)(unsigned int flags, unsigned int mask);
	unsigned int setting;
	if (!name)
	{
		printf("no HALO2_PORT_TEST_LIBRARY: the C library's setting not checked\n");
		return;
	}
	printf("the C library: %s.dll\n", name);
	if (strcmp(name, "ucrtbase") != 0)
		return;
	library = LoadLibraryA("ucrtbase.dll");
	abort_behavior = library ? (unsigned int (__cdecl *)(unsigned int, unsigned int))GetProcAddress(library,
		"_set_abort_behavior") : 0;
	port_check(abort_behavior != 0, "ucrtbase.dll has _set_abort_behavior");
	if (!abort_behavior)
		return;
	setting = abort_behavior(0, 0);
	port_check((setting & 2) == 0, "ucrtbase.dll's abort reports no fault to the system");
	port_check((setting & 1) != 0, "ucrtbase.dll's abort still writes its message");
}

/* ---- a crash on a thread of its own ---- */

static void __cdecl port_crash_thread(void *argument)
{
	*(volatile int *)16 = argument != 0;
}

/* ---- a thread waiting with a known word on its stack (timed-threads) ---- */

static volatile int port_marked_ready;

static void __cdecl port_marked_thread(void *argument)
{
	volatile unsigned long marked[4];
	marked[0] = 0x7e57c0deul;
	marked[1] = 0x7e57c0deul;
	marked[2] = (unsigned long)argument;
	marked[3] = 0;
	port_marked_ready = 1;
	SleepEx(30000, 0);
	marked[3] = marked[0];
}

/* ---- a crash deep in calls with large frames ---- */

/* each level keeps 20 KB of zeroed variables below its caller's return
   address, and uses its callee's result (no tail call) */
__attribute__((noinline)) static int port_deep(int level)
{
	volatile char room[20000];
	memset((void *)room, 0, sizeof(room));
	if (level == 0)
	{
		*(volatile int *)16 = 1;
		return room[0];
	}
	return port_deep(level - 1) + room[level];
}

/* ---- a stack overflow ---- */

static volatile int port_overflow_never;

/* each call keeps 1,000 bytes of variables and uses its callee's result
   (no tail call), until the stack is gone */
__attribute__((noinline)) static int port_overflow(int level)
{
	volatile char room[1000];
	room[0] = (char)level;
	room[999] = (char)level;
	if (port_overflow_never)
		return room[0];
	return port_overflow(level + 1) + room[999];
}

/* ---- main ---- */

#ifdef PORT_TEST_PLAIN_MAIN
int __cdecl port_test_main(int argc, char **argv, char **environment) __asm__("main");
int __cdecl port_test_main(int argc, char **argv, char **environment)
#else
int __cdecl main(int argc, char **argv, char **environment)
#endif
{
	const char *mode = getenv("HALO2_PORT_TEST_MODE");
	int i, found = 0;
	if (!mode)
		mode = "";
	if (strcmp(mode, "crash") == 0)
	{
		_flushall();
		*(volatile int *)16 = 1;
		return 1;
	}
	if (strcmp(mode, "crash-thread") == 0)
	{
		_flushall();
		_beginthread(port_crash_thread, 0, 0);
		SleepEx(30000, 0);
		return 1;
	}
	if (strcmp(mode, "crash-deep") == 0)
	{
		_flushall();
		/* the result used here, so main's call is no tail call */
		return port_deep(3) + 1;
	}
	if (strcmp(mode, "overflow") == 0)
	{
		_flushall();
		return port_overflow(0);
	}
	if (strcmp(mode, "abort") == 0)
		abort();
	if (strcmp(mode, "timed-return") == 0)
		return 3;
	port_main_thread = port_thread();
	if (strcmp(mode, "timed-threads") == 0 || strcmp(mode, "timed-words") == 0)
	{
		int waited;
		_beginthread(port_marked_thread, 0, 0);
		for (waited = 0; waited < 2000 && !port_marked_ready; waited++)
			SleepEx(1, 0);
		port_check(port_marked_ready, "the marked thread waits");
		mode = "timed";
	}
	if (strcmp(mode, "timed") == 0 || strcmp(mode, "timed-hang") == 0)
	{
		atexit(port_before);
		port_check(on_exit(port_on_exit, &port_marker) == 0, "on_exit takes a function");
		atexit(strcmp(mode, "timed-hang") == 0 ? port_hangs : port_after);
		atexit(port_where);
		_flushall();
		SleepEx(30000, 0);
		printf("the time limit did not come\n");
		return 1;
	}
	if (strcmp(mode, "host-interrupt") == 0)
	{
		atexit(port_before);
		port_check(on_exit(port_on_exit, &port_marker) == 0, "on_exit takes a function");
		atexit(port_after);
		atexit(port_where);
		_flushall();
		port_host_interrupt();
		port_host_interrupt();
		SleepEx(20000, 0);
		printf("no end came\n");
		return 1;
	}
	if (strcmp(mode, "two-exits") == 0)
	{
		port_check(on_exit(port_on_exit, &port_marker) == 0, "on_exit takes a function");
		atexit(port_slow);
		_flushall();
		_beginthread(port_exit_11, 0, 0);
		SleepEx(100, 0);
		exit(12);
	}
	if (strcmp(mode, "exit-in-exit") == 0)
	{
		atexit(port_exits_again);
		exit(1);
	}
	if (strcmp(mode, "interrupt") == 0 || strcmp(mode, "interrupt-hang") == 0 || strcmp(mode, "break") == 0 ||
		strcmp(mode, "close") == 0)
	{
		atexit(port_before);
		port_check(on_exit(port_on_exit, &port_marker) == 0, "on_exit takes a function");
		atexit(strcmp(mode, "interrupt-hang") == 0 ? port_hangs : port_after);
		atexit(port_where);
		if (mode[0] == 'i')
			printf("waiting for Ctrl+C\n");
		_flushall();
		if (mode[0] != 'i')
			_beginthread(port_event, 0, (void *)(mode[0] == 'b' ? 1 : 2));
		SleepEx(20000, 0);
		printf("no event came\n");
		return 1;
	}
	if (strcmp(mode, "interrupt-main") == 0)
	{
		port_check(on_exit(port_on_exit, &port_marker) == 0, "on_exit takes a function");
		atexit(port_waits);
		exit(14);
	}
	if (strcmp(mode, "return") == 0)
	{
		port_check(on_exit(port_on_exit, &port_marker) == 0, "on_exit takes a function");
		return 9;
	}
	if (strcmp(mode, "end") == 0)
	{
		atexit(port_before);
		port_check(on_exit(port_end, &port_marker) == 0, "on_exit takes a function");
		atexit(port_after);
		exit(5);
	}
	if (strcmp(mode, "places") == 0)
	{
		for (i = 0; i < 4; i++)
			port_check(on_exit(port_place, &port_places[i]) == 0, "on_exit takes a function");
		port_check(on_exit(port_place, &port_places[4]) == -1, "on_exit refuses a fifth function");
		exit(0);
	}

	port_check(port_ran == 3 && port_order[0] == 101 && port_order[1] == 102 && port_order[2] == 65535,
		"the static constructors ran before main, by priority");
	port_check(port_saw_environment, "the first constructor saw the environment");
	port_check(argc == 3, "argc is 3");
	port_check(argc == 3 && argv && argv[1] && strcmp(argv[1], "first") == 0, "argv[1] is the first argument");
	port_check(argc == 3 && argv && argv[2] && strcmp(argv[2], "two words") == 0,
		"argv[2] is the quoted argument, whole");
	port_check(argc == 3 && argv && argv[3] == 0, "argv ends with a null");
	for (i = 0; environment && environment[i]; i++)
		if (strcmp(environment[i], "HALO2_PORT_TEST_VALUE=start") == 0)
			found = 1;
	port_check(found, "main's environment has the test's variable");
	port_check(on_exit(0, 0) == -1, "on_exit refuses a null function");
	port_library_checks();
	atexit(port_before);
	port_check(on_exit(port_on_exit, &port_marker) == 0, "on_exit takes a function");
	atexit(port_after);
	printf("checks failed: %d\n", port_failures);
	exit(7);
}

#endif
