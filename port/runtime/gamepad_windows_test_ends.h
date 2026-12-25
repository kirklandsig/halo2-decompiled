/* port/runtime/gamepad_windows_test_ends.h: part of the Windows gamepad test
   (gamepad_windows_test.cpp): the program ends with a gamepad's motors
   running, by a way with no exit-time function or by the console's events. The
   start-up (windows/start.c) stops the motors itself each time, and the
   stand-in library hears the zero speeds: the test's last lines, "done ok"
   among them, are written from the library's call. */

/* ---- a crash, a stack overflow, the time limit ---- */

typedef void (__cdecl *fake_motor_hook)(unsigned long number, unsigned short left, unsigned short right);

static const char *g_way_out;
/* the overflow ways: the threads that are not to stop the motors, the
   main one and the one that overflowed (their ids, from the thread
   information block) */
static bool g_overflow;
static unsigned long g_main_thread;
static volatile unsigned long g_overflowed_thread;

static unsigned long thread_id()
{
	unsigned long id;
	__asm__ volatile("movl %%fs:0x24, %0" : "=r"(id));
	return id;
}

/* the stand-in library calls this after each motor speed it is sent, once
   the motors run: the start-up's stop is the only send left, and the
   program ends as soon as it returns */
static void __cdecl way_out_heard(unsigned long number, unsigned short left, unsigned short right)
{
	TEST_CHECK("port_windows_gamepads_motors_off", g_way_out, number == 2 && left == 0 && right == 0);
	if (g_overflow)
	{
		unsigned long me = thread_id();
		TEST_CHECK("port_windows_gamepads_motors_off", "after a stack overflow the stop comes from a fresh thread, "
			"neither the main thread nor the one that overflowed",
			g_overflowed_thread != 0 && me != g_overflowed_thread && me != g_main_thread);
	}
	printf("done %s\n", test_failures ? "with failures" : "ok");
	_flushall();
}

/* the room the start-up keeps at the bottom of a thread's stack for a
   stack overflow's report (windows/start.c, "A stack overflow"): the
   system's stack guarantee, and the page that far above the stack's
   bottom (the reservation holding it) a guard page, where that page is
   committed (Wine commits a thread's whole stack; Windows reserves it,
   and the guarantee does it alone). The host's own calls, names the game
   does not use */
extern "C" __declspec(dllimport) int __stdcall SetThreadStackGuarantee(unsigned long *size);
extern "C" __declspec(dllimport) long __stdcall NtQueryVirtualMemory(void *process, const void *address, int information,
	void *data, unsigned long size, unsigned long *written);
#define STACK_ROOM 0x4000ul

static void check_stack_room(const char *guarantee_what, const char *guard_what)
{
	/* the memory's place as the query gives it: its reservation at 1, its
	   state at 4 and its protection at 5 (0x1000 committed, 0x100 guard) */
	unsigned long place[7] = {0}, guarantee = 0;
	bool asked = SetThreadStackGuarantee(&guarantee) != 0;
	TEST_CHECK("port_windows_stack_room", guarantee_what, asked && guarantee == STACK_ROOM);
	bool found = NtQueryVirtualMemory((void *)-1, place, 0, place, sizeof(place), 0) >= 0;
	char *room = (char *)place[1] + STACK_ROOM;
	found = found && NtQueryVirtualMemory((void *)-1, room, 0, place, sizeof(place), 0) >= 0;
	TEST_CHECK("port_windows_stack_room", guard_what, found && (place[4] != 0x1000ul || (place[5] & 0x100ul) != 0));
	_flushall();
}

static volatile int g_overflow_never;
/* set by the main thread once its own check of the thread's start is
   written: until then the thread that overflows waits, or the
   program may end before the main thread has written it */
static volatile long g_overflow_go;

/* each call keeps 1,000 bytes of variables and uses its callee's result
   (no tail call), until the stack is gone */
static __attribute__((noinline)) int overflow_stack(int level)
{
	volatile char room[1000];
	room[0] = (char)level;
	room[999] = (char)level;
	if (g_overflow_never)
		return room[0];
	return overflow_stack(level + 1) + room[999];
}

