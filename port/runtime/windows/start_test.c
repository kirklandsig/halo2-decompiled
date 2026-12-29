/* port/runtime/windows/start_test.c tests the port's Windows start-up (start.c with start_msvcrt.c or
   start_ucrtbase.c). It also stands in for the game in tests of launch_windows.c, play.cmd and
   windows/run_program.py. It builds only for Windows.

   Start with main at the end of the file. It looks up the requested mode in port_modes.
   If no mode matches, port_plain_checks tests what start-up provides for main and registers the exit functions.

   A plain C program, linked with the start-up for each Windows C library and started under Wine in several modes
   (HALO2_PORT_TEST_MODE). The ordinary runs have the arguments "first" and "two words" and HALO2_PORT_TEST_VALUE=start
   in their environment.
   It prints a line for each check ("ok ..." or "FAIL ...") and one for each exit-time function ("exit-time ...").
   windows_start_tests.py starts it and checks the lines, their order, the exit status and what the start-up says.

   PORT_TEST_PLAIN_MAIN builds it a second time with main under the plain symbol "main", in place of the C name _main
   that port/link/start.cpp uses on Windows: the start-up takes it by its alternate name. PORT_START_LIBRARY builds the library of the
   "library-" modes. */

#ifdef _WIN32

#ifdef PORT_START_LIBRARY

/* the library of the "library-" modes, a DLL of its own with no C library:
   its last call (reason 0, with the process ending) says so on the
   program's standard error. The start-up must prevent that call, so
   windows_start_tests.py counts the line as a fault */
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
unsigned int __cdecl strlen(const char *text);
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
/* the start-up's own (start_exit.h and start_watch.h; port/runtime/host_faults.h) */
void __cdecl port_windows_threads_places(void);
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

/* the graphics backend's end, which start_exit.h's exit calls first where the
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

#define PORT_STATUS_CONSOLE_EVENT 0xc000013aul
enum { CTRL_BREAK_EVENT = 1, CTRL_CLOSE_EVENT = 2 };

static unsigned long port_main_thread, port_event_thread;

static void __cdecl port_where(void)
{
	unsigned long id = port_thread();
	printf("exit-time thread: %s\n", id == port_main_thread ? "main" : id == port_event_thread ? "the event's" : "another");
}

static volatile int port_slow_began;

static void __cdecl port_slow(void)
{
	port_slow_began = 1;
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

/* Delays exit so windows_start_tests.py can send Ctrl+C while an exit-time function is running. */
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

/* Checks that start-up leaves ucrtbase.dll's abort message on and fault reporting off.
   With a zero mask, _set_abort_behavior returns the setting unchanged. Bit 1 enables the message
   and bit 2 enables fault reporting. Wine keeps the setting, so the test catches a missing call
   in start_ucrtbase.c. Testing Microsoft's abort itself takes a run on Windows.

   Wine may load both C libraries. windows_start_tests.py names the imported one in HALO2_PORT_TEST_LIBRARY.
   LoadLibraryA returns its handle because the image imports it before start-up runs.
   msvcrt.dll has no such setting. Wine ends the program on _query_app_type or __get_app_type,
   so windows_start_tests.py checks the remaining calls in the start-up trace. */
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
	/* Wait for main to exit. Under Wine a thread returning at the same
	   time can leave the process with status 0 instead of main's 7. */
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

static void *volatile port_deep_frame;

/* Simulates a crash in a graphics driver that uses the frame pointer register for another purpose.
   It saves the frame address, puts 16 in the frame pointer register and calls FILL.
   FILL is the C library's memset. It writes to an invalid address. */
__attribute__((noinline)) static void port_call_driver(void *(__cdecl *fill)(void *, int, unsigned int))
{
	port_deep_frame = __builtin_frame_address(0);
	__asm__ volatile("pushl $64\n\tpushl $1\n\tpushl $16\n\tmovl $16, %%ebp\n\tcall *%0" : : "a"(fill) : "memory");
}

