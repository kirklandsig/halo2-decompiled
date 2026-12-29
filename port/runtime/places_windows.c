/* Reserve the fixed ranges before the game runs. Start at port_windows_places.
   If a range is taken, port_start_again creates a suspended copy and
   reserves its ranges before any other libraries load.
   In port_again_stand_by the parent lets the child run, waits for it
   and exits with its status. If every attempt fails, memory.c handles
   the missing range when it is needed. */

#ifdef _WIN32

#include "host_windows.h"
#include "runtime.h"
#include "host_memory.h"
#include "windows/new_process.h"

#define PORT_IMPORT __declspec(dllimport)

typedef unsigned short port_wide;

/* MEMORY_BASIC_INFORMATION */
struct port_memory_part
{
	void *base, *allocation;
	unsigned long first_protection;
	size_t size;
	unsigned long state, protection, kind;
};

/* JOBOBJECT_EXTENDED_LIMIT_INFORMATION */
struct port_job_rules
{
	int64_t process_time, job_time;
	unsigned long flags;
	size_t working_least, working_most;
	unsigned long processes;
	uintptr_t processors;
	unsigned long priority, scheduling;
	uint64_t counts[6];
	size_t process_memory, job_memory, process_peak, job_peak;
};
typedef char port_job_rules_size[sizeof(struct port_job_rules) == 112 ? 1 : -1];

PORT_IMPORT void __stdcall GetStartupInfoW(struct port_start_up *start);
PORT_IMPORT port_wide *__stdcall GetCommandLineW(void);
PORT_IMPORT unsigned long __stdcall GetModuleFileNameW(void *module, port_wide *name, unsigned long size);
PORT_IMPORT void *__stdcall GetStdHandle(unsigned long which);
PORT_IMPORT void *__stdcall CreateJobObjectW(void *rules, const port_wide *name);
PORT_IMPORT int __stdcall SetInformationJobObject(void *job, int kind, void *information, unsigned long size);
PORT_IMPORT int __stdcall AssignProcessToJobObject(void *job, void *process);
PORT_IMPORT unsigned long __stdcall ResumeThread(void *thread);
PORT_IMPORT int __stdcall TerminateProcess(void *process, unsigned int status);
PORT_IMPORT int __stdcall SetConsoleCtrlHandler(int (__stdcall *handler)(unsigned long event), int add);
PORT_IMPORT int __stdcall SetProcessShutdownParameters(unsigned long level, unsigned long flags);
PORT_IMPORT void *__stdcall GetCurrentProcess(void);
PORT_IMPORT void *__stdcall VirtualAllocEx(void *process, void *address, size_t size, unsigned long type,
	unsigned long protection);
PORT_IMPORT size_t __stdcall VirtualQueryEx(void *process, const void *address, struct port_memory_part *part,
	size_t size);
PORT_IMPORT long __stdcall NtQueryVirtualMemory(void *process, const void *address, int kind, void *data, unsigned long size,
	unsigned long *written);
PORT_IMPORT long __stdcall NtWaitForSingleObject(void *handle, unsigned char alertable, const int64_t *timeout);
PORT_IMPORT long __stdcall NtClose(void *handle);

#define CREATED_STOPPED 0x4        /* CREATE_SUSPENDED */
#define START_HAS_KEY 0x200        /* STARTF_USEHOTKEY */
#define STD_INPUT_HANDLE ((unsigned long)-10)
#define STD_OUTPUT_HANDLE ((unsigned long)-11)
#define STD_ERROR_HANDLE ((unsigned long)-12)
#define JOB_RULES 9                /* JobObjectExtendedLimitInformation */
#define JOB_ENDS_AT_CLOSE 0x2000   /* JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE */
#define NO_ACCESS 0x01             /* PAGE_NOACCESS */
#define ENDED_BY_CTRL_C 0xc000013aul /* STATUS_CONTROL_C_EXIT */
#define EVENT_CLOSE 2              /* CTRL_CLOSE_EVENT; a sign-out and a shutdown have higher numbers */
#define ENDED_LAST 0x100           /* the range that is ended last of all programs at a sign-out; each starts at 0x280 */
#define PART_FREE 0x10000          /* MEM_FREE */
#define PART_PRIVATE 0x20000       /* MEM_PRIVATE */
#define PART_IMAGE 0x1000000       /* MEM_IMAGE */
#define PART_NAME 2                /* the name of the file a part shows */

