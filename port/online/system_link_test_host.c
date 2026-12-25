/* port: the host side of the system link test (system_link_test.cpp): a
   pause, a steady clock, whole-file writes and reads, which the two
   copies of the game use to hand each other the host's session summary
   and to say they are done, a look at the environment for the tests'
   switches and numbers, an end without exit-time destructors, and a
   fault report (the game test's: where a copy stops), behind the runtime's
   fix-up of aligned SSE moves (port/runtime/host_faults.h). Host code, built
   for the host's own 32-bit ABI with the online folder's RUNTIME_CC
   (build_test.py); every function is a plain C call with the cdecl convention
   written out, since the test is built as a game file is, with the fastcall
   default.

   On Windows (_WIN32: the tests' --windows mode, which links the test with
   the port's Windows image) the file is built as the Windows image builds
   a port C file, over the runtime's stand-in headers (port/runtime/windows,
   whose C and POSIX names come from the runtime's host layer), so the
   pause, the clock, the files and the environment are the same code. The
   rest has a Windows part of its own (below): the end and the fault report
   (an unhandled exception filter in place of the signal handlers). Like the
   rest of the host side (README.md, "On Windows: the host side"), it imports no
   system call the game's objects also define.

   Built only when PORT_ONLINE_NATIVE is defined, as the test is. */

#ifdef PORT_ONLINE_NATIVE

#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#ifndef _WIN32
#include <signal.h>
#include <ucontext.h>
#endif

#include "../runtime/host_faults.h"
#include "system_link_test_host.h"

void PORT_LINK_TEST_CALL port_link_test_sleep(int milliseconds)
{
	struct timespec pause;
	pause.tv_sec = milliseconds / 1000;
	pause.tv_nsec = (long)(milliseconds % 1000) * 1000000L;
	while (nanosleep(&pause, &pause) && errno == EINTR)
		;
}

unsigned int PORT_LINK_TEST_CALL port_link_test_milliseconds(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (unsigned int)now.tv_sec * 1000u + (unsigned int)(now.tv_nsec / 1000000);
}

/* the machine's own clock in milliseconds: the wall clock, cut to 32 bits,
   for times that copies on one machine compare (the game test's late
   client). Every copy reads the same one, POSIX and Windows programs
   alike; the steady clock above is not shared so: under Wine a Windows
   program's steady clock is the host's raw monotonic clock, which drifts
   from the POSIX programs' (by 67 s on a machine up 64 days).
   A step of the wall clock during a run would move such times; the steady
   clock stays the one for waits. */
unsigned int PORT_LINK_TEST_CALL port_link_test_shared_milliseconds(void)
{
	struct timespec now;
	clock_gettime(CLOCK_REALTIME, &now);
	return (unsigned int)((unsigned long long)now.tv_sec * 1000u + (unsigned long long)(now.tv_nsec / 1000000));
}

/* the file from put in the place of to, replacing it; 1 when done. On
   Windows a file another copy has open for reading at that moment cannot
   be replaced (the C library opens files without the sharing that would
   allow it), so the rename is tried again for up to 2 s: a reader keeps a
   file open only for one read. */
static int rename_whole(const char *from, const char *to)
{
#ifdef _WIN32
	int tries;
	for (tries = 0; tries < 200; tries++)
	{
		if (rename(from, to) == 0)
			return 1;
		port_link_test_sleep(10);
	}
	return 0;
#else
	return rename(from, to) == 0;
#endif
}

/* writes size bytes to path whole: to a file beside it first, then
   renamed, so a reader never sees part of it; 0, or -1 */