/* Builds a chain of calls that crashes at level zero. If port_deep_fill is set,
   port_call_driver causes the crash in the C library's memset. Otherwise
   port_deep writes to an invalid address itself.
   Each call keeps 20 KB of zeroed variables below its caller's return address.
   It uses the next call's result to prevent a tail call. Asking for the frame's
   address gives it a frame pointer, as most functions of the game have. */
static void *(__cdecl *port_deep_fill)(void *, int, unsigned int);
__attribute__((noinline)) static int port_deep(int level)
{
	volatile char room[20000];
	port_deep_frame = __builtin_frame_address(0);
	memset((void *)room, 0, sizeof(room));
	if (level == 0)
	{
		if (port_deep_fill)
			port_call_driver(port_deep_fill);
		*(volatile int *)16 = 1;
		return room[0];
	}
	return port_deep(level - 1) + room[level];
}

/* ---- a stack overflow ---- */

static volatile int port_overflow_never;

/* Each call declares a 1,000-byte array and uses its callee's result
   (no tail call), until the stack is gone. The compiler can keep just
   the two bytes the function uses. */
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

/* ---- the modes ----
   Each is a function that ends the program in its own way, or returns its status. The status, the lines and what the
   start-up has to say in each are in windows_start_tests.py. */

/* A crash: what is in the streams' buffers goes out first. */
static int port_crash(void)
{
	_flushall();
	*(volatile int *)16 = 1;
	return 1;
}

static int mode_crash(void)
{
	return port_crash();
}

/* on a thread whose stack ends a few words above the crash, where the report's scan of the stack has to stop */
static int mode_crash_thread(void)
{
	_flushall();
	_beginthread(port_crash_thread, 0, 0);
	SleepEx(30000, 0);
	return 1;
}

static void port_begin_marked_thread(void)
{
	int waited;
	_beginthread(port_marked_thread, 0, 0);
	for (waited = 0; waited < 2000 && !port_marked_ready; waited++)
		SleepEx(1, 0);
	port_check(port_marked_ready, "the marked thread waits");
}

/* the main thread's crash with another thread in the list, a known word on its stack */
static int mode_crash_threads(void)
{
	port_begin_marked_thread();
	return port_crash();
}

/* The thread that crashes holds the heap's lock, which the list of threads needs. "crash-timed": the time limit comes
   while the report waits for it, and must say nothing. */
static int mode_crash_locked(void)
{
	port_check(port_lock_heap(), "the main thread holds the heap's lock");
	return port_crash();
}

/* an exit-time function crashes after the time limit has listed the threads */
static int mode_timed_crash(void)
{
	atexit(port_crashes_at_exit);
	_flushall();
	SleepEx(30000, 0);
	printf("the time limit did not come\n");
	return 1;
}

/* the C library DLL's own memset, not one of the compiler's */
static void *(__cdecl *port_library_memset(void))(void *, int, unsigned int)
{
	char name[40] = "";
	const char *library = getenv("HALO2_PORT_TEST_LIBRARY");
	int i;
	for (i = 0; library && library[i] && i < 30; i++)
		name[i] = library[i];
	memcpy(name + i, ".dll", 5);
	return (void *(__cdecl *)(void *, int, unsigned int))GetProcAddress(LoadLibraryA(name), "memset");
}

/* Crashes inside the C library DLL: its memset writes to an invalid address. The "library-" modes below are about
   another DLL, the test's own. */
static int mode_crash_library(void)
{
	void *(__cdecl *volatile fill)(void *, int, unsigned int) = port_library_memset();
	_flushall();
	fill((void *)16, 1, 64);
	return 1;
}

static int mode_crash_divide(void)
{
	volatile int none = 0;
	_flushall();
	return 5 / none;
}

/* a call into data, which the system lets nobody run */
static int mode_crash_data(void)
{
	void (__cdecl *volatile call)(void) = (void (__cdecl *)(void))(unsigned long)port_no_code;
	printf("the data is at 0x%08lx\n", (unsigned long)port_no_code);
	_flushall();
	call();
	printf("the data ran\n");
	return 1;
}