/* a thread started as the game starts its own: it overflows its stack */
static DWORD __stdcall overflow_thread(void *unused)
{
	(void)unused;
	g_overflowed_thread = thread_id();
	check_stack_room("a thread the runtime starts keeps 16 KB at its stack's bottom for a stack overflow's report "
		"(its stack guarantee)", "a thread the runtime starts: where that place of its stack is committed, it is a "
		"guard page");
	while (!g_overflow_go)
		Sleep(1);
	return (DWORD)overflow_stack(0);
}

/* one way of these, with the stand-in's number 2 plugged in and its motors
   set going through the game's call.
   - "crash": the start-up's crash report ends the program with status 3;
   - "timed": the start-up's time limit (HALO2_PORT_WINDOWS_SECONDS) does, with
     status 5, through exit, so the library hears the speeds a second time,
     from the runtime's own stop;
   - "overflow" and "overflow-thread": a stack overflow of the main thread, or
     of a thread started as the game starts its own (CreateThread, with the
     game's 0x4000-byte stack, which the runtime makes 1 MB). The crash filter
     has a fresh thread write its line and stop the motors, in the room the
     start-up keeps at the bottom of each thread's stack. Status 3 */
static int run_way_out(const char *mode, void *library)
{
	DWORD seen_in, seen_out;
	static XINPUT_FEEDBACK feedback;
	fake_motor_hook *hook = (fake_motor_hook *)GetProcAddress(library, "port_fake_motor_hook");
	bool crash = test_same(mode, "crash");
	g_overflow = test_same(mode, "overflow") || test_same(mode, "overflow-thread");
	g_main_thread = thread_id();
	g_way_out = crash ? "the crash report stops the motors before the program ends"
		: !g_overflow ? "the time limit stops the motors before the program ends"
		: test_same(mode, "overflow") ? "the main thread's stack overflow stops the motors before the program ends"
		: "a game thread's stack overflow stops the motors before the program ends";
	TEST_CHECK("XInitDevices", "the stand-in library has its motor call's hook", hook != NULL);
	g_fake[2].plugged_in = 1;
	XInitDevices(3, g_device_types);
	wait_for_changes(1, 0, 5000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "the stand-in's gamepad is in the first port", seen_in == 1 && seen_out == 0);
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	TEST_CHECK("XInputOpen", "opens the gamepad's port", pad != NULL);
	if (pad)
		rumble(pad, 3000, 6000, &feedback);
	TEST_CHECK("XInputSetState", "the gamepad's motors run", pad && motors_reach(2, 3000, 6000));
	if (test_failures || !hook)
		return test_done();
	*hook = way_out_heard;
	_flushall();
	if (crash)
		*(volatile int *)16 = 1;
	if (test_same(mode, "overflow"))
	{
		g_overflowed_thread = g_main_thread;
		check_stack_room("the main thread keeps 16 KB at its stack's bottom for a stack overflow's report (its "
			"stack guarantee)", "the main thread: where that place of its stack is committed, it is a guard page");
		overflow_stack(0);
	}
	if (test_same(mode, "overflow-thread"))
	{
		HANDLE thread = CreateThread(NULL, 0x4000, overflow_thread, NULL, 0, NULL);
		TEST_CHECK("CreateThread", "starts the thread that overflows", thread != NULL);
		_flushall();
		g_overflow_go = 1;
	}
	Sleep(30000);
	TEST_CHECK("port_windows_gamepads_motors_off", "the program ends before the test does", false);
	return test_done();
}

/* ---- the console's events: the start-up's handler stops the motors ---- */

/* "interrupt-twice" (Ctrl+C typed twice) or "close" (the console closed) */
static bool g_twice;
/* set by the test's exit-time function, the first to run */
static volatile long g_exit_begun;
static volatile long g_heard;

/* the stand-in library calls this after each motor speed it is sent once
   the motors run. Its first call is the start-up's stop; any later one is
   the runtime's own stop at exit (after the closing) */
