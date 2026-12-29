/* port/runtime/windows/start_exit.h: the ways the program ends itself (start.c): exit and on_exit, with a limit for the
   functions that run then, and Ctrl+C, the text window's close and the system's other events, which end it by exit. */
#ifndef PORT_WINDOWS_START_EXIT_H
#define PORT_WINDOWS_START_EXIT_H

/* Ends the process with the given status without calling DLL shutdown code.
   The caller must finish any required cleanup and flush the streams first.
   ExitProcess stops the other threads and then calls each DLL once more.
   A graphics or sound driver can wait forever for a lock held by a stopped
   thread. No thread remains to detect the wait. The port needs none of
   those final DLL calls. */
static __declspec(noreturn) void port_end_process(int status)
{
	TerminateProcess(GetCurrentProcess(), (unsigned int)status);
	for (;;)
		SleepEx(0xfffffffful, 0);
}

/* ---- the graphics backend's end (port/graphics/graphics_vulkan.c): a weak
   name too, null in an image without the backend ---- */

void __cdecl port_vulkan_end(void) __attribute__((weak));

/* ---- exit and on_exit ---- */

static volatile int port_exit_status;

/* the thread that is ending the program; 0 while none is */
static volatile unsigned long port_exit_thread;

/* How long exit may take before port_exit_limit ends the process. The
   graphics backend and the exit-time functions stop the graphics and sound
   threads, and any of those may wait for ever. If the window is already
   closed, the player sees nothing, but the program, left running, keeps its
   folders: the next start would say that another copy of the game runs.
   When a timed run reaches its limit, port_time_fallback (start_watch.h)
   allows exit less time and ends the process first. */
#define PORT_EXIT_SECONDS 15

static volatile int port_exit_limit_begun, port_exit_limit_running;

/* Ends a stalled exit with the latest status, including any change by a
   nested exit while we log the timeout and stop the motors. */
static void __cdecl port_exit_limit(void *unused)
{
	char text[160], *at = text;
	(void)unused;
	__atomic_store_n(&port_exit_limit_running, 1, __ATOMIC_SEQ_CST);
	SleepEx(PORT_EXIT_SECONDS * 1000u, 0);
	port_log_ready();
	at = port_text(at, "port windows: the exit-time functions did not finish in ");
	at = port_decimal(at, PORT_EXIT_SECONDS);
	at = port_text(at, " s; the process ends at once\n");
	*at = 0;
	port_say(text);
	port_motors_off();
	port_end_process(port_exit_status);
}

/* Defined in start_watch.h, included later by start.c. */
static int port_begin_and_wait(void (__cdecl *thread)(void *), void *argument, const volatile int *running);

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
	/* Nested exits share one watchdog. If it starts, wait up to two
	   seconds for it to signal that it runs. Wine can fault if the
	   process exits while a thread is starting. */
	if (!__atomic_exchange_n(&port_exit_limit_begun, 1, __ATOMIC_SEQ_CST))
		port_begin_and_wait(port_exit_limit, 0, &port_exit_limit_running);
	/* the graphics backend before any exit-time function, as on Linux
	   (port/link/time_limit.c): it registers none of its own, since a
	   driver, a layer or an overlay may register one later than it could,
	   which would run first (port/graphics/graphics_vulkan.c) */
	if (port_vulkan_end)
		port_vulkan_end();
	_cexit();
	_flushall();
	port_end_process(status);
}

/* Flushes the streams and ends the process without running exit handlers.
   The last exit handler in port/link/start.cpp calls this function.
   The linker takes this definition before the DLL's. */
void __cdecl _exit(int status)
{
	_flushall();
	port_end_process(status);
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

/* Registers a function to receive the exit status and the caller's data at exit.
   Returns 0, or -1 when the function is null, every place is taken or atexit fails. */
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

/* ---- Ctrl+C and the console's other events ---- */

/* the status the system's default handler ends a program with */
#define PORT_STATUS_CONSOLE_EVENT 0xc000013aul

static volatile int port_console_events;

/* Ends the program through exit after Ctrl+C or Ctrl+Break. Wait up to
   one second for the event thread to return from the handler and finish.
   Under Wine, exiting while another thread finishes can replace the
   program's exit status with zero. */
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

/* The program's own interrupt (host_faults.h): as Ctrl+C, with no event
   thread to wait for */
void __cdecl port_host_interrupt(void)
{
	if (__atomic_fetch_add(&port_console_events, 1, __ATOMIC_SEQ_CST) != 0)
		/* the program is already ending through an event or an interrupt */
		return;
	port_log_ready();
	port_say("port windows: an interrupt from the program (port_host_interrupt); the program ends through exit, "
		"as at Ctrl+C\n");
	if (_beginthread(port_console_end, 0, 0) == (unsigned long)-1)
		exit((int)PORT_STATUS_CONSOLE_EVENT);
}

/* Starts the program's shutdown in response to a console event.
   Returns 1 when it starts another thread to call exit. Returns 0 if an
   earlier event or program interrupt has begun shutdown, so the system's
   handler can end the process at once.
   Otherwise this thread calls exit.
   The system creates a thread for each event and locks the list of
   handlers until this function returns. The next event's thread waits.
   Events are 0 for Ctrl+C, 1 for Ctrl+Break, 2 for closing the console
   window, 5 for logging off and 6 for shutting down the system. */
static int __stdcall port_console_event(unsigned long event)
{
	char text[80], *at = text;
	if (__atomic_fetch_add(&port_console_events, 1, __ATOMIC_SEQ_CST) != 0)
	{
		/* a second event while the first is still ending the program: the
		   system's own handler, which ends the process there and then,
		   with no exit-time function, so the motors are stopped here */
		port_motors_off();
		return 0;
	}
	at = port_text(at, "port windows: ");
	at = port_text(at, event == 0 ? "Ctrl+C" : event == 1 ? "Ctrl+Break" : event == 2 ? "the console closed" :
		"the session ends");
	at = port_text(at, "; the program ends through exit\n");
	*at = 0;
	port_log_ready();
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
	   exit-time functions run here, on the event's own thread, once the
	   motors are stopped: those functions may not be done in time */
	port_motors_off();
	exit((int)PORT_STATUS_CONSOLE_EVENT);
}

#endif