/* the most new processes made; one is the rule */
#define PORT_AGAIN_MOST 20
/* Capacity of the program name and command line, including the terminator. */
#define PORT_AGAIN_WCHARS 32768
/* the status of a process ended while still stopped, which nobody asks for.
   This program also ends with it if the second one's status cannot be read
   (port_again_stand_by) */
#define PORT_NOT_BEGUN 1

/* ---- what sits in a place ---- */

/* Describe what occupies this range in the current process. Report the
   first library or file by name, dropping the folder and replacing characters
   outside printable ASCII with '?'. Otherwise report other memory or an
   empty range.

   Keep looking past unnamed reservations because Wine can mark free
   space as reserved. Ask ntdll.dll for the name, as the crash report
   does (windows/start_crash.h). Importing the equivalent kernel32.dll
   call would prevent the program from starting before Windows 7. */
void PORT_HOST_CALL port_host_place_holder(const void *start, size_t length, char *words, size_t size)
{
	void *process = GetCurrentProcess();
	uintptr_t at = (uintptr_t)start, end = at + length;
	struct port_memory_part part;
	/* the name's length and room in bytes, where it is, and the name */
	struct { unsigned short length, room; port_wide *text; port_wide letters[600]; } file;
	char name[72];
	unsigned long letters, i, last = 0;
	snprintf(words, size, "nothing sits there now");
	for (; at < end; at = (uintptr_t)part.base + part.size)
	{
		memset(&part, 0, sizeof(part));
		if (!VirtualQueryEx(process, (const void *)at, &part, sizeof(part)) || !part.size)
			return;
		if (part.state == PART_FREE)
			continue;
		memset(&file, 0, sizeof(file));
		if (part.kind != PART_PRIVATE && NtQueryVirtualMemory(process, (const void *)at, PART_NAME, &file, sizeof(file), NULL) >= 0 &&
			file.text && file.length)
			break;
		snprintf(words, size, "other memory of the program sits there");
	}
	if (at >= end)
		return;
	letters = file.length / 2u;
	for (i = 0; i < letters; i++)
		if (file.text[i] == '\\' || file.text[i] == '/')
			last = i + 1;
	for (i = 0; last + i < letters && i + 1 < sizeof(name); i++)
		name[i] = file.text[last + i] >= 0x20 && file.text[last + i] < 0x7f ? (char)file.text[last + i] : '?';
	name[i] = 0;
	snprintf(words, size, part.kind == PART_IMAGE ? "the library %s sits there" : "the file %s sits there", name);
}

/* whether a range is one reservation from its start to its end, as the
   process that started this one makes them */
int port_host_pages_given(const void *start, size_t length)
{
	struct port_memory_part part;
	memset(&part, 0, sizeof(part));
	return VirtualQueryEx(GetCurrentProcess(), start, &part, sizeof(part)) && part.allocation == start &&
		part.base == start && part.size == length && part.state == PORT_HOST_MEM_RESERVE && part.kind == PART_PRIVATE;
}

/* ---- the new start ---- */

/* The parent's event handler leaves Ctrl+C, window closing and similar
   events to the child. The parent normally waits for the child to exit.
   The system runs the handler on a separate thread. That thread waits
   unless the job rules let the parent exit early.
   When the window closes, the system ends the process as soon as its
   handler returns. Under Wine a process can lose its exit status if
   it exits while one of its threads is starting or ending.
   The handler is port_again_event. port_again_events is 1 once the handler
   has begun. It does not count the events. */
