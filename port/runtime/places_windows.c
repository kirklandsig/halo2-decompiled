/* port/runtime/places_windows.c: a start of the program on Windows with
   every fixed place of memory.c held (host_memory.h, "the fixed places").

   A Windows PC lays a program out anew at each start, and other programs
   put libraries of their own into it (an overlay, a screen recorder, a
   virus scanner), all before the program's first instruction. A place the
   port needs may then be taken, and nothing moves what sits there. So the
   start-up (windows/start.c) comes here before anything of the program has
   run:

   - it holds the places. Once held they are the program's: the system
     gives a reserved range to nobody else;
   - where one is taken the program starts itself again: a new process of
     the same program with the same words, folder, settings and open files,
     made stopped, so that nothing has run in it and only the system's
     first library is there. Its places are held from outside, and only
     then it goes on. What is put into it later finds them held, and has to
     go elsewhere. Where a place is taken even then, that process is ended,
     still stopped, and another is made, PORT_AGAIN_MOST at most: each has a
     layout of its own;
   - the first process waits, does nothing more, and ends with the second
     one's status, so whoever started it sees one program. Ctrl+C and the
     text window's closing reach both, and the second one answers them.
     Should the first one be ended from outside, the system ends the second
     one with it (a job object with that rule); not where the system ends
     both itself, at the text window's closing and at a sign-out, since the
     second one may still be writing a save then.

   With no process to be had, or a place taken in each, the program goes on
   as it is; memory.c then says what sits there and ends the game, which
   cannot run so. A 32-bit Windows has no such addresses at all, and no new
   start helps there.

   What it says goes to the standard error only: it is no fault, and the
   game runs. Built only for Windows. */

#ifdef _WIN32

#include "host_windows.h"
#include "runtime.h"
#include "host_memory.h"

#define PORT_IMPORT __declspec(dllimport)

typedef unsigned short port_wide;

/* STARTUPINFOW and PROCESS_INFORMATION */
struct port_start_up
{
	unsigned long size;
	port_wide *reserved, *desktop, *title;
	unsigned long x, y, width, height, columns, rows, colours, flags;
	unsigned short show, more_size;
	void *more, *input, *output, *errors;
};

struct port_process
{
	void *process, *thread;
	unsigned long process_id, thread_id;
};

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
PORT_IMPORT int __stdcall CreateProcessW(const port_wide *program, port_wide *line, void *process_rules,
	void *thread_rules, int inherit, unsigned long flags, void *environment, const port_wide *folder,
	struct port_start_up *start, struct port_process *process);
PORT_IMPORT void *__stdcall GetStdHandle(unsigned long which);
PORT_IMPORT int __stdcall SetHandleInformation(void *handle, unsigned long mask, unsigned long flags);
PORT_IMPORT void *__stdcall CreateJobObjectW(void *rules, const port_wide *name);
PORT_IMPORT int __stdcall SetInformationJobObject(void *job, int kind, void *information, unsigned long size);
PORT_IMPORT int __stdcall AssignProcessToJobObject(void *job, void *process);
PORT_IMPORT unsigned long __stdcall ResumeThread(void *thread);
PORT_IMPORT int __stdcall TerminateProcess(void *process, unsigned int status);
PORT_IMPORT int __stdcall GetExitCodeProcess(void *process, unsigned long *status);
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
#define START_USES_HANDLES 0x100   /* STARTF_USESTDHANDLES */
#define START_HAS_KEY 0x200        /* STARTF_USEHOTKEY */
#define HANDLE_INHERITED 1         /* HANDLE_FLAG_INHERIT */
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
/* a process ended while still stopped (nobody asks for its status) */
#define PORT_NOT_BEGUN 1

/* ---- what sits in a place ---- */

/* what sits in a range, in words: the first part of it that has a name,
   a library's or a file's, without its folder (letters outside ASCII
   become a "?"), or else that there is other memory. (Wine calls a free
   stretch up there reserved, so the first part that is not free may be
   nothing at all; one with a name is always there.) The name is asked of
   ntdll.dll, as the crash report asks it (windows/start.c): kernel32.dll's
   call for it came with Windows 7, and a program that imports it does not
   start on an older one. */
