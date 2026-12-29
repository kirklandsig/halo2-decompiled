/* port/runtime/windows/start_watch.h lets start.c report thread activity and limit how long the program runs.
   Start with port_start_watchers for the time limit, the request file and the number of stack words
   to report per thread. The time limit lists the threads and ends the program.
   Start with port_seen_threads_start for the fourth setting, which logs thread starts and ends.
   Start with port_windows_threads_places for the threads of a game that shows no new picture.
   It has no setting here: port/link/standstill.c calls it. */
#ifndef PORT_WINDOWS_START_WATCH_H
#define PORT_WINDOWS_START_WATCH_H

/* ---- a timed run ---- */

/* the status a timed run ends with, and how long its exit-time functions
   may take before the process ends at once */
#define PORT_TIME_STATUS 5
#define PORT_TIME_FALLBACK_SECONDS 5

/* set by the time limit's thread once it runs, and by its fallback's */
static volatile int port_watchdog_running, port_fallback_running;

/* Reports which wait expired, stops the motors and ends the timed run with its fixed status.
   port_exit_limit (start_exit.h) reads the status after stopping the motors in case a nested exit changed it. */
static __declspec(noreturn) void port_end_timed_run(const char *message, unsigned long seconds)
{
	char text[160], *at = port_text(text, message);
	at = port_decimal(at, seconds);
	at = port_text(at, " s; the process ends at once\n");
	*at = 0;
	port_say(text);
	port_motors_off();
	port_end_process(PORT_TIME_STATUS);
}

/* Ends a timed run if the thread report or the exit handlers take too long.
   This thread starts before the report and allows PORT_PLACES_SECONDS
   for it to finish. A suspended thread may never supply its registers.
   Once the report finishes, the exit handlers have PORT_TIME_FALLBACK_SECONDS.
   If either limit expires, this thread reports which one and ends the
   process immediately with the time limit's status. */
static void __cdecl port_time_fallback(void *unused)
{
	int waited;
	(void)unused;
	__atomic_store_n(&port_fallback_thread_id, port_thread_id(), __ATOMIC_SEQ_CST);
	__atomic_store_n(&port_fallback_running, 1, __ATOMIC_SEQ_CST);
	for (waited = 0; waited < PORT_PLACES_SECONDS * 100 && !__atomic_load_n(&port_places_done, __ATOMIC_SEQ_CST);
		waited++)
		SleepEx(10, 0);
	if (!__atomic_load_n(&port_places_done, __ATOMIC_SEQ_CST))
		port_end_timed_run("port windows: the threads' places were not done in ", PORT_PLACES_SECONDS);
	SleepEx(PORT_TIME_FALLBACK_SECONDS * 1000u, 0);
	port_end_timed_run("port windows: the exit-time functions did not finish in ", PORT_TIME_FALLBACK_SECONDS);
}

/* Starts a watcher and waits up to two seconds for it to signal that it runs.
   Returns 0 only if creation failed. Wine can fault if exit races a thread's start. */
static int port_begin_and_wait(void (__cdecl *thread)(void *), void *argument, const volatile int *running)
{
	int waited;
	if (_beginthread(thread, 0, argument) == (unsigned long)-1)
		return 0;
	for (waited = 0; waited < 2000 && !__atomic_load_n(running, __ATOMIC_SEQ_CST); waited++)
		SleepEx(1, 0);
	return 1;
}

/* Keep a watcher that has finished its work asleep until the process ends. */
static __declspec(noreturn) void port_wait_for_process_end(void)
{
	for (;;)
		SleepEx(0xfffffffful, 0);
}

