/* port: the host side of the whole-game tests (system_link_test_host.h says
   what each call is for): the clocks, the files that the copies of the game
   hand each other, numbers from the environment, the program's end and the
   report of a fault. Plain C, built with this folder's RUNTIME_CC
   (build_test.py) on Linux and probe.py's WINDOWS_PORT_CC on Windows.

   A Windows program gets the C library's names from the runtime's host layer
   (port/runtime/windows). Windows has its own code here for retrying file
   replacement, ending the program and reporting faults. Like every host file,
   it imports no system call that the game's objects also define
   (docs/how_it_works.md, "On Windows: the host side").

   The shared calls come first, followed by the Windows and Linux fault
   reports. To see what a fault does, start with
   port_link_test_report_faults and go on to the fault_report above it. */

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

/* Returns the low 32 bits of the wall clock in milliseconds so copies on
   one machine can compare times. Under Wine, a Windows program uses the raw
   monotonic clock for steady time. It drifts from the steady clock that POSIX
   programs use, by 67 seconds on one machine after 64 days of uptime.
   Use port_link_test_milliseconds for waits because someone can change
   the wall clock during a run. */
unsigned int PORT_LINK_TEST_CALL port_link_test_shared_milliseconds(void)
{
	struct timespec now;
	clock_gettime(CLOCK_REALTIME, &now);
	return (unsigned int)((unsigned long long)now.tv_sec * 1000u + (unsigned long long)(now.tv_nsec / 1000000));
}

/* the file from put in the place of to, replacing it; 1 when done. On Windows
   another program, such as a virus scanner, may hold a file for a moment, and
   the rename fails meanwhile. This loop calls rename up to 200 times and
   waits 10 ms after each failure. The host layer also retries within rename. */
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

/* Writes size bytes to path as a whole file. Writes to a file beside it first,
   then renames it so that a reader never sees part of the file. */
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

/* Reads up to size bytes from path and returns the count, or -1 if the file cannot be opened. */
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

/* Reads a decimal integer from the environment, or returns fallback if the setting is missing or starts with no number. */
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

/* Prints how many SSE instructions the runtime carried out itself because their
   memory operand was not aligned (host_faults.h), and at how many places in the
   code (up to 64). Prints nothing when there were none. The count includes
   packed arithmetic, which the line calls moves too. The runtime names each of
   those places on its first fix-up. Keep the wording below in sync with
   symbolize_fixups in system_link_game_test.py. */
static void sse_fixup_summary(void)
{
	unsigned long places = 0, instructions = port_sse_fixup_count(&places);
	if (instructions)
		fprintf(stderr, "sse fix-up: %lu aligned moves made unaligned, at %lu places\n", instructions, places);
}

/* Prints possible return addresses up to the readable end or the scan limit, whichever comes first. */
static void report_stack_addresses(const unsigned long *word, unsigned long upper, unsigned long low, unsigned long high)
{
	enum { STACK_WORD_LIMIT = 65536 };
	unsigned int i;
	if (!word || (unsigned long)word >= upper)
		return;
	unsigned long count = (upper - (unsigned long)word) / sizeof(*word);
	for (i = 0; i < count && i < STACK_WORD_LIMIT; i++)
	{
		if (word[i] >= low && word[i] < high)
			fprintf(stderr, "fault: stack +0x%05x 0x%08lx\n", i * (unsigned int)sizeof(*word), word[i]);
	}
}

#ifdef _WIN32
__declspec(dllimport) __declspec(noreturn) void __stdcall ExitProcess(unsigned int status);
int __cdecl _flushall(void);
#endif

/* Flushes the output and ends the process with the given status. Skips the
   exit-time functions because the game's static destructors never run on the console.
   Windows tests let the DLLs run their shutdown handlers. The port's Windows
   _exit skips those calls too (runtime/windows/start_exit.h). */
void PORT_LINK_TEST_CALL port_link_test_exit(int status)
{
	sse_fixup_summary();
#ifdef _WIN32
	_flushall();
	ExitProcess((unsigned int)status);
#else
	fflush(NULL);
	_exit(status);
#endif
}

#ifdef _WIN32

/* ---- the Windows fault report ---- */

__declspec(dllimport) void *__stdcall SetUnhandledExceptionFilter(long (__stdcall *filter)(void *information));

/* the image's first byte, where its header begins (the linker's name) */
extern char __ImageBase[];

/* end_before_destructors ends the process from within exit, before the game's
   destructors run. port_link_test_report_faults registers it with on_exit.
   The time limit needs it: it ends the program through exit, on a thread of its
   own (port/runtime/windows/start.c), and the destructors would close the
   connections of a game that is still being played. The port's own start-up
   (port/link/start.cpp), whose place the test takes, does the same. */
extern int __cdecl on_exit(void (__cdecl *function)(int status, void *data), void *data);

static void __cdecl end_before_destructors(int status, void *data)
{
	(void)data;
	port_link_test_exit(status);
}

/* the filter in place before this one: the start-up's crash report */
static long (__stdcall *next_filter)(void *information);

/* Reports an unhandled exception. Prints its code, the registers and
   each address in the program's code found among the first 65536 words
   on the faulting thread's stack.
   When enabled, the runtime's SSE fix-up gets the first chance to fix
   an unaligned operand.
   If the startup crash handler is present, it explains the fault, stops
   the gamepad motors and ends the program with status 3. Without that
   handler, this function ends the program with status 99. */
