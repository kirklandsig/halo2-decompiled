/* port/runtime/gamepad_windows_test_ends.h tests that the Windows startup
   code (windows/start.c) stops running gamepad motors as the program ends.
   It is part of gamepad_windows_test.cpp.

   Start at run_way_out for a crash, a stack overflow or the time limit.
   The overflow tests also check the reserved stack space and which thread
   stops the motors. Start at run_console_event for two presses of Ctrl+C
   or a console window closing.

   The test writes "done ok" from the stand-in library's callback when
   it receives zero speeds and the checks pass. */

/* ---- a crash, a stack overflow, the time limit ---- */

typedef void (__cdecl *fake_motor_hook)(unsigned long number, unsigned short left, unsigned short right);

/* Plugs in the stand-in's gamepad number 2 and starts its motors through the
   game's call. Returns the address of the library's motor hook, where the
   caller stores the function to call after each later motor command, or NULL
   if a check has failed. */
static fake_motor_hook *motors_going(void *library)
{
	static XINPUT_FEEDBACK feedback;
	fake_motor_hook *hook = (fake_motor_hook *)GetProcAddress(library, "port_fake_motor_hook");
	TEST_CHECK("XInitDevices", "the stand-in library has its motor call's hook", hook != NULL);
	g_fake[2].plugged_in = 1;
	/* the runtime registers its motor stop at exit here */
	XInitDevices(3, g_device_types);
	TEST_CHECK("XGetDeviceChanges", "the stand-in's gamepad is in the first port", changes_are(1, 0));
	HANDLE pad = open_port(0);
	TEST_CHECK("XInputOpen", "opens the gamepad's port", pad != NULL);
	if (pad)
		rumble(pad, 3000, 6000, &feedback);
	TEST_CHECK("XInputSetState", "the gamepad's motors run", pad && motors_reach(2, 3000, 6000));
	return test_failures ? NULL : hook;
}

/* the text of the check in way_out_heard: what this way of ending the
   program has to do */
static const char *g_way_out;
/* g_overflow is set in the two stack overflow modes. There neither the main
   thread nor the one that overflowed may stop the motors. Their ids come
   from the thread information block. */
static bool g_overflow;
static unsigned long g_main_thread;
static volatile unsigned long g_overflowed_thread;

static unsigned long thread_id()
{
	unsigned long id;
	__asm__ volatile("movl %%fs:0x24, %0" : "=r"(id));
	return id;
}

/* Checks that the stand-in library receives a motor stop as the program ends.
   After a stack overflow the stop must come from a fresh thread.
   The library may receive zero speeds again before the program ends. */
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
	test_done();
	_flushall();
}

/* These host calls use names the game does not use. */
extern "C" __declspec(dllimport) int __stdcall SetThreadStackGuarantee(unsigned long *size);
extern "C" __declspec(dllimport) long __stdcall NtQueryVirtualMemory(void *process, const void *address, int information,
	void *data, unsigned long size, unsigned long *written);
#define STACK_ROOM 0x4000ul

/* Checks that the current thread has 16 KB of stack space for reporting
   a stack overflow. See "room for a stack overflow's report" in
   windows/start_crash.h.
   First check the system's stack guarantee. Then find the bottom of the
   stack reservation and check the page 16 KB above it. If the system
   commits that page, it must be a guard page. Wine commits the whole
   stack. Windows reserves it, so the guarantee alone can suffice. */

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

/* Calls itself until the stack is full. Each call keeps 1,000 bytes of
   variables and uses its callee's result (no tail call). Nothing sets
   g_overflow_never. It is volatile, so the compiler has to allow for an end
   to the calls. */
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

/* Tests that a crash, timeout or stack overflow stops the stand-in's motors before the program ends.
   - "crash": the startup code reports the crash and ends the program with status 3.
   - "timed": HALO2_PORT_WINDOWS_SECONDS sets the time limit. Status is 5. If the timeout reaches
     exit, the runtime's own stop sends zero speeds a second time.
   - "overflow" overflows the main thread's stack. "overflow-thread" calls CreateThread with the
     game's 0x4000-byte stack request, which the runtime raises to 1 MB. In both cases the crash
     filter uses reserved stack space on the faulting thread. A fresh thread reports the crash
     and stops the motors on its own stack. Status is 3. */
static int run_way_out(const char *mode, void *library)
{
	bool crash = test_same(mode, "crash");
	g_overflow = test_same(mode, "overflow") || test_same(mode, "overflow-thread");
	g_main_thread = thread_id();
	g_way_out = crash ? "the crash report stops the motors before the program ends"
		: !g_overflow ? "the time limit stops the motors before the program ends"
		: test_same(mode, "overflow") ? "the main thread's stack overflow stops the motors before the program ends"
		: "a game thread's stack overflow stops the motors before the program ends";
	fake_motor_hook *hook = motors_going(library);
	if (!hook)
		return test_done();
	*hook = way_out_heard;
	_flushall();
	if (crash)
		*(volatile int *)16 = 1; /* Deliberately fault in the unmapped first page. */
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

/* which of the two: Ctrl+C typed twice, or the console closed */
static bool g_twice;
/* set by the test's exit-time function, the first to run */
static volatile long g_exit_begun;
static volatile long g_heard;

/* Checks when the startup code first stops the motors. A second Ctrl+C
   must stop them after the test's exit handler starts. Closing the console
   must stop them before it starts.
   Once the motors run, the library calls this function after each speed
   command. Ignore later calls because the runtime also stops the motors
   at exit after the console closes. */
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
	test_done();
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

/* Calls the system's routine for a console event with event 2, the console
   window closed. The system's event thread runs the same routine, which
   calls the program's handlers. It is an export of kernel32.dll or
   kernelbase.dll. */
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

/* Tests that a second Ctrl+C or closing the console stops the stand-in's motors.
   Both events end the program with the system's console event status, 0xc000013a.
   - "interrupt-twice": windows_tests.py sends Ctrl+C twice. The first press stalls in the
     test's exit handler before the runtime's motor stop. The second must send zero speeds
     before the system's default handler ends the process.
   - "close": a test thread calls the system's console event routine for a window close.
     The library must receive zero speeds before the exit handlers run. */
static int run_console_event(const char *mode, void *library)
{
	g_twice = test_same(mode, "interrupt-twice");
	fake_motor_hook *hook = motors_going(library);
	if (!hook)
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