/* Crashes four calls deep in port_deep. Each call keeps 20,000 bytes of variables, so the callers lie further up the
   stack than its first 4096 words, the most that a thread's line can give (PORT_PLACE_WORDS_MOST in start_places.h). */
static int mode_crash_deep(void)
{
	_flushall();
	/* the result used here, so this call is no tail call */
	return port_deep(3) + 1;
}

static int mode_crash_driver(void)
{
	port_deep_fill = port_library_memset();
	printf("called in 0x%08lx\n", (unsigned long)port_call_driver);
	return mode_crash_deep();
}

static int mode_overflow(void)
{
	_flushall();
	return port_overflow(0);
}

static int mode_abort(void)
{
	abort();
	return 1;
}

/* The threads' places on request: the file is made twice, and each time the start-up lists them and takes it away. */
static int mode_request(void)
{
	const char *path = getenv("HALO2_PORT_WINDOWS_PLACES_FILE");
	int waited, request;
	port_begin_marked_thread();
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

/* the places of the program's threads, asked for twice by a thread of their own as in the game */
static volatile int port_places_asked;

static void __cdecl port_asks_for_places(void *unused)
{
	(void)unused;
	port_windows_threads_places();
	port_windows_threads_places();
	port_places_asked = 1;
}

/* A third thread reports where the main thread and the marked one are, and both go on. */
static int mode_standstill(void)
{
	int waited;
	port_begin_marked_thread();
	_flushall();
	_beginthread(port_asks_for_places, 0, 0);
	for (waited = 0; waited < 2000 && !port_places_asked; waited++)
		SleepEx(10, 0);
	port_check(port_places_asked, "the program goes on after its threads' places");
	_flushall();
	return 0;
}

/* settings.c's: these programs have no settings file */
void __cdecl port_settings_load(void) {}

/* Writes the simulated game's messages to standard error for the launch_windows.c and play.cmd tests.
   Suppresses them during HALO2_PORT_DATA_CHECK, when the test gives only the file check's messages. */
static void port_play_lines(const char *lines, unsigned int size)
{
	if (!getenv("HALO2_PORT_DATA_CHECK"))
		_write(2, lines, size);
}

/* a game that lost its sound device for a while */
static int mode_play_fine(void)
{
	static const char lines[] = "sound: windows output: no sound device now, silence until one opens.\n"
		"sound: windows output: a sound device opened, playing on it\n";
	port_play_lines(lines, sizeof(lines) - 1);
	return 0;
}

/* Simulates a game that reports several problems the player can fix.
   The preliminary file check reports a faulty map pack. */
static int mode_play_advice(void)
{
	static const char look[] = "port runtime: map packs: fault: pack 1: a stand-in's, by the look\n";
	static const char lines[] = "port link: game data: a stand-in's shared.map is cut short\n"
		"port runtime: map packs: 2 found with 3 maps, 2 of them good.\n"
		"port runtime: map packs: fault: pack 1: a stand-in's, by the game\n"
		"port runtime: drives: the disk of a stand-in's folder is full: the profile could not be written.\n"
		"port runtime: settings: a stand-in's settings.txt, line 3: no setting has this name\n"
		"port window: map: \"keybord\" is left out: it has no colon.\n"
		"port window: map: no key is left for white, since other buttons were given theirs\n"
		"port window: map: the file a stand-in's keys.txt cannot be read, so its keys do not count.\n"
		"sound: windows output: no sound device now, silence until one opens.\n";
	if (getenv("HALO2_PORT_DATA_CHECK"))
		_write(2, look, sizeof(look) - 1);
	port_play_lines(lines, sizeof(lines) - 1);
	return 0;
}

/* one that says the line it is given, and no more */
static int mode_play_line(void)
{
	const char *line = getenv("HALO2_PORT_TEST_LINE");
	port_play_lines(line, (unsigned int)strlen(line));
	port_play_lines("\n", 1);
	return 0;
}

/* A game whose files are not in order. The start first runs the program for a look at the game data
   (HALO2_PORT_DATA_CHECK), and only that run says what is wrong. */
static int mode_play_question(void)
{
	static const char line[] = "port link: game data: a stand-in's shared.map is cut short\n";
	if (getenv("HALO2_PORT_DATA_CHECK"))
		_write(2, line, sizeof(line) - 1);
	return 0;
}

/* what the environment says that the game ends with (windows_start_tests.py's PLAY_RUNS) */
static unsigned int port_play_status(void)
{
	const char *status = getenv("HALO2_PORT_TEST_STATUS");
	return status ? (unsigned int)atoi(status) : 0;
}

/* A game that the system ends with port_play_status. The start first runs the program for a look at the game data, and that
   run ends well by itself. */
static int mode_play_status(void)
{
	if (!getenv("HALO2_PORT_DATA_CHECK"))
		TerminateProcess((void *)-1, port_play_status());
	return 0;
}

/* A game whose pictures stop, come again and stop once more. The player ends it then. */
static int mode_play_standstill(void)
{
	static const char lines[] = "port link: no new picture for 10 s\n"
		"port link: a new picture again, after 12 s\n"
		"port link: no new picture for 10 s\n";
	port_play_lines(lines, sizeof(lines) - 1);
	return mode_play_status();
}

/* one that was running out of memory addresses and closed itself, by the way of its window's close */
static int mode_play_addresses(void)
{
	static const char line[] = "port window: room: The game was running out of memory addresses, says a stand-in, and has closed.\n";
	port_play_lines(line, sizeof(line) - 1);
	if (!getenv("HALO2_PORT_DATA_CHECK"))
		TerminateProcess((void *)-1, PORT_STATUS_CONSOLE_EVENT);
	return 0;
}

static int mode_play_crash(void)
{
	return getenv("HALO2_PORT_DATA_CHECK") ? 0 : port_crash();
}

static int mode_play_refused(void)
{
	static const char line[] = "port runtime: a place of the test's is taken: a stand-in's; the game cannot run without it.\n";
	if (getenv("HALO2_PORT_DATA_CHECK"))
		return 0;
	_write(2, line, sizeof(line) - 1);
	return 2;
}

/* a game that goes on until there is a file "go" in the current folder, a minute at most */
static int mode_play_wait(void)
{
	int i;
	if (!getenv("HALO2_PORT_DATA_CHECK"))
		for (i = 0; i < 600 && _access("go", 0) != 0; i++)
			SleepEx(100, 0);
	return 0;
}

static void port_take_on_exit(void)
{
	port_check(on_exit(port_on_exit, &port_marker) == 0, "on_exit takes a function");
}

/* Registers the exit-time functions of a run that ends on another thread or at an event. The last one registered runs
   first: port_where, then SECOND_TO_RUN, then on_exit's function, then port_before. */
static void port_take_exit_functions(void (__cdecl *second_to_run)(void))
{
	atexit(port_before);
	port_take_on_exit();
	atexit(second_to_run);
	atexit(port_where);
	_flushall();
}

/* an exit-time function does not finish: after 15 s the start-up ends the process with the status it had */
static int mode_exit_hang(void)
{
	port_take_on_exit();
	atexit(port_hangs);
	exit(15);
}

/* Request the interrupt used on window close and fail if the program stays open. */
static int port_interrupt_and_wait(void)
{
	_flushall();
	port_host_interrupt();
	SleepEx(60000, 0);
	printf("no end came\n");
	return 1;
}

/* A hanging exit function after the window closes. */
static int mode_window_hang(void)
{
	atexit(port_hangs);
	return port_interrupt_and_wait();
}

/* Loads a test library that prints a message if Windows calls it as the process ends.
   A graphics or sound driver can wait forever in that call. The program must prevent
   the call however it ends. */
static void port_load_library(void)
{
	port_check(LoadLibraryA("port_start_library.dll") != 0, "the library is loaded");
}

static int mode_library_crash(void)
{
	port_load_library();
	return port_crash();
}

static int mode_library_exit(void)
{
	port_load_library();
	exit(16);
}

static int mode_library_end(void)
{
	port_load_library();
	port_check(on_exit(port_end, &port_marker) == 0, "on_exit takes a function");
	exit(17);
}

static int mode_library_window(void)
{
	port_load_library();
	return port_interrupt_and_wait();
}

/* These four modes test how windows/run_program.py closes a window.
   window-open and window-short request an interrupt at once, as the game does when it closes without waiting.
   They wait up to 60 and 15 seconds, respectively.
   window-deaf and window-stuck ignore the request. In window-stuck,
   an exit-time function also fails to finish in time. */
static int mode_window_open(void)
{
	return port_window_run(0, 60) ? 21 : 1;
}

static int mode_window_short(void)
{
	return port_window_run(0, 15) ? 21 : 1;
}

static int mode_window_deaf(void)
{
	return port_window_run(1, 600) ? 21 : 1;
}

static int mode_window_stuck(void)
{
	atexit(port_hangs);
	return port_window_run(1, 600) ? 21 : 1;
}

/* The time limit: it ends the program through exit, on a thread that is not the main one. */
static int port_wait_for_limit(void (__cdecl *second_to_run)(void))
{
	port_take_exit_functions(second_to_run);
	SleepEx(30000, 0);
	printf("the time limit did not come\n");
	return 1;
}

static int mode_timed(void)
{
	return port_wait_for_limit(port_after);
}

/* an exit-time function does not finish: the start-up ends the process some seconds later */
static int mode_timed_hang(void)
{
	return port_wait_for_limit(port_hangs);
}

static int mode_timed_threads(void)
{
	port_begin_marked_thread();
	return port_wait_for_limit(port_after);
}

/* main returns while the limit's thread waits: nothing is said of the limit */
static int mode_timed_return(void)
{
	return 3;
}

/* the program's own interrupt, asked for twice and told once */
static int mode_host_interrupt(void)
{
	port_take_exit_functions(port_after);
	port_host_interrupt();
	port_host_interrupt();
	SleepEx(20000, 0);
	printf("no end came\n");
	return 1;
}

/* Two threads call exit: the first one's status counts, and its slow function finishes. */
static int mode_two_exits(void)
{
	port_take_on_exit();
	atexit(port_slow);
	_flushall();
	_beginthread(port_exit_11, 0, 0);
	while (!port_slow_began)
		SleepEx(1, 0);
	exit(12);
}

/* an exit-time function calls exit itself, and must not wait for itself */
static int mode_exit_in_exit(void)
{
	atexit(port_exits_again);
	exit(1);
}

/* Ctrl+C, typed by the test: the program ends through exit, on a thread that is neither the main one nor the event's. */
static int port_wait_for_key(void (__cdecl *second_to_run)(void))
{
	port_take_exit_functions(second_to_run);
	printf("waiting for Ctrl+C\n");
	_flushall();
	SleepEx(20000, 0);
	printf("no event came\n");
	return 1;
}

static int mode_interrupt(void)
{
	return port_wait_for_key(port_after);
}

/* a second Ctrl+C ends the process there and then */
static int mode_interrupt_hang(void)
{
	return port_wait_for_key(port_hangs);
}

/* typed while main's own exit runs a slow function: that exit's status counts */
static int mode_interrupt_main(void)
{
	port_take_on_exit();
	atexit(port_waits);
	exit(14);
}

/* Ctrl+Break and the text window's close, by the system's own routine for such an event. After the close the exit-time
   functions run on the event's thread, since the system ends the process when that returns. */
static int port_wait_for_event(int event)
{
	port_take_exit_functions(port_after);
	_beginthread(port_event, 0, (void *)event);
	SleepEx(20000, 0);
	printf("no event came\n");
	return 1;
}

static int mode_break(void)
{
	return port_wait_for_event(CTRL_BREAK_EVENT);
}

static int mode_close(void)
{
	return port_wait_for_event(CTRL_CLOSE_EVENT);
}

static int mode_return(void)
{
	port_take_on_exit();
	return 9;
}

/* a thread as it starts and ends: the test finds each stack in what the start-up says of it */
static int mode_new_threads(void)
{
	volatile unsigned long word = 1;
	unsigned long thread;
	unsigned int id = 0;
	printf("main thread 0x%08lx word 0x%08lx\n", port_thread(), (unsigned long)&word);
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

/* as port/link/start.cpp ends a run: the on_exit function ends the process at once, so the function registered before it
   does not run */
static int mode_end(void)
{
	atexit(port_before);
	port_check(on_exit(port_end, &port_marker) == 0, "on_exit takes a function");
	atexit(port_after);
	exit(5);
}

/* the graphics backend's end runs before every other function */
static int mode_graphics(void)
{
	port_graphics_heard = 1;
	atexit(port_before);
	atexit(port_after_graphics);
	exit(18);
}

static int mode_places(void)
{
	int i;
	for (i = 0; i < 4; i++)
		port_check(on_exit(port_place, &port_places[i]) == 0, "on_exit takes a function");
	port_check(on_exit(port_place, &port_places[4]) == -1, "on_exit refuses a fifth function");
	exit(0);
}

static const struct { const char *name; int (*run)(void); } port_modes[] = {
	{"crash", mode_crash},
	{"crash-thread", mode_crash_thread},
	{"crash-threads", mode_crash_threads},
	{"crash-words", mode_crash_threads}, /* with fewer words asked for */
	{"crash-locked", mode_crash_locked},
	{"crash-timed", mode_crash_locked},
	{"timed-crash", mode_timed_crash},
	{"crash-library", mode_crash_library},
	{"crash-driver", mode_crash_driver},
	{"crash-divide", mode_crash_divide},
	{"crash-data", mode_crash_data},
	{"crash-deep", mode_crash_deep},
	{"overflow", mode_overflow},
	{"abort", mode_abort},
	{"request", mode_request},
	{"standstill", mode_standstill},
	{"play-fine", mode_play_fine},
	{"play-advice", mode_play_advice},
	{"play-line", mode_play_line},
	{"play-question", mode_play_question},
	{"play-standstill", mode_play_standstill},
	{"play-addresses", mode_play_addresses},
	{"play-crash", mode_play_crash},
	{"play-status", mode_play_status},
	{"play-refused", mode_play_refused},
	{"play-wait", mode_play_wait},
	{"exit-hang", mode_exit_hang},
	{"window-hang", mode_window_hang},
	{"library-crash", mode_library_crash},
	{"library-exit", mode_library_exit},
	{"library-end", mode_library_end},
	{"library-window", mode_library_window},
	{"window-open", mode_window_open},
	{"window-short", mode_window_short},
	{"window-deaf", mode_window_deaf},
	{"window-stuck", mode_window_stuck},
	{"timed", mode_timed},
	{"timed-hang", mode_timed_hang},
	{"timed-threads", mode_timed_threads},
	{"timed-words", mode_timed_threads}, /* with fewer words asked for */
	{"timed-return", mode_timed_return},
	{"host-interrupt", mode_host_interrupt},
	{"two-exits", mode_two_exits},
	{"exit-in-exit", mode_exit_in_exit},
	{"interrupt", mode_interrupt},
	{"interrupt-hang", mode_interrupt_hang},
	{"interrupt-main", mode_interrupt_main},
	{"break", mode_break},
	{"close", mode_close},
	{"return", mode_return},
	{"new-threads", mode_new_threads},
	{"end", mode_end},
	{"graphics", mode_graphics},
	{"places", mode_places},
};

/* With no mode: what the start-up has to have ready for main, and what it does at a plain exit. The function registered
   last runs first, then on_exit's with the status and its data, then the one registered before. */
static void port_plain_checks(int argc, char **argv, char **environment)
{
	int i, found = 0;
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
	port_take_on_exit();
	atexit(port_after);
	printf("checks failed: %d\n", port_failures);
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
	unsigned int i;
	port_main_thread = port_thread();
	for (i = 0; mode && i < sizeof(port_modes) / sizeof(port_modes[0]); i++)
		if (strcmp(mode, port_modes[i].name) == 0)
			return port_modes[i].run();
	port_plain_checks(argc, argv, environment);
	exit(7);
}

#endif

#endif