static void __cdecl event_heard(unsigned long number, unsigned short left, unsigned short right)
{
	if (g_heard)
		return;
	g_heard = 1;
	TEST_CHECK("port_windows_gamepads_motors_off", g_twice
		? "a second Ctrl+C stops the motors before the program ends"
		: "the console's closing stops the motors before the program ends", number == 2 && left == 0 && right == 0);
	TEST_CHECK("port_windows_gamepads_motors_off", g_twice
		? "the stop comes after the first press's exit-time functions have begun (from the second press)"
		: "the stop comes before the exit-time functions begin", g_twice ? g_exit_begun != 0 : g_exit_begun == 0);
	printf("done %s\n", test_failures ? "with failures" : "ok");
	_flushall();
}

/* the test's exit-time function: after the first Ctrl+C it never finishes
   (the second press ends the process), after the closing it returns */
static void __cdecl event_exit_function(void)
{
	g_exit_begun = 1;
	printf(g_twice ? "exit-time function begins and does not finish\n" : "exit-time function runs\n");
	_flushall();
	if (g_twice)
	{
		Sleep(30000);
		printf("exit-time function finished\n");
		_flushall();
	}
}

/* the system's routine for a console event (kernel32.dll's export, the
   code the system's event thread runs: it calls the program's handlers),
   with event 2, the console window closed */
static void __cdecl event_close(void *unused)
{
	static const char *const libraries[2] = {"kernel32.dll", "kernelbase.dll"};
	unsigned long (__stdcall *routine)(void *event) = 0;
	(void)unused;
	for (int i = 0; i < 2 && !routine; i++)
	{
		void *library = LoadLibraryA(libraries[i]);
		if (library)
			routine = (unsigned long (__stdcall *)(void *))GetProcAddress(library, "CtrlRoutine");
	}
	if (!routine)
	{
		printf("FAIL CtrlRoutine the system's routine for a console event was not found\n");
		printf("done with failures\n");
		_flushall();
		return;
	}
	routine((void *)2);
}

/* one of the console's events, with the stand-in's number 2 plugged in, its
   motors set going through the game's call, and an exit-time function of the
   test's own that runs before the runtime's stop. The status is the one the
   system gives a program that a console event ended (0xc000013a).
   - "interrupt-twice": test.py types Ctrl+C twice. The exit of the first press
     stops in the test's function, and the second press ends the process by the
     system's default: the library hears the zero speeds from that press;
   - "close": the system's routine for the console's closing, called by a
     thread of the test's: it hears them before exit begins */
static int run_console_event(const char *mode, void *library)
{
	DWORD seen_in, seen_out;
	static XINPUT_FEEDBACK feedback;
	fake_motor_hook *hook = (fake_motor_hook *)GetProcAddress(library, "port_fake_motor_hook");
	g_twice = test_same(mode, "interrupt-twice");
	TEST_CHECK("XInitDevices", "the stand-in library has its motor call's hook", hook != NULL);
	g_fake[2].plugged_in = 1;
	/* the runtime registers its motor stop at exit here */
	XInitDevices(3, g_device_types);
	wait_for_changes(1, 0, 5000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "the stand-in's gamepad is in the first port", seen_in == 1 && seen_out == 0);
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	TEST_CHECK("XInputOpen", "opens the gamepad's port", pad != NULL);
	if (pad)
		rumble(pad, 3000, 6000, &feedback);
	TEST_CHECK("XInputSetState", "the gamepad's motors run", pad && motors_reach(2, 3000, 6000));
	if (test_failures || !hook)
		return test_done();
	TEST_CHECK("atexit", "takes the test's exit-time function", atexit(event_exit_function) == 0);
	*hook = event_heard;
	if (g_twice)
		printf("waiting for Ctrl+C\n");
	_flushall();
	if (!g_twice)
		_beginthread(event_close, 0, NULL);
	Sleep(30000);
	TEST_CHECK("port_windows_gamepads_motors_off", "the program ends before the test does", false);
	return test_done();
}