static int port_again_events;
/* the job the second process is in (port_again_job) */
static void *port_again_job_handle;
static int port_again_job_rules(unsigned long flags);

static int __stdcall port_again_event(unsigned long event)
{
	__atomic_store_n(&port_again_events, 1, __ATOMIC_RELEASE);
	/* At the text window's closing, a sign-out and a shutdown the system
	   asks each process by itself, one after another, and ends each. Were
	   this one asked first, its end would take the second one along, maybe
	   in the middle of a save. So the rule is lifted, and this one lets
	   itself be ended at once: the second one has all the time it is given
	   for itself. */
	if (event >= EVENT_CLOSE && port_again_job_rules(0))
		return 1;
	NtWaitForSingleObject(GetCurrentProcess(), 0, NULL);
	return 1;
}

/* Wait for the parent's console event handler to start. Try up to
   1,000 waits of one millisecond each.
   When Ctrl+C ends the child, it also starts a handler thread in the
   parent. That thread must run before the parent exits. Limit the wait
   because the child can also return the Ctrl+C exit status on its own. */
static void port_again_await_event(void)
{
	const int64_t millisecond = -10000;
	int i;
	for (i = 0; i < 1000 && !__atomic_load_n(&port_again_events, __ATOMIC_ACQUIRE); i++)
		NtWaitForSingleObject(GetCurrentProcess(), 0, &millisecond);
}

/* Sets the rules for the child's job. Returns true if the system accepts
   the rules or there is no job. */
static int port_again_job_rules(unsigned long flags)
{
	struct port_job_rules rules;
	memset(&rules, 0, sizeof(rules));
	rules.flags = flags;
	return !port_again_job_handle || SetInformationJobObject(port_again_job_handle, JOB_RULES, &rules, sizeof(rules));
}

/* Create a Windows job that ends its processes when the last handle
   closes. The parent keeps the only handle. port_again_stand_by puts
   the child in the job before it runs. The parent tries to lift the rule
   when the console closes, the user signs out or the system shuts down.
   If that fails, the event handler waits for the parent process to end.
   The program continues if it cannot create the job or add the child.
   Before Windows 8 a process can belong to only one job. The program
   that starts the parent may already have put it in another job. */
static void port_again_job(void)
{
	port_again_job_handle = CreateJobObjectW(NULL, NULL);
	port_again_job_rules(JOB_ENDS_AT_CLOSE);
}

/* a standard handle, made inheritable for the new process and later ones */
static void *port_again_handle(unsigned long which)
{
	void *handle = GetStdHandle(which);
	if (handle && handle != (void *)-1)
		SetHandleInformation(handle, HANDLE_INHERITABLE, HANDLE_INHERITABLE);
	return handle;
}

/* Reserves the fixed ranges in the suspended child. Returns 1 if it
   reserves them all and 0 at the first failure. */
static int port_hold_in(void *process, const struct port_host_place *places, int count)
{
	int i;
	for (i = 0; i < count; i++)
		if (VirtualAllocEx(process, places[i].start, places[i].length, PORT_HOST_MEM_RESERVE, NO_ACCESS) != places[i].start)
			return 0;
	return 1;
}

/* what the new process is started with: the same as this one, so that it
   gets the C library's own open files too */
static void port_again_start_up(struct port_start_up *start)
{
	GetStartupInfoW(start);
	/* a shortcut's key is given in the place of the standard input's
	   handle, and the system takes one of the two (the key brings this
	   process's own window to the front) */
	start->flags = (start->flags & ~START_HAS_KEY) | START_USES_HANDLES;
	start->input = port_again_handle(STD_INPUT_HANDLE);
	start->output = port_again_handle(STD_OUTPUT_HANDLE);
	start->errors = port_again_handle(STD_ERROR_HANDLE);
}