static long __stdcall fault_report(void *information)
{
	/* The exception record and the 32-bit register context come through separate pointers. */
	enum { EXCEPTION_CODE, EXCEPTION_SITE = 3, PARAMETER_COUNT, ACCESS_ADDRESS = 6 };
	const unsigned long access_violation = 0xc0000005ul;
	enum { CONTEXT_EDI_OFFSET = 0x9c };
	enum { EDI, ESI, EBX, EDX, ECX, EAX, EBP, EIP, CS, EFLAGS, ESP };
	unsigned long *record = ((unsigned long **)information)[0];
	unsigned long *r = (unsigned long *)(((unsigned char **)information)[1] + CONTEXT_EDI_OFFSET);

	/* Locate the code range through the Windows executable's PE header. */
	enum { PE_HEADER_POINTER = 0x3c, PE_OPTIONAL_HEADER = 24, CODE_SIZE = 4, CODE_START = 20 };
	unsigned long base = (unsigned long)__ImageBase;
	const char *pe = __ImageBase + *(const unsigned long *)(__ImageBase + PE_HEADER_POINTER);
	const char *optional = pe + PE_OPTIONAL_HEADER;
	unsigned long low = base + *(const unsigned long *)(optional + CODE_START);
	unsigned long high = low + *(const unsigned long *)(optional + CODE_SIZE);
	unsigned long *word = (unsigned long *)r[ESP], upper, limit;
	/* the top and the bottom of this thread's stack, from its own block of
	   information: the search stays between them */
	__asm__ volatile("movl %%fs:4, %0" : "=r"(upper));
	__asm__ volatile("movl %%fs:8, %0" : "=r"(limit));
	fprintf(stderr, "fault: exception 0x%08lx at 0x%08lx, address 0x%08lx\n", record[EXCEPTION_CODE], record[EXCEPTION_SITE],
		record[EXCEPTION_CODE] == access_violation && record[PARAMETER_COUNT] >= 2 ? record[ACCESS_ADDRESS] : 0ul);
	fprintf(stderr, "fault: eax %08lx ebx %08lx ecx %08lx edx %08lx esi %08lx edi %08lx ebp %08lx esp %08lx\n",
		r[EAX], r[EBX], r[ECX], r[EDX], r[ESI], r[EDI], r[EBP], r[ESP]);
	/* where the image was loaded, so a script can name the addresses from
	   the link's map */
	fprintf(stderr, "fault: image base 0x%08lx\n", base);
	if ((unsigned long)word >= limit)
		report_stack_addresses(word, upper, low, high);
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

/* ---- the Linux fault report ---- */

/* the end of the memory that holds the address and can be read, or 0 where there
   is none. By plain reads, into room of its own: the fault may have come in the
   middle of an allocation */
static unsigned long readable_end(unsigned long address)
{
	static char map[0x100000];
	int size = port_link_test_read("/proc/self/maps", map, (int)sizeof(map) - 1);
	char *line = map;
	map[size < 0 ? 0 : size] = 0;
	/* a line is "start-end rwxp ...", in hexadecimal */
	while (line && *line)
	{
		char *rest;
		unsigned long start = strtoul(line, &rest, 16), end;
		if (*rest != '-')
			return 0;
		end = strtoul(rest + 1, &rest, 16);
		if (address >= start && address < end)
			return rest[1] == 'r' ? end : 0;
		line = strchr(rest, '\n');
		if (line)
			line++;
	}
	return 0;
}

/* the program's code, by the linker's names */
extern char __executable_start[], etext[];

/* The report of a fault: the signal, the registers, and a line for each address
   in the program's code among up to 65536 words on the faulting thread's stack;
   then the end, with status 99.
   It replaces the run image's startup handler, which lists only the first
   64 stack words by default.
   It runs on the thread's alternate signal stack if one is available
   (host_faults.h). Without one, a stack overflow can prevent the report.
   Where the thread's own stack has run out, the stack pointer is
   outside it and there are no such lines. */
static void fault_report(int signal_number, siginfo_t *info, void *context)
{
	ucontext_t *state = (ucontext_t *)context;
	greg_t *r = state->uc_mcontext.gregs;
	unsigned long *word = (unsigned long *)r[REG_ESP];
	unsigned int low = (unsigned int)__executable_start, high = (unsigned int)etext;
	unsigned long top = readable_end((unsigned long)word);
	fprintf(stderr, "fault: signal %d at 0x%08x, address %p\n", signal_number, (unsigned int)r[REG_EIP],
		info->si_addr);
	fprintf(stderr, "fault: eax %08x ebx %08x ecx %08x edx %08x esi %08x edi %08x ebp %08x esp %08x\n",
		(unsigned int)r[REG_EAX], (unsigned int)r[REG_EBX], (unsigned int)r[REG_ECX],
		(unsigned int)r[REG_EDX], (unsigned int)r[REG_ESI], (unsigned int)r[REG_EDI],
		(unsigned int)r[REG_EBP], (unsigned int)r[REG_ESP]);
	report_stack_addresses(word, top, low, high);
	port_link_test_exit(99);
}

void PORT_LINK_TEST_CALL port_link_test_report_faults(void)
{
	struct sigaction action;
	memset(&action, 0, sizeof(action));
	action.sa_sigaction = fault_report;
	action.sa_flags = SA_SIGINFO | SA_ONSTACK;
	sigaction(SIGILL, &action, NULL);
	sigaction(SIGSEGV, &action, NULL);
	sigaction(SIGFPE, &action, NULL);
	sigaction(SIGBUS, &action, NULL);
	port_sse_fixup_install();              /* back in front of the report if enabled */
}

#endif /* _WIN32 */

#else

/* an empty file is not valid C; the tests need the native families */
typedef int port_link_test_host_offline;

#endif
