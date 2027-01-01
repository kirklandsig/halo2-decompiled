/* port/runtime/windows/start.c: the program's start on Windows. port_windows_start is the image's entry point: it sets the
   crash report, makes the C library's arguments and environment, tries to reserve the program's fixed places in memory,
   runs the constructors and main, and ends with main's result. If the launcher (port/runtime/launch_windows.c)
   handles a player's start, this process ends with the launcher's status before reserving the fixed places.
   What the two C libraries differ in is in start_msvcrt.c and
   start_ucrtbase.c.

   The start-up is one object, in parts by subject, in the order in which they build on each other:

   start_calls.h    the calls it uses, and words for the standard error
   start_image.h    what the image holds: the initializers' marks, the thread-local variables, the manifest
   start_places.h   where the program's threads are, for the reports
   start_exit.h     exit, on_exit, Ctrl+C and the text window's close
   start_crash.h    the report of a crash
   start_watch.h    a time limit, and the threads on request and as they start

   A console event, a time limit or a crash can end the program while a thread holds a C library or driver lock.
   The reports use system calls that avoid those locks where possible. Taking a snapshot of the threads or flushing
   streams can still block. A separate thread can list the threads after a crash. The crash filter limits its
   wait for that thread. Exit starts a watchdog if it can. */

#ifdef _WIN32

#include "../crash_frames.h"
#include "../host_settings.h"
#include "../launch_windows.h"
#include "start_calls.h"
#include "start_image.h"
#include "start_places.h"
#include "start_exit.h"
#include "start_crash.h"
#include "start_watch.h"

/* ---- the program's fixed places held, by a new start of the program
   where that is what it takes (port/runtime/places_windows.c): a weak name
   too, null in an image without the runtime ---- */

void __cdecl port_windows_places(void) __attribute__((weak));
/* settings.c's, weak for the same reason */
void __cdecl port_settings_load(void) __attribute__((weak));
void __cdecl port_settings_say(void) __attribute__((weak));
/* launch_windows.c's too */
int __cdecl port_launch(int argc, char **argv) __attribute__((weak));

/* ---- the C library DLL's own start: start_msvcrt.c or start_ucrtbase.c ---- */

/* has the DLL make the program's arguments and environment; 0, or -1 when
   it could not */
int __cdecl port_windows_c_library_start(int *argc, char ***argv, char ***environment);

/* ---- main ---- */

/* the C function main; a main under the plain symbol "main" stands in for
   it when the image defines no _main */
int __cdecl main(int argc, char **argv, char **environment);
#pragma comment(linker, "/alternatename:_main=main")

/* ---- the system's rules for the program ---- */

static void port_system_rules(void)
{
	enum { PROCESS_POWER_THROTTLING = 4, IGNORE_TIMER_RESOLUTION = 4, THROTTLING_VERSION = 1 };
	/* Ask to keep the timer period while the window is hidden.
	   Turn off the rule that ignores timer requests if the system supports it. */
	struct { unsigned long version, control_mask, state_mask; } throttling =
		{THROTTLING_VERSION, IGNORE_TIMER_RESOLUTION, 0};
	void *library;
	port_process_information_call set;
	timeBeginPeriod(1);
	library = LoadLibraryA("kernel32.dll");
	set = library ? (port_process_information_call)GetProcAddress(library, "SetProcessInformation") : 0;
	if (set)
		set(GetCurrentProcess(), PROCESS_POWER_THROTTLING, &throttling, sizeof(throttling));
	/* no window for a drive that is not ready (SEM_FAILCRITICALERRORS) */
	SetErrorMode(GetErrorMode() | 1);
}

/* ---- the entry point ---- */

/* Look for FILE relative to the program name in argv[0]. */
static int port_is_beside(const char *program, const char *file)
{
	char path[1024];
	const char *at, *name = program;
	size_t i, folder, length = 0;
	for (at = program; *at; at++)
		if (*at == '\\' || *at == '/' || *at == ':')
			name = at + 1;
	while (file[length])
		length++;
	folder = (size_t)(name - program);
	if (folder + length >= sizeof(path))
		return 0;
	for (i = 0; i < folder; i++)
		path[i] = program[i];
	*port_text(path + folder, file) = 0;
	return _access(path, 0) == 0;
}

void __cdecl port_windows_start(void)
{
	const port_initializer *p;
	long seconds;
	int argc = 0, status;
	char **argv = 0, **environment = 0;

	/* the main thread's id, for its mark in the threads' places */
	port_main_thread_id = port_thread_id();
	SetUnhandledExceptionFilter(port_crashed);
	port_windows_stack_room();
	port_system_rules();
	if (port_windows_c_library_start(&argc, &argv, &environment) != 0)
	{
		port_say("port windows: the C library could not make the program's arguments\n");
		ExitProcess(255);
	}
	SetConsoleCtrlHandler(port_console_event, 1);
	if (argc > 0 && argv && argv[0])
	{
		/* Let the launcher handle a player's start. It normally runs the
		   game in a separate process and waits for it. It can also reject
		   a mismatched build before starting the game. Only PORT_LAUNCH_NOT
		   lets startup continue in this process. */
		status = port_launch ? port_launch(argc, argv) : PORT_LAUNCH_NOT;
		if (status != PORT_LAUNCH_NOT)
			ExitProcess(status);
		port_report_there = port_is_beside(argv[0], PORT_REPORT_FILE);
	}
	/* the player's settings file, before the watchers and the game ask for settings */
	if (port_settings_load)
		port_settings_load();
	if (port_settings_say)
		port_settings_say();
	/* the places in memory the program cannot do without, before the
	   constructors and main run; it may go on in a new process,
	   whose status this one then ends with */
	if (port_windows_places)
		port_windows_places();
	/* the threads' lines (HALO2_PORT_WINDOWS_NEW_THREADS), before the
	   start-up's own threads begin */
	port_seen_threads_start();
	seconds = port_start_watchers();
	for (p = &port_first_initializer + 1; p < &port_last_initializer; p++)
		if (*p)
			(*p)();
	/* A positive limit announces main even if the watcher failed. port/winplay/faults.py looks for it. */
	if (seconds > 0)
		port_say("port windows: start-up done; calling main\n");
	status = main(argc, argv, environment);
	_flushall();
	exit(status);
}

#endif
