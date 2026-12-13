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
     refuses a null function. Then main registers an atexit function (as
     the game's static destructors are registered, before), an on_exit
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
   - "abort": the C library's abort ends the program with status 3;
   - "timed" (with HALO2_PORT_WINDOWS_SECONDS=1): main sleeps 30 s; the
     start-up says it calls main, and ends the program after 1 s with
     status 5.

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

static int port_places[5];

static void __cdecl port_place(int status, void *data)
{
	printf("exit-time place %d status %d\n", (int)((int *)data - port_places), status);
}

/* ---- a crash on a thread of its own ---- */

static void __cdecl port_crash_thread(void *argument)
{
	*(volatile int *)16 = argument != 0;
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
	if (strcmp(mode, "abort") == 0)
		abort();
	if (strcmp(mode, "timed") == 0)
	{
		SleepEx(30000, 0);
		return 1;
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
	atexit(port_before);
	port_check(on_exit(port_on_exit, &port_marker) == 0, "on_exit takes a function");
	atexit(port_after);
	printf("checks failed: %d\n", port_failures);
	exit(7);
}

#endif