/* lets the new process run and ends this one with its status; returns only
   when it cannot be let run */
static void port_again_stand_by(const struct port_process *made)
{
	unsigned long status = PORT_NOT_BEGUN;
	if (port_again_job_handle)
		AssignProcessToJobObject(port_again_job_handle, made->process);
	SetConsoleCtrlHandler(port_again_event, 1);
	SetProcessShutdownParameters(ENDED_LAST, 0);
	if (ResumeThread(made->thread) != (unsigned long)-1)
	{
		NtClose(made->thread);
		NtWaitForSingleObject(made->process, 0, NULL);
		GetExitCodeProcess(made->process, &status);
		if (status == ENDED_BY_CTRL_C)
			port_again_await_event();
		/* with no last call of a library's: one an overlay put in
		   here may never come back from its own */
		TerminateProcess(GetCurrentProcess(), status);
	}
	SetConsoleCtrlHandler(port_again_event, 0);
}

/* Starts the program again. Returns only if no child can run.
   The result counts the children created, including those that the
   parent ends while they are still suspended. */
static int port_start_again(const struct port_host_place *places, int count, const char *holder)
{
	static port_wide program[PORT_AGAIN_WCHARS], line[PORT_AGAIN_WCHARS];
	const port_wide *given = GetCommandLineW();
	struct port_start_up start;
	struct port_process made;
	unsigned long length = GetModuleFileNameW(NULL, program, PORT_AGAIN_WCHARS), i;
	char setting[200];
	int tries;
	if (!length || length >= PORT_AGAIN_WCHARS || !given)
		return 0;
	port_again_job();
	for (tries = 1; tries <= PORT_AGAIN_MOST; tries++)
	{
		snprintf(setting, sizeof(setting), "%d %s", tries, holder);
		setenv(PORT_AGAIN_SETTING, setting, 1);
		/* the call may write in the line it is given */
		for (i = 0; i < PORT_AGAIN_WCHARS - 1 && given[i]; i++)
			line[i] = given[i];
		line[i] = 0;
		port_again_start_up(&start);
		if (!CreateProcessW(program, line, NULL, NULL, 1, CREATED_STOPPED, NULL, NULL, &start, &made))
			break;
		if (port_hold_in(made.process, places, count))
			port_again_stand_by(&made);
		/* it has not run and never will */
		TerminateProcess(made.process, PORT_NOT_BEGUN);
		NtWaitForSingleObject(made.process, 0, NULL);
		NtClose(made.thread);
		NtClose(made.process);
	}
	if (port_again_job_handle)
		NtClose(port_again_job_handle);
	port_again_job_handle = NULL;
	unsetenv(PORT_AGAIN_SETTING);
	return tries - 1;
}

void __cdecl port_windows_places(void)
{
	const struct port_host_place *places;
	char holder[PORT_PLACE_HOLDER], line[400];
	int count, i, before = port_places_before();
	int lacking = port_places_hold(before);
	places = port_host_places(&count);
	if (!lacking)
	{
		if (before)
		{
			const char *there;
			int again = port_host_places_again(&there);
			snprintf(line, sizeof(line), "port runtime: a fixed place of the program was taken as it started (%s), so it "
				"started again by itself and has it now (%d more start%s)\n", there, again, again == 1 ? "" : "s");
			fputs(line, stderr);
			fflush(stderr);
		}
		return;
	}
	for (i = 0; i < count - 1 && places[i].held; i++)
		;
	/* A child that still lacks a range does not start another child.
	   The original process also gives up if the missing range extends
	   past the highest address the system allows. */
	if (before || port_host_highest_address() < (uintptr_t)places[i].start + places[i].length - 1)
		return;
	port_host_place_holder(places[i].start, places[i].length, holder, sizeof(holder));
	port_places_tried(port_start_again(places, count, holder), holder);
}

#endif