/* Report the threads and exit at the time limit unless a crash already owns the report. */
static void __cdecl port_watchdog(void *seconds)
{
	char text[160], *at = text;
	long none = 0;
	int guarded;
	__atomic_store_n(&port_watchdog_running, 1, __ATOMIC_SEQ_CST);
	SleepEx((unsigned long)(size_t)seconds * 1000u, 0);
	/* a crash's report is being written: it ends the program, with its
	   own list of the threads and its own time limits. Otherwise the
	   run's one list of threads is the time limit's from here (a crash
	   from now on writes its line and its summary) */
	if (__atomic_load_n(&port_crash_thread, __ATOMIC_SEQ_CST) ||
		!__atomic_compare_exchange_n(&port_places_owner, &none, 1, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
		port_wait_for_process_end();
	at = port_text(at, "port windows: still running after ");
	at = port_decimal(at, (unsigned long)(size_t)seconds);
	at = port_text(at, " s; the program ends itself through exit\n");
	*at = 0;
	port_log_ready();
	port_say(text);
	/* the fallback's thread first, then the places, then the motors
	   (the gamepad backend limits its wait for the sending lock) and exit. Should
	   the thread not start, the places are read with no guard. The program
	   then asks the motors to stop, flushes the streams and ends without
	   running exit handlers. */
	guarded = port_begin_and_wait(port_time_fallback, 0, &port_fallback_running);
	/* Let a request finish its list first, for up to two seconds. */
	port_places_take(2000);
	port_main_thread_place();
	port_threads_places(0, 0);
	if (!guarded)
	{
		port_motors_off();
		_flushall();
		port_end_process(PORT_TIME_STATUS);
	}
	__atomic_store_n(&port_places_done, 1, __ATOMIC_SEQ_CST);
	port_motors_off();
	exit(PORT_TIME_STATUS);
}

/* ---- the threads on request. HALO2_PORT_WINDOWS_PLACES_FILE names the
   request file. When somebody makes that file, port_requests writes the list
   of threads and then removes the file. Making it again asks again ---- */

/* how often the request file is looked for */
#define PORT_REQUEST_MS 50

/* set by the requests' thread once it runs */
static volatile int port_requests_running;

/* Returns 1 if the time limit owns the list or a crash report has begun. */
static int port_final_report_begun(void)
{
	return __atomic_load_n(&port_places_owner, __ATOMIC_SEQ_CST) ||
		__atomic_load_n(&port_crash_thread, __ATOMIC_SEQ_CST);
}

static void __cdecl port_requests(void *path)
{
	unsigned long request = 0;
	__atomic_store_n(&port_requests_running, 1, __ATOMIC_SEQ_CST);
	for (;;)
	{
		SleepEx(PORT_REQUEST_MS, 0);
		if (port_final_report_begun())
			break;
		if (_access((const char *)path, 0) != 0 || !port_places_take(0))
			continue;
		if (!port_final_report_begun())
			port_threads_places(0, ++request);
		__atomic_store_n(&port_places_busy, 0, __ATOMIC_SEQ_CST);
		if (_unlink((const char *)path) != 0 && _access((const char *)path, 0) == 0)
		{
			port_say("port windows: the threads on request: the request's file could not be removed; no more "
				"requests are answered\n");
			break;
		}
	}
	port_wait_for_process_end();
}

/* ---- the threads of a game that shows no new picture (port/link/standstill.c) ---- */

/* Reports where a thread is and which functions called it.
   If no caller is found, only the main thread gets a line. */
static void port_standstill_thread(unsigned long id)
{
	static struct port_registers registers __attribute__((aligned(16)));
	struct port_thread_context place = {0};
	uint32_t callers[PORT_REPORT_FRAMES];
	char text[300 + PORT_REPORT_FRAMES * 11], *at = text;
	const char *why;
	void *thread = port_thread_hold(id, &registers, &place, &why);
	int found;
	if (!thread)
		return; /* it has ended, or it could not be held still or read */
	found = port_thread_callers(&registers, place.esp, place.stack_top, callers);
	port_thread_go_on(thread);
	if (!found && id != port_main_thread_id)
		return;
	at = port_text(at, "port windows: at the standstill thread ");
	at = port_hex(at, id);
	at = port_text(at, id == port_main_thread_id ? " (the main thread) was at " : " was at ");
	at = port_hex(at, place.eip);
	at = port_text(at, " ");
	at = port_text_whose(at, place.eip);
	at = port_text(at, " (image base ");
	at = port_hex(at, (unsigned long)__ImageBase);
	at = port_text(at, "); callers");
	at = found ? port_text_addresses(at, callers, found) : port_text(at, " (none found)");
	at = port_text(at, "\n");
	*at = 0;
	port_say(text);
}

/* Reports where the threads are when the game stops showing new pictures (host_faults.h).
   Includes the main thread even if no caller is found. Skips other threads with no known caller. */
void __cdecl port_windows_threads_places(void)
{
	long count, i;
	if (!port_places_take(2000))
		return;
	count = port_final_report_begun() ? 0 : port_threads_list(0);
	for (i = 0; i < count; i++)
		port_standstill_thread(port_place_ids[i]);
	__atomic_store_n(&port_places_busy, 0, __ATOMIC_SEQ_CST);
}

/* ---- the threads as they start ---- */

/* the threads kept (later ones get their lines once the setting is on) */
#define PORT_SEEN_THREADS 1024
struct port_seen_thread
{
	unsigned long id, low, top, main;
	/* 1 once its numbers are in; 1 once its line is claimed (by the
	   thread itself, or by the start-up for a thread seen before the
	   setting was read) */
	volatile long ready, claimed;
};
static struct port_seen_thread port_seen[PORT_SEEN_THREADS];
static volatile long port_seen_count;
/* the setting: -1 until the start-up has read it, then 0 or 1 */
static volatile long port_seen_lines = -1;

/* a thread's line, once */
static void port_seen_say(struct port_seen_thread *seen)
{
	char text[120], *at = text;
	if (__atomic_exchange_n(&seen->claimed, 1, __ATOMIC_SEQ_CST) != 0)
		return;
	at = port_text(at, "port windows: new thread ");
	at = port_hex(at, seen->id);
	if (seen->main)
		at = port_text(at, " (the main thread)");
	at = port_text(at, "; stack ");
	at = port_hex(at, seen->low);
	at = port_text(at, " to ");
	at = port_hex(at, seen->top);
	at = port_text(at, "\n");
	*at = 0;
	port_say(text);
}

/* Read the top of the calling thread's stack from its Windows information block. */
static unsigned long port_thread_stack_top(void)
{
	unsigned long top;
	__asm__ volatile("movl %%fs:4, %0" : "=r"(top));
	return top;
}

/* Records thread starts and logs starts and ends when logging is on.
   Before startup reads the setting, the callback saves up to
   PORT_SEEN_THREADS starts for later reporting. It does not save ends.
   Windows calls this thread-local callback with reason 1 when the image
   loads on the main thread, 2 when a thread starts and 3 when one ends.
   A thread's information block holds its ID at 0x24, its stack's top at 4
   and the lowest address reserved for its stack at 0xe0c. */
static void __stdcall port_thread_seen(void *image, unsigned long reason, void *reserved)
{
	struct port_seen_thread own, *seen = &own;
	long place;
	(void)image;
	(void)reserved;
	if (reason < 1 || reason > 3)
		return;
	if (reason == 3)
	{
		char text[60], *at = text;
		if (__atomic_load_n(&port_seen_lines, __ATOMIC_SEQ_CST) != 1)
			return;
		at = port_text(at, "port windows: ended thread ");
		at = port_hex(at, port_thread_id());
		at = port_text(at, "\n");
		*at = 0;
		port_say(text);
		return;
	}
	place = __atomic_fetch_add(&port_seen_count, 1, __ATOMIC_SEQ_CST);
	if (place < PORT_SEEN_THREADS)
		seen = &port_seen[place];
	seen->claimed = 0;
	seen->id = port_thread_id();
	seen->top = port_thread_stack_top();
	__asm__ volatile("movl %%fs:0xe0c, %0" : "=r"(seen->low));
	seen->main = reason == 1;
	__atomic_store_n(&seen->ready, 1, __ATOMIC_SEQ_CST);
	/* the setting on: the line now. Otherwise the start-up writes the
	   lines kept if it turns the setting on */
	if (__atomic_load_n(&port_seen_lines, __ATOMIC_SEQ_CST) == 1)
		port_seen_say(seen);
}

#pragma section(".CRT$XLB", read)
__declspec(allocate(".CRT$XLB")) __attribute__((used))
const port_tls_callback port_thread_seen_callback = port_thread_seen;

/* Turns thread logging on or off and, when on, reports the threads recorded so far.
   The entry point reads the setting once, after the C library has made the environment. */
static void port_seen_threads_start(void)
{
	const char *setting = port_setting("HALO2_PORT_WINDOWS_NEW_THREADS");
	long count, i;
	int on = setting && setting[0] == '1' && !setting[1];
	__atomic_store_n(&port_seen_lines, on, __ATOMIC_SEQ_CST);
	if (!on)
		return;
	count = __atomic_load_n(&port_seen_count, __ATOMIC_SEQ_CST);
	for (i = 0; i < count && i < PORT_SEEN_THREADS; i++)
		if (__atomic_load_n(&port_seen[i].ready, __ATOMIC_SEQ_CST))
			port_seen_say(&port_seen[i]);
}

/* ---- all of it, by the settings ---- */

/* Starts the requested watchers that report the threads' places on request or at a time limit.
   Returns the limit in seconds, zero or less for none.
   The main thread must make this call: with a limit, the calling thread's
   stack top is kept as the main thread's. */
static long port_start_watchers(void)
{
	const char *limit = port_setting("HALO2_PORT_WINDOWS_SECONDS");
	const char *words = port_setting("HALO2_PORT_WINDOWS_STACK_WORDS");
	const char *request = port_setting("HALO2_PORT_WINDOWS_PLACES_FILE");
	const long seconds = limit ? strtol(limit, 0, 10) : 0;
	/* the stack words that each thread's line gives */
	if (words)
	{
		const long asked = strtol(words, 0, 10);
		port_place_words = asked < 0 ? 0 : asked > PORT_PLACE_WORDS_MOST ? PORT_PLACE_WORDS_MOST
			: (unsigned long)asked;
	}
	if (request)
		port_begin_and_wait(port_requests, (void *)request, &port_requests_running);
	if (seconds > 0)
	{
		port_main_thread = OpenThread(port_thread_report_access, 0, port_main_thread_id);
		port_main_stack_high = port_thread_stack_top();
		port_begin_and_wait(port_watchdog, (void *)(size_t)seconds, &port_watchdog_running);
	}
	return seconds;
}

#endif