int PORT_LINK_TEST_CALL port_link_test_write(const char *path, const void *data, int size)
{
	char temporary[4096];
	const char *bytes = (const char *)data;
	int file;
	if (snprintf(temporary, sizeof(temporary), "%s.part", path) >= (int)sizeof(temporary))
		return -1;
	file = open(temporary, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
	if (file < 0)
		return -1;
	while (size > 0)
	{
		ssize_t written = write(file, bytes, (size_t)size);
		if (written < 0 && errno == EINTR)
			continue;
		if (written <= 0)
		{
			close(file);
			unlink(temporary);
			return -1;
		}
		bytes += written;
		size -= (int)written;
	}
	if (close(file) || !rename_whole(temporary, path))
	{
		unlink(temporary);
		return -1;
	}
	return 0;
}

/* reads up to size bytes of path: the count read, or -1 when there is no
   such file */
int PORT_LINK_TEST_CALL port_link_test_read(const char *path, void *data, int size)
{
	char *bytes = (char *)data;
	int total = 0;
	int file = open(path, O_RDONLY | O_CLOEXEC);
	if (file < 0)
		return -1;
	while (total < size)
	{
		ssize_t count = read(file, bytes + total, (size_t)(size - total));
		if (count < 0 && errno == EINTR)
			continue;
		if (count <= 0)
			break;
		total += (int)count;
	}
	close(file);
	return total;
}

/* a whole number from the environment, or fallback when the name is not
   set, is empty or does not start with a number (the game test's seconds
   in the map) */
int PORT_LINK_TEST_CALL port_link_test_setting_number(const char *name, int fallback)
{
	const char *text = getenv(name);
	char *end = NULL;
	long value;
	if (!text || !*text)
		return fallback;
	value = strtol(text, &end, 10);
	return end == text ? fallback : (int)value;
}

/* the last line on the runtime's fix-up of aligned SSE moves, when it made
   any: it reports each place itself, as it makes the first move there */
static void sse_fixup_summary(void)
{
	unsigned long places = 0, moves = port_sse_fixup_moves(&places);
	if (moves)
		fprintf(stderr, "sse fix-up: %lu aligned moves made unaligned, at %lu places\n", moves, places);
}

#ifdef _WIN32

/* ---- on Windows: the end and the fault report ----

   The system's calls here are ones the port's start-up calls too
   (port/runtime/windows/start.c), none a name the game's objects define;
   the C library's two are in both C library DLLs. */

__declspec(dllimport) __declspec(noreturn) void __stdcall ExitProcess(unsigned int status);
__declspec(dllimport) void *__stdcall SetUnhandledExceptionFilter(long (__stdcall *filter)(void *information));
int __cdecl _flushall(void);

/* the image's own first byte, its PE header behind it (the linker's) */
extern char __ImageBase[];

/* ends the process with the status once the output is out, without the
   exit-time functions (the game's static destructors never run on the
   console) */
void PORT_LINK_TEST_CALL port_link_test_exit(int status)
{
	sse_fixup_summary();
	_flushall();
	ExitProcess((unsigned int)status);
}

/* the time limit ends the program through exit, on a thread of its own
   (port/runtime/windows/start.c). The start-up object the test takes the
   place of (port/link/start.cpp) leaves there before the game's static
   destructors, which would close the connections of a game that is still
   being played; so does this */
extern int __cdecl on_exit(void (__cdecl *function)(int status, void *data), void *data);

static void __cdecl end_before_destructors(int status, void *data)
{
	(void)data;
	port_link_test_exit(status);
}

/* the filter in place before the test's: the start-up's crash report */
static long (__stdcall *next_filter)(void *information);

/* The fault report: the exception, the registers, and every word on the
   faulting thread's stack, up to its top, that is an address in the
   image's code, each on a line of its own (the POSIX part's lines, with the
   exception's code where that part has the signal). Then the start-up's
   crash report, which says it in its own words, stops the gamepads'
   motors and ends the program with its status (3). An unhandled exception
   filter, so an exception the game's own code handles never comes here,
   and the runtime's fix-up (a vectored handler) has had every aligned move
   first. */
static long __stdcall fault_report(void *information)
{
	/* EXCEPTION_POINTERS: the record (its code at offset 0, its address at
	   12, its word count at 16, for an access violation the address it
	   reached for at 24) and the context (x86: edi at 0x9c, then esi, ebx,
	   edx, ecx, eax, ebp, eip, cs, eflags and esp at 0xc4) */
	unsigned long *record = ((unsigned long **)information)[0];
	unsigned long *r = (unsigned long *)(((unsigned char **)information)[1] + 0x9c);
	/* the image's code, from its PE header: the optional header 24 bytes
	   past the signature, with SizeOfCode at 4 and BaseOfCode at 20 */
	unsigned long base = (unsigned long)__ImageBase;
	const char *optional = __ImageBase + *(unsigned long *)(__ImageBase + 0x3c) + 24;
	unsigned long low = base + *(const unsigned long *)(optional + 20);
	unsigned long high = low + *(const unsigned long *)(optional + 4);
	unsigned long *word = (unsigned long *)r[10], upper, limit;
	int i;
	/* the thread's stack, from its thread information block (StackBase at
	   4, StackLimit at 8): the scan stays inside it */
	__asm__ volatile("movl %%fs:4, %0" : "=r"(upper));
	__asm__ volatile("movl %%fs:8, %0" : "=r"(limit));
	fprintf(stderr, "fault: exception 0x%08lx at 0x%08lx, address 0x%08lx\n", record[0], record[3],
		record[0] == 0xc0000005ul && record[4] >= 2 ? record[6] : 0ul);
	fprintf(stderr, "fault: eax %08lx ebx %08lx ecx %08lx edx %08lx esi %08lx edi %08lx ebp %08lx esp %08lx\n",
		r[5], r[2], r[4], r[3], r[1], r[0], r[6], r[10]);
	/* where the image was loaded, so a script can name the addresses from
	   the link's map */
	fprintf(stderr, "fault: image base 0x%08lx\n", base);
	if ((unsigned long)word < limit || (unsigned long)word >= upper)
		word = 0;
	for (i = 0; word && i < 65536 && (unsigned long)&word[i] + 4 <= upper; i++)
	{
		if (word[i] >= low && word[i] < high)
			fprintf(stderr, "fault: stack +0x%05x 0x%08lx\n", i * 4, word[i]);
	}
	sse_fixup_summary();
	_flushall();
	if (next_filter)
		return next_filter(information);
	ExitProcess(99);
}

void PORT_LINK_TEST_CALL port_link_test_report_faults(void)
{
	next_filter = (long (__stdcall *)(void *))SetUnhandledExceptionFilter(fault_report);
	on_exit(end_before_destructors, 0);
}

#else

/* ends the process with the status once the output is out, without the
   exit-time destructors (the game's never run on the console) */
void PORT_LINK_TEST_CALL port_link_test_exit(int status)
{
	sse_fixup_summary();
	fflush(NULL);
	_exit(status);
}

/* a fault report for the tests (the game test's stops): the signal, the
   registers, and every word on the stack, up to its top, that is an
   address in the program's code, each on a line of its own, then an end
   with status 99. It runs on the alternate signal stack that the runtime
   gives each thread (host_faults.h). */
extern char __executable_start[], etext[];

static unsigned long stack_ceiling;

static void fault_report(int signal_number, siginfo_t *info, void *context)
{
	ucontext_t *state = (ucontext_t *)context;
	greg_t *r = state->uc_mcontext.gregs;
	unsigned int *word = (unsigned int *)r[REG_ESP];
	unsigned int low = (unsigned int)__executable_start, high = (unsigned int)etext;
	int i;
	fprintf(stderr, "fault: signal %d at 0x%08x, address %p\n", signal_number, (unsigned int)r[REG_EIP],
		info->si_addr);
	fprintf(stderr, "fault: eax %08x ebx %08x ecx %08x edx %08x esi %08x edi %08x ebp %08x esp %08x\n",
		(unsigned int)r[REG_EAX], (unsigned int)r[REG_EBX], (unsigned int)r[REG_ECX],
		(unsigned int)r[REG_EDX], (unsigned int)r[REG_ESI], (unsigned int)r[REG_EDI],
		(unsigned int)r[REG_EBP], (unsigned int)r[REG_ESP]);
	for (i = 0; i < 65536 && (unsigned long)&word[i] + 4 <= stack_ceiling; i++)
	{
		if (word[i] >= low && word[i] < high)
			fprintf(stderr, "fault: stack +0x%05x 0x%08x\n", i * 4, word[i]);
	}
	sse_fixup_summary();
	fflush(NULL);
	_exit(99);
}

void PORT_LINK_TEST_CALL port_link_test_report_faults(void)
{
	struct sigaction action;
	char line[512];
	unsigned long here = (unsigned long)&action, start, end;
	/* the end of the calling thread's stack (the main thread's), from the
	   process's own map */
	FILE *maps = fopen("/proc/self/maps", "r");
	stack_ceiling = here;
	if (maps)
	{
		while (fgets(line, sizeof(line), maps))
			if (sscanf(line, "%lx-%lx", &start, &end) == 2 && here >= start && here < end)
				stack_ceiling = end;
		fclose(maps);
	}
	memset(&action, 0, sizeof(action));
	action.sa_sigaction = fault_report;
	action.sa_flags = SA_SIGINFO | SA_ONSTACK;
	sigaction(SIGILL, &action, NULL);
	sigaction(SIGSEGV, &action, NULL);
	sigaction(SIGFPE, &action, NULL);
	sigaction(SIGBUS, &action, NULL);
	port_sse_fixup_install();              /* in front of the report again */
}

#endif /* _WIN32 */

#else

/* an empty file is not valid C; the test needs the native families */
typedef int port_link_test_host_offline;

#endif