static void port_holder_in(void *process, const void *start, size_t length, char *words, size_t size)
{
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

void PORT_HOST_CALL port_host_place_holder(const void *start, size_t length, char *words, size_t size)
{
	port_holder_in(GetCurrentProcess(), start, length, words, size);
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

/* Ctrl+C, the text window's closing and the like are the second process's
   to answer; this one ends when that one has. The system runs this on a
   thread of its own, which stays to the end: at the window's closing the
   system ends a process as soon as this returns, and a process that ends
   while one of its threads is still starting or ending may lose its status
   (seen under Wine) */
static int port_again_events;
/* the job the second process is in (port_again_job) */
static void *port_again_rule;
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

/* the second process has ended by Ctrl+C: the same one starts the thread
   above in this process, which must run before this ends (a second at
   most: the program can end itself with that status too) */
static void port_again_await_event(void)
{
	const int64_t millisecond = -10000;
	int i;
	for (i = 0; i < 1000 && !__atomic_load_n(&port_again_events, __ATOMIC_ACQUIRE); i++)
		NtWaitForSingleObject(GetCurrentProcess(), 0, &millisecond);
}

/* the rules of the second process's job; 1 when it has them, or there is
   no job */
static int port_again_job_rules(unsigned long flags)
{
	struct port_job_rules rules;
	memset(&rules, 0, sizeof(rules));
	rules.flags = flags;
	return !port_again_rule || SetInformationJobObject(port_again_rule, JOB_RULES, &rules, sizeof(rules));
}

/* a job whose processes the system ends when its last handle is closed.
   This process has the only one and never closes it, so the program does
   not go on without the process it was started as. Where there is none to
   be had, or the second process cannot be put into it (a Windows before 8
   takes a process into one job only, and whatever started this one may
   have put it into another), the program goes on all the same */
static void port_again_job(void)
{
	port_again_rule = CreateJobObjectW(NULL, NULL);
	port_again_job_rules(JOB_ENDS_AT_CLOSE);
}

/* a standard handle the new process may use too */
static void *port_again_handle(unsigned long which)
{
	void *handle = GetStdHandle(which);
	if (handle && handle != (void *)-1)
		SetHandleInformation(handle, HANDLE_INHERITED, HANDLE_INHERITED);
	return handle;
}

/* the places held in a process that has not begun: the number of the first
   that is taken, or -1 */
static int port_hold_in(void *process, const struct port_host_place *places, int count)
{
	int i;
	for (i = 0; i < count; i++)
		if (VirtualAllocEx(process, places[i].start, places[i].length, PORT_HOST_MEM_RESERVE, NO_ACCESS) != places[i].start)
			return i;
	return -1;
}

/* starts the program again; returns only when that did not work, with the
   starts made */
static int port_start_again(const struct port_host_place *places, int count, const char *holder)
{
	static port_wide program[32768], line[32768];
	const port_wide *given = GetCommandLineW();
	struct port_start_up start;
	struct port_process made;
	unsigned long length = GetModuleFileNameW(NULL, program, 32768), status = PORT_NOT_BEGUN, i;
	char setting[200];
	int tries, taken;
	if (!length || length >= 32768 || !given)
		return 0;
	port_again_job();
	for (tries = 1; tries <= PORT_AGAIN_MOST; tries++)
	{
		snprintf(setting, sizeof(setting), PORT_AGAIN_SETTING "=%d %s", tries, holder);
		_putenv(setting);
		/* the call may write in the line it is given */
		for (i = 0; i < 32767 && given[i]; i++)
			line[i] = given[i];
		line[i] = 0;
		/* as this process was started: the C library's own open files are
		   in what the start-up's words carry */
		GetStartupInfoW(&start);
		/* a shortcut's key is given in the place of the standard input's
		   handle, and the system takes one of the two (the key brings this
		   process's own window to the front) */
		start.flags = (start.flags & ~START_HAS_KEY) | START_USES_HANDLES;
		start.input = port_again_handle((unsigned long)-10);
		start.output = port_again_handle((unsigned long)-11);
		start.errors = port_again_handle((unsigned long)-12);
		if (!CreateProcessW(program, line, NULL, NULL, 1, CREATED_STOPPED, NULL, NULL, &start, &made))
			break;
		taken = port_hold_in(made.process, places, count);
		if (taken < 0)
		{
			if (port_again_rule)
				AssignProcessToJobObject(port_again_rule, made.process);
			SetConsoleCtrlHandler(port_again_event, 1);
			SetProcessShutdownParameters(ENDED_LAST, 0);
			if (ResumeThread(made.thread) != (unsigned long)-1)
			{
				NtClose(made.thread);
				NtWaitForSingleObject(made.process, 0, NULL);
				GetExitCodeProcess(made.process, &status);
				if (status == ENDED_BY_CTRL_C)
					port_again_await_event();
				/* with no last call of a library's: one an overlay put in
				   here may never come back from its own */
				TerminateProcess(GetCurrentProcess(), status);
			}
			SetConsoleCtrlHandler(port_again_event, 0);
		}
		/* it has not run and never will */
		TerminateProcess(made.process, PORT_NOT_BEGUN);
		NtWaitForSingleObject(made.process, 0, NULL);
		NtClose(made.thread);
		NtClose(made.process);
	}
	if (port_again_rule)
		NtClose(port_again_rule);
	port_again_rule = NULL;
	_putenv(PORT_AGAIN_SETTING "=");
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
	/* a process started from here that lacks one all the same makes no
	   other; nor does one the system gives no such address */
	if (before || port_host_highest_address() < (uintptr_t)places[i].start + places[i].length - 1)
		return;
	port_host_place_holder(places[i].start, places[i].length, holder, sizeof(holder));
	port_places_tried(port_start_again(places, count, holder), holder);
}

#endif
