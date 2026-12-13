/* port: the host side of the system link test (system_link_test.cpp): a
   pause, a steady clock, whole-file writes and reads, which the two
   copies of the game use to hand each other the host's session summary
   and to say they are done, a look at the environment for the tests'
   switches and numbers, an end without exit-time destructors, and a
   fault report (the game test's: where a copy stops). Host code, built for the host's own 32-bit ABI
   with the online folder's RUNTIME_CC (build_test.py); every function is a
   plain C call with the cdecl convention written out, since the test is
   built as a game file is, with the fastcall default.

   Built only when PORT_ONLINE_NATIVE is defined, as the test is. */

#ifdef PORT_ONLINE_NATIVE

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <ucontext.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define PORT_LINK_TEST_CALL __attribute__((cdecl))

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
	if (close(file) || rename(temporary, path))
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

/* 1 when the environment has the name, else 0 (the test's switches; the
   game's own headers declare no environment calls) */
int PORT_LINK_TEST_CALL port_link_test_has_setting(const char *name)
{
	return getenv(name) != 0;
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

/* ends the process with the status once the output is out, without the
   exit-time destructors (the game's never run on the console) */
void PORT_LINK_TEST_CALL port_link_test_exit(int status)
{
	fflush(NULL);
	_exit(status);
}

/* a fault report for the tests (the game test's stops): the signal, the
   registers, and every word on the stack, up to its top, that is an
   address in the program's code, each on a line of its own, then an end
   with status 99. It replaces the handler the run image installs at
   start-up, which shows only the first words of the stack. */
extern char __executable_start[], etext[];

static char fault_stack[65536];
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
	fflush(NULL);
	_exit(99);
}

void PORT_LINK_TEST_CALL port_link_test_report_faults(void)
{
	stack_t alternate;
	struct sigaction action;
	char line[512];
	unsigned long here = (unsigned long)&alternate, start, end;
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
	alternate.ss_sp = fault_stack;
	alternate.ss_size = sizeof(fault_stack);
	alternate.ss_flags = 0;
	sigaltstack(&alternate, NULL);
	memset(&action, 0, sizeof(action));
	action.sa_sigaction = fault_report;
	action.sa_flags = SA_SIGINFO | SA_ONSTACK;
	sigaction(SIGILL, &action, NULL);
	sigaction(SIGSEGV, &action, NULL);
	sigaction(SIGFPE, &action, NULL);
	sigaction(SIGBUS, &action, NULL);
}

#else

/* an empty file is not valid C; the test needs the native families */
typedef int port_link_test_host_offline;

#endif
