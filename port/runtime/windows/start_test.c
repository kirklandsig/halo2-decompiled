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
     reported to the system (port_library_checks below); a thread-local
     variable has its initial value on the main thread and on a second
     thread, each thread its own copy (the start-up's thread-local
     directory); the plain calls' code page is UTF-8 (the manifest) and no
     window comes up for a drive that is not ready. Then main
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
   - "graphics": the graphics backend's end (a stand-in here) runs before
     the exit-time function registered last, and the program ends with 18;
   - "places": four on_exit functions are taken, a fifth refused (-1); at
     exit(0) the four run, the last registered first;
   - "crash": a write to address 16: the crash filter's line, the threads'
     places after it (the main thread's, as the exception left it) and
     status 3;
   - "crash-thread": the same on a thread of its own, whose stack ends a
     few words above the crash, so the filter's scan of the stack must stop
     at the stack's top (as the main thread's under Windows); the threads'
     places begin with that thread, the main thread among the others;
   - "crash-threads": the main thread's crash with a thread of the test's
     waiting (the word 0x7e57c0de on its stack): after the crash line the
     start-up lists every thread, the main thread first with the fault's
     own instruction pointer, and one line holds the word; test.py checks
     the lines' form and count;
   - "crash-words": the same with HALO2_PORT_WINDOWS_STACK_WORDS=3: no
     line gives more than 3 words;
   - "crash-locked": the main thread takes the heap's lock and crashes:
     the list of threads cannot be made (it needs that lock), so after
     its time the start-up says the places were not done and ends the
     process, with the crash line written and status 3;
   - "crash-timed" (with HALO2_PORT_WINDOWS_SECONDS=1): the crash's report
     is being written when the time limit comes (the heap's lock is held,
     as in "crash-locked", so the report takes its whole time): the time
     limit says nothing and the crash ends the program, status 3;
   - "timed-crash" (with HALO2_PORT_WINDOWS_SECONDS=1): an exit-time
     function crashes after the time limit's list: the crash line alone,
     no second list, status 3;
   - "crash-data": main calls an address in its own data, which the system
     lets no one run: the report says "running" and gives that address;
   - "crash-deep": the write four calls below main, each call with 20 KB
     of zeroed variables: the report names the five callers (the three
     functions above the one that crashed, main and the start-up), which
     lie further up the stack than the first 4096 words;
   - "overflow": main calls a function that calls itself, each call with
     1,000 bytes of variables, until the main thread's stack is gone: the
     crash filter's line for the exception 0xc00000fd, with its twelve
     callers, written once (by the filter's own thread, in the room the
     start-up keeps at the stack's bottom), the threads' places after it,
     and status 3;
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
   - "request" (with HALO2_PORT_WINDOWS_PLACES_FILE naming a file): with
     the marked thread waiting, main makes that file twice, each time
     waiting until the start-up has removed it: the standard error then
     holds the threads' places twice, at request 1 and at request 2, each
     list whole, the main thread and the marked thread in each; main
     returns 0;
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

   - "exit-hang" and "window-hang": an exit-time function does not finish
     (it sleeps 30 s) after main's own exit(15), and after the program's
     own interrupt, the window's close: the start-up ends the process with
     the status it had after 15 s and says so;
   - "library-exit", "library-end", "library-window" and "library-crash": a
     library of the test's own (this file built with PORT_START_LIBRARY) is
     loaded whose last call says that it runs, as a graphics or sound
     driver's may that then waits for ever. The program ends by exit, by
     _exit in an exit-time function, by the window's close and by a crash:
     each with its status, and that call is never made;
   - "crash-library" and "crash-divide": a crash inside the C library DLL,
     and a division by zero: after every crash the report's last line says
     in words what it was and whose code it came in;
   - "play-crash", "play-status", "play-refused" and "play-fine": the
     program in the game's place behind the start file for a Windows PC
     (port/window/demo.py's play.cmd): it crashes, the system ends it with
     the status HALO2_PORT_TEST_STATUS gives, it says that the game cannot
     run and returns 2, or it returns 0. With HALO2_PORT_DATA_CHECK set it
     returns 0 at once, as the game's program does where nothing is wrong
     with the player's files; test.py reads what the start file says after
     each and which logs it keeps;
   - "window-open", "window-short", "window-deaf" and "window-stuck": main
     opens a window and serves it for 60 s (short: 15 s), then returns 21.
     Its close button ends the program as the game's window does
     (port_host_interrupt), or, in the last two, is not answered; in the
     last an exit-time function does not finish either. For the helper that runs
     the port's Windows programs for a set time (windows/run_program.py);
   - "new-threads": with HALO2_PORT_WINDOWS_NEW_THREADS=1, main prints its
     thread's id and the address of a word on its stack, starts a thread
     that does the same and ends, and waits for its end: test.py finds a
     line "new thread" for each (the main thread's marked so), each
     address inside the stack the line gives, and the second thread's
     "ended thread" line after its "new thread" line; the other runs have
     no such line (the setting unset).

   Built a second time with PORT_TEST_PLAIN_MAIN, which gives main the
   plain symbol "main" (as port/link/start.cpp does) in place of the C
   name _main: the start-up takes it through its alternate name, and the
   checks are the same. Built only for Windows. */

#ifdef _WIN32

#ifdef PORT_START_LIBRARY

/* the library of the "library-" modes, a DLL of its own with no C library:
   its last call (reason 0, with the process ending) says so on the
   program's standard error, which test.py looks for */
__declspec(dllimport) void *__stdcall GetStdHandle(unsigned long which);
__declspec(dllimport) long __stdcall NtWriteFile(void *file, void *event, void *routine, void *data, void *result,
	const void *bytes, unsigned long size, void *place, void *key);

int __stdcall port_start_library_entry(void *library, unsigned long reason, void *reserved)
{
	static const char line[] = "the library's last call\n";
	unsigned long result[2];
	(void)library;
	if (reason == 0 && reserved)
		NtWriteFile(GetStdHandle((unsigned long)-12), 0, 0, 0, result, line, sizeof(line) - 1, 0, 0);
	return 1;
}

#else

int __cdecl printf(const char *format, ...);
char *__cdecl getenv(const char *name);
int __cdecl strcmp(const char *a, const char *b);
int __cdecl strncmp(const char *a, const char *b, unsigned int size);
void *__cdecl memcpy(void *to, const void *from, unsigned int size);
void __cdecl exit(int status);
void __cdecl _exit(int status);
void __cdecl abort(void);
int __cdecl atexit(void (__cdecl *function)(void));
int __cdecl _flushall(void);
int __cdecl _access(const char *path, int mode);
int __cdecl _open(const char *path, int flags, ...);
int __cdecl _close(int handle);
int __cdecl on_exit(void (__cdecl *function)(int status, void *data), void *data);
__declspec(dllimport) unsigned long __stdcall SleepEx(unsigned long milliseconds, int alertable);
unsigned long __cdecl _beginthread(void (__cdecl *routine)(void *), unsigned int stack_size, void *argument);
unsigned long __cdecl _beginthreadex(void *security, unsigned int stack_size, unsigned int (__stdcall *routine)(void *),
	void *argument, unsigned int flags, unsigned int *id);
/* a thread's end waited for (new-threads): ntdll.dll's wait and close */
__declspec(dllimport) long __stdcall NtWaitForSingleObject(void *handle, unsigned char alertable,
	const long long *timeout);
__declspec(dllimport) long __stdcall NtClose(void *handle);
__declspec(dllimport) int __stdcall TerminateProcess(void *process, unsigned int status);
int __cdecl atoi(const char *text);
int __cdecl _write(int file, const void *bytes, unsigned int size);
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

/* the graphics backend's end, which start.c's exit calls first where the
   program has one: every run has this one, and "graphics" alone hears it */
static int port_graphics_heard;

void __cdecl port_vulkan_end(void)
{
	if (port_graphics_heard)
		printf("exit-time graphics ended\n");
}

static void __cdecl port_after_graphics(void)
{
	printf("exit-time atexit registered last\n");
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

/* ---- what the system holds of the start-up's settings: the manifest's
   code page and the error mode, asked of kernel32.dll by name ---- */

static void port_system_checks(void)
{
	void *library = LoadLibraryA("kernel32.dll");
	unsigned int (__stdcall *code_page)(void) = library ? (unsigned int (__stdcall *)(void))GetProcAddress(library,
		"GetACP") : 0;
	unsigned int (__stdcall *error_mode)(void) = library ? (unsigned int (__stdcall *)(void))GetProcAddress(library,
		"GetErrorMode") : 0;
	port_check(code_page && code_page() == 65001, "the plain calls' code page is UTF-8, as the manifest asks");
	port_check(error_mode && (error_mode() & 1), "no window comes up for a drive that is not ready");
}

/* ---- thread-local variables ---- */

static __thread volatile int port_local = 41;
static __thread volatile int port_local_zero;
static volatile int port_local_done, port_local_good;
static volatile int *volatile port_local_address;

static void __cdecl port_local_thread(void *argument)
{
	(void)argument;
	port_local_good = port_local == 41 && port_local_zero == 0;
	port_local = 7;
	port_local_zero = 9;
	port_local_address = &port_local;
	port_local_done = 1;
	/* and waits for the program's end: main exits soon after this, and
	   under Wine a process that exits while one of its threads is still
	   ending can lose its exit status (20 of 2,400 of these
	   runs ended with 0 in place of main's 7 while this thread returned
	   here) */
	for (;;)
		SleepEx(1000, 0);
}

static void port_local_checks(void)
{
	int waited;
	port_check(port_local == 41 && port_local_zero == 0,
		"thread-local variables have their initial values on the main thread");
	port_local = 5;
	port_local_zero = 6;
	_beginthread(port_local_thread, 0, 0);
	for (waited = 0; waited < 2000 && !port_local_done; waited++)
		SleepEx(1, 0);
	port_check(port_local_done && port_local_good, "a second thread's copies start from the initial values");
	port_check(port_local == 5 && port_local_zero == 6, "the main thread's copies keep what it wrote");
	port_check(port_local_address && port_local_address != &port_local, "each thread has a copy of its own");
}

/* ---- the heap's lock, held by the calling thread (crash-locked): the
   system's calls found by name, as the console event's routine is ---- */

static int port_lock_heap(void)
{
	void *library = LoadLibraryA("kernel32.dll");
	void *(__stdcall *process_heap)(void) = library ? (void *(__stdcall *)(void))GetProcAddress(library,
		"GetProcessHeap") : 0;
	int (__stdcall *heap_lock)(void *heap) = library ? (int (__stdcall *)(void *))GetProcAddress(library,
		"HeapLock") : 0;
	return process_heap && heap_lock && heap_lock(process_heap());
}

/* ---- an exit-time function that crashes (timed-crash) ---- */

static void __cdecl port_crashes_at_exit(void)
{
	printf("exit-time function crashes\n");
	_flushall();
	*(volatile int *)16 = 2;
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

/* ---- a thread that says where a word of its stack is, and ends
   (new-threads) ---- */

static volatile unsigned long port_new_word;

static unsigned int __stdcall port_new_thread(void *argument)
{
	volatile unsigned long word = 0x7e57c0deul;
	(void)argument;
	port_new_word = (unsigned long)&word;
	return word == 0x7e57c0deul ? 0 : 1;
}

/* ---- a call into data (crash-data) ---- */

/* a function's bytes ("return") in memory that is only read and written */
static volatile unsigned char port_no_code[16] = {0xc3, 0xc3, 0xc3, 0xc3};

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

/* ---- a window of the test's (window-open, -deaf, -stuck), by the
   system's calls found by name ---- */

struct port_window_class
{
	unsigned int style;
	long (__stdcall *procedure)(void *window, unsigned int message, unsigned int word, long data);
	int class_extra, window_extra;
	void *program, *icon, *cursor, *background;
	const char *menu, *name;
};

struct port_window_message
{
	void *window;
	unsigned int message, word;
	long data;
	unsigned long time;
	int x, y;
};

static long (__stdcall *port_window_rest)(void *window, unsigned int message, unsigned int word, long data);
static int port_window_deaf;

static long __stdcall port_window_procedure(void *window, unsigned int message, unsigned int word, long data)
{
	if (message != 0x0010)           /* its close button */
		return port_window_rest(window, message, word, data);
	printf("the window is asked to close\n");
	_flushall();
	if (!port_window_deaf)
		port_host_interrupt();
	return 0;
}

static int port_window_run(int deaf, int seconds)
{
	void *user = LoadLibraryA("user32.dll");
	unsigned short (__stdcall *add)(const struct port_window_class *) = 0;
	void *(__stdcall *create)(unsigned long, const char *, const char *, unsigned long, int, int, int, int, void *, void *,
		void *, void *) = 0;
	int (__stdcall *peek)(struct port_window_message *, void *, unsigned int, unsigned int, unsigned int) = 0;
	long (__stdcall *dispatch)(const struct port_window_message *) = 0;
	struct port_window_class one;
	struct port_window_message message;
	void *window;
	int turn;
	if (user)
	{
		add = (unsigned short (__stdcall *)(const struct port_window_class *))GetProcAddress(user, "RegisterClassA");
		create = (void *(__stdcall *)(unsigned long, const char *, const char *, unsigned long, int, int, int, int, void *,
			void *, void *, void *))GetProcAddress(user, "CreateWindowExA");
		peek = (int (__stdcall *)(struct port_window_message *, void *, unsigned int, unsigned int, unsigned int))GetProcAddress(
			user, "PeekMessageA");
		dispatch = (long (__stdcall *)(const struct port_window_message *))GetProcAddress(user, "DispatchMessageA");
		port_window_rest = (long (__stdcall *)(void *, unsigned int, unsigned int, long))GetProcAddress(user,
			"DefWindowProcA");
	}
	if (!add || !create || !peek || !dispatch || !port_window_rest)
		return 0;
	port_window_deaf = deaf;
	memset(&one, 0, sizeof(one));
	one.procedure = port_window_procedure;
	one.name = "port start-up test";
	add(&one);
	/* a visible window with a title and a close button */
	window = create(0, one.name, one.name, 0x10cf0000ul, 0, 0, 200, 100, 0, 0, 0, 0);
	port_check(window != 0, "the window is open");
	_flushall();
	for (turn = 0; window && turn < seconds * 100; turn++)
	{
		while (peek(&message, 0, 0, 0, 1))
			dispatch(&message);
		SleepEx(10, 0);
	}
	return window != 0;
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
	if (strcmp(mode, "crash-threads") == 0 || strcmp(mode, "crash-words") == 0)
	{
		int waited;
		_beginthread(port_marked_thread, 0, 0);
		for (waited = 0; waited < 2000 && !port_marked_ready; waited++)
			SleepEx(1, 0);
		port_check(port_marked_ready, "the marked thread waits");
		_flushall();
		*(volatile int *)16 = 1;
		return 1;
	}
	if (strcmp(mode, "crash-locked") == 0 || strcmp(mode, "crash-timed") == 0)
	{
		port_check(port_lock_heap(), "the main thread holds the heap's lock");
		_flushall();
		*(volatile int *)16 = 1;
		return 1;
	}
	if (strcmp(mode, "request") == 0)
	{
		const char *path = getenv("HALO2_PORT_WINDOWS_PLACES_FILE");
		int waited, request;
		_beginthread(port_marked_thread, 0, 0);
		for (waited = 0; waited < 2000 && !port_marked_ready; waited++)
			SleepEx(1, 0);
		port_check(port_marked_ready, "the marked thread waits");
		port_check(path && *path, "the request file is named");
		for (request = 1; path && *path && request <= 2; request++)
		{
			/* 0x0101: made if not there, for writing */
			int handle = _open(path, 0x0101, 0x0180);
			if (handle >= 0)
				_close(handle);
			for (waited = 0; waited < 500 && _access(path, 0) == 0; waited++)
				SleepEx(10, 0);
			printf("%s request %d: the file was made and the start-up removed it\n",
				handle >= 0 && _access(path, 0) != 0 ? "ok" : "FAIL", request);
		}
		_flushall();
		return 0;
	}
	if (strcmp(mode, "timed-crash") == 0)
	{
		atexit(port_crashes_at_exit);
		_flushall();
		SleepEx(30000, 0);
		printf("the time limit did not come\n");
		return 1;
	}
	if (strcmp(mode, "crash-library") == 0)
	{
		/* the C library DLL's own memset, not one of the compiler's */
		char name[40] = "";
		const char *library = getenv("HALO2_PORT_TEST_LIBRARY");
		void *(__cdecl *volatile fill)(void *, int, unsigned int);
		for (i = 0; library && library[i] && i < 30; i++)
			name[i] = library[i];
		memcpy(name + i, ".dll", 5);
		fill = (void *(__cdecl *)(void *, int, unsigned int))GetProcAddress(LoadLibraryA(name), "memset");
		_flushall();
		fill((void *)16, 1, 64);
		return 1;
	}
	if (strncmp(mode, "play-", 5) == 0)
	{
		static const char line[] = "port runtime: a place of the test's is taken: a stand-in's; the game cannot run without it.\n";
		const char *status = getenv("HALO2_PORT_TEST_STATUS");
		if (getenv("HALO2_PORT_DATA_CHECK"))
			return 0;
		if (strcmp(mode, "play-crash") == 0)
			*(volatile int *)16 = 1;
		if (strcmp(mode, "play-status") == 0 && status)
			TerminateProcess((void *)-1, (unsigned int)atoi(status));
		if (strcmp(mode, "play-refused") == 0)
		{
			_write(2, line, sizeof(line) - 1);
			return 2;
		}
		return 0;
	}
	if (strcmp(mode, "crash-divide") == 0)
	{
		volatile int none = 0;
		_flushall();
		return 5 / none;
	}
	if (strcmp(mode, "exit-hang") == 0)
	{
		port_check(on_exit(port_on_exit, &port_marker) == 0, "on_exit takes a function");
		atexit(port_hangs);
		exit(15);
	}
	if (strncmp(mode, "library-", 8) == 0)
		port_check(LoadLibraryA("port_start_library.dll") != 0, "the library is loaded");
	if (strcmp(mode, "library-crash") == 0)
	{
		_flushall();
		*(volatile int *)16 = 1;
		return 1;
	}
	if (strcmp(mode, "library-exit") == 0)
		exit(16);
	if (strcmp(mode, "library-end") == 0)
	{
		port_check(on_exit(port_end, &port_marker) == 0, "on_exit takes a function");
		exit(17);
	}
	if (strcmp(mode, "window-hang") == 0 || strcmp(mode, "library-window") == 0)
	{
		if (mode[0] == 'w')
			atexit(port_hangs);
		_flushall();
		port_host_interrupt();
		SleepEx(60000, 0);
		printf("no end came\n");
		return 1;
	}
	if (strcmp(mode, "window-open") == 0 || strcmp(mode, "window-short") == 0 || strcmp(mode, "window-deaf") == 0 ||
		strcmp(mode, "window-stuck") == 0)
	{
		if (strcmp(mode, "window-stuck") == 0)
			atexit(port_hangs);
		return port_window_run(mode[7] == 'd' || mode[8] == 't', strcmp(mode, "window-short") == 0 ? 15 : 60) ? 21 : 1;
	}
	if (strcmp(mode, "crash-data") == 0)
	{
		void (__cdecl *volatile call)(void) = (void (__cdecl *)(void))(unsigned long)port_no_code;
		printf("the data is at 0x%08lx\n", (unsigned long)port_no_code);
		_flushall();
		call();
		printf("the data ran\n");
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
	if (strcmp(mode, "new-threads") == 0)
	{
		volatile unsigned long word = 1;
		unsigned long main_id, thread;
		unsigned int id = 0;
		__asm__ volatile("movl %%fs:0x24, %0" : "=r"(main_id));
		printf("main thread 0x%08lx word 0x%08lx\n", main_id, (unsigned long)&word);
		thread = _beginthreadex(0, 0, port_new_thread, 0, 0, &id);
		port_check(thread != 0, "a thread of the test's begins");
		if (thread)
		{
			NtWaitForSingleObject((void *)thread, 0, 0);
			NtClose((void *)thread);
		}
		printf("new thread 0x%08lx word 0x%08lx\n", (unsigned long)id, port_new_word);
		exit(word == 1 ? 0 : 1);
	}
	if (strcmp(mode, "end") == 0)
	{
		atexit(port_before);
		port_check(on_exit(port_end, &port_marker) == 0, "on_exit takes a function");
		atexit(port_after);
		exit(5);
	}
	if (strcmp(mode, "graphics") == 0)
	{
		port_graphics_heard = 1;
		atexit(port_before);
		atexit(port_after_graphics);
		exit(18);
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
	port_system_checks();
	port_local_checks();
	atexit(port_before);
	port_check(on_exit(port_on_exit, &port_marker) == 0, "on_exit takes a function");
	atexit(port_after);
	printf("checks failed: %d\n", port_failures);
	exit(7);
}

#endif

#endif
