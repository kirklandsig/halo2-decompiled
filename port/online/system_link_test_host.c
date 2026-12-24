/* port: the host side of the system link test (system_link_test.cpp): a
   pause, a steady clock, whole-file writes and reads, which the two
   copies of the game use to hand each other the host's session summary
   and to say they are done, a look at the environment for the tests'
   switches and numbers, an end without exit-time destructors, and a
   fault report (the game test's: where a copy stops), with a fix-up of
   aligned SSE moves at addresses not on a 16-byte boundary (stop 10).
   Host code, built for the host's own 32-bit ABI
   with the online folder's RUNTIME_CC (build_test.py); every function is a
   plain C call with the cdecl convention written out, since the test is
   built as a game file is, with the fastcall default.

   On Windows (_WIN32: the tests' --windows mode, which links the test with
   the port's Windows image) the file is built as the Windows image builds
   a port C file, over the runtime's stand-in headers (port/runtime/windows,
   whose C and POSIX names come from the runtime's host layer), so the
   pause, the clock, the files and the environment are the same code. The
   rest has a Windows part of its own (below): the end, the fault report
   (an unhandled exception filter in place of the signal handlers) and the
   fix-up's count, which comes from the runtime's own fix-up
   (port/runtime/sse_fixup.c), in every Windows image. Like the rest of the
   host side (README.md, "On Windows: the host side"), it imports no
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
#include <sys/uio.h>
#endif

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

#ifdef _WIN32

/* ---- on Windows: the end, the fault report and the fix-up's count ----

   The system's calls here are ones the port's start-up calls too
   (port/runtime/windows/start.c), none a name the game's objects define;
   the C library's two are in both C library DLLs. */

#include "../runtime/host_faults.h"

__declspec(dllimport) __declspec(noreturn) void __stdcall ExitProcess(unsigned int status);
__declspec(dllimport) void *__stdcall SetUnhandledExceptionFilter(long (__stdcall *filter)(void *information));
int __cdecl _flushall(void);
int __cdecl _putenv(const char *setting);

/* the image's own first byte, its PE header behind it (the linker's) */
extern char __ImageBase[];

/* the fix-up's last line, when it made any moves: the runtime's fix-up
   reports each place itself, as it makes the first move there */
static void sse_fixup_summary(void)
{
	char line[160];
	unsigned long places = 0, moves = port_sse_fixup_moves(&places);
	if (moves == 0)
		return;
	snprintf(line, sizeof(line), "sse fix-up: %lu aligned moves made unaligned, at %lu places\n", moves, places);
	_flushall();
	_write(2, line, (unsigned int)strlen(line));
}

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
	/* the test's switch for the fix-up (PORT_TEST_SSE_FIXUP=0: off) is
	   the runtime's own here: set, and the fix-up taken away */
	const char *fixup = getenv("PORT_TEST_SSE_FIXUP");
	if (fixup && strcmp(fixup, "0") == 0)
	{
		_putenv("HALO2_PORT_SSE_FIXUP=0");
		port_sse_fixup_install();
	}
	next_filter = (long (__stdcall *)(void *))SetUnhandledExceptionFilter(fault_report);
	on_exit(end_before_destructors, 0);
}

#else

/* the aligned moves' fix-up's last line, when it did any (below) */
static void sse_fixup_summary(void);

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
   with status 99. It replaces the handler the run image installs at
   start-up, which shows only the first words of the stack. */
extern char __executable_start[], etext[];

static char fault_stack[65536];
static unsigned long stack_ceiling;

/* The fix-up of aligned SSE moves (README.md, stop 10). The console's
   compiler happens to put some of the game's stack buffers on a 16-byte
   boundary, and the game's code then reads the objects it builds in them
   with aligned SSE moves; the port's compiler owes a char array no
   alignment, so such a move faults (a general protection fault: SIGSEGV
   with SI_KERNEL and no address). When the faulting instruction is one of
   the aligned moves below and its memory operand is not on a 16-byte
   boundary, the handler makes the move itself, unaligned, with the XMM
   register in the signal frame's FXSAVE image, and the copy goes on after
   the instruction. Each new place is reported once with its callers (by
   the frame pointer chain: the game's code is built at -O0), the count
   at each power of two and at the end. PORT_TEST_SSE_FIXUP=0 turns it
   off, so the move faults as before. Moves only: 0f 28 and 0f 29 (movaps,
   movapd with 66), 0f 2b (movntps, movntpd with 66), 66 0f 6f and
   66 0f 7f (movdqa), 66 0f e7 (movntdq). Memory is read and written with
   process_vm_readv and process_vm_writev on the process itself, so a
   move to or from an address that is not mapped fails here and is
   reported as the fault it is. */
#define SSE_FIXUP_PLACES 64
#define SSE_FIXUP_CALLERS 16
/* in the signal frame's floating point state (the kernel's 32-bit layout):
   the 16-bit word that is 0 when the FXSAVE image follows, and the first
   XMM register in that image */
#define FPSTATE_MAGIC 110
#define FPSTATE_XMM 272

static int sse_fixup_on;
static unsigned int sse_fixup_total;
static unsigned int sse_fixup_place[SSE_FIXUP_PLACES];
static int sse_fixup_places;

static void fixup_note(const char *text)
{
	size_t left = strlen(text);
	while (left > 0)
	{
		ssize_t written = write(2, text, left);
		if (written <= 0)
			break;
		text += written;
		left -= (size_t)written;
	}
}

/* 16 bytes from or to an address of the process; 1 when all were moved */
static int move_checked(void *local_bytes, unsigned long address, int store)
{
	struct iovec local, remote;
	local.iov_base = local_bytes;
	local.iov_len = 16;
	remote.iov_base = (void *)address;
	remote.iov_len = 16;
	if (store)
		return process_vm_writev(getpid(), &local, 1, &remote, 1, 0) == 16;
	return process_vm_readv(getpid(), &local, 1, &remote, 1, 0) == 16;
}

static int sse_fixup(siginfo_t *info, ucontext_t *state)
{
	static const int registers[8] = {REG_EAX, REG_ECX, REG_EDX, REG_EBX, REG_ESP, REG_EBP, REG_ESI, REG_EDI};
	greg_t *r = state->uc_mcontext.gregs;
	unsigned char *code = (unsigned char *)r[REG_EIP];
	unsigned char *fp = (unsigned char *)state->uc_mcontext.fpregs;
	unsigned int at = (unsigned int)r[REG_EIP], total, low, high;
	unsigned char modrm, mod, reg, rm, op;
	unsigned long address;
	int prefix_66 = 0, store, i;
	char line[200];
	if (!sse_fixup_on || info->si_code != SI_KERNEL || !fp || *(unsigned short *)(fp + FPSTATE_MAGIC) != 0)
		return 0;
	low = (unsigned int)__executable_start;
	high = (unsigned int)etext;
	if (at < low || at + 16 > high)
		return 0;
	if (*code == 0x66)
	{
		prefix_66 = 1;
		code++;
	}
	if (*code++ != 0x0f)
		return 0;
	op = *code++;
	switch (op)
	{
	case 0x28:
		store = 0;
		break;
	case 0x29: case 0x2b:
		store = 1;
		break;
	case 0x6f:
		if (!prefix_66)
			return 0;
		store = 0;
		break;
	case 0x7f: case 0xe7:
		if (!prefix_66)
			return 0;
		store = 1;
		break;
	default:
		return 0;
	}
	/* the memory operand: ModRM, then SIB and displacement (32-bit
	   addressing; mod 3 is a register, which never faults this way) */
	modrm = *code++;
	mod = modrm >> 6;
	reg = (modrm >> 3) & 7;
	rm = modrm & 7;
	if (mod == 3)
		return 0;
	if (rm == 4)
	{
		unsigned char sib = *code++;
		int scale = sib >> 6, index = (sib >> 3) & 7, base = sib & 7;
		if (base == 5 && mod == 0)
		{
			address = *(unsigned int *)code;
			code += 4;
		}
		else
			address = (unsigned long)(unsigned int)r[registers[base]];
		if (index != 4)
			address += (unsigned long)(unsigned int)r[registers[index]] << scale;
	}
	else if (rm == 5 && mod == 0)
	{
		address = *(unsigned int *)code;
		code += 4;
	}
	else
		address = (unsigned long)(unsigned int)r[registers[rm]];
	if (mod == 1)
	{
		address += (unsigned long)(long)(signed char)*code;
		code += 1;
	}
	else if (mod == 2)
	{
		address += (unsigned long)(long)*(int *)code;
		code += 4;
	}
	address &= 0xffffffffUL;
	if ((address & 15) == 0 || !move_checked(fp + FPSTATE_XMM + reg * 16, address, store))
		return 0;
	total = __sync_add_and_fetch(&sse_fixup_total, 1);
	/* a new place: noted once with its callers (two threads at two new
	   places at once may race for a slot; the count stays right) */
	for (i = 0; i < sse_fixup_places && sse_fixup_place[i] != at; i++)
		;
	if (i == sse_fixup_places && i < SSE_FIXUP_PLACES)
	{
		unsigned int frame = (unsigned int)r[REG_EBP], words[2];
		int k;
		sse_fixup_place[i] = at;
		sse_fixup_places = i + 1;
		snprintf(line, sizeof(line), "sse fix-up: place 0x%08x, %s 0x%08lx (%s0f %02x xmm%d), move %u (%u ms)\n",
			at, store ? "a store to" : "a load from", address, prefix_66 ? "66 " : "", op, reg, total,
			port_link_test_milliseconds());
		fixup_note(line);
		for (k = 0; k < SSE_FIXUP_CALLERS && frame && (frame & 3) == 0; k++)
		{
			struct iovec local, remote;
			local.iov_base = words;
			local.iov_len = sizeof(words);
			remote.iov_base = (void *)(unsigned long)frame;
			remote.iov_len = sizeof(words);
			if (process_vm_readv(getpid(), &local, 1, &remote, 1, 0) != (ssize_t)sizeof(words))
				break;
			if (words[1] >= low && words[1] < high)
			{
				snprintf(line, sizeof(line), "sse fix-up: caller 0x%08x\n", words[1]);
				fixup_note(line);
			}
			if (words[0] <= frame)
				break;
			frame = words[0];
		}
	}
	if (total >= 2 && (total & (total - 1)) == 0)
	{
		snprintf(line, sizeof(line), "sse fix-up: %u moves so far (%u ms)\n", total, port_link_test_milliseconds());
		fixup_note(line);
	}
	r[REG_EIP] = (greg_t)(unsigned long)code;
	return 1;
}

static void sse_fixup_summary(void)
{
	char line[160];
	if (sse_fixup_total == 0)
		return;
	snprintf(line, sizeof(line), "sse fix-up: %u aligned moves made unaligned, at %d places\n",
		sse_fixup_total, sse_fixup_places);
	fflush(NULL);
	fixup_note(line);
}

static void fault_report(int signal_number, siginfo_t *info, void *context)
{
	ucontext_t *state = (ucontext_t *)context;
	greg_t *r = state->uc_mcontext.gregs;
	unsigned int *word = (unsigned int *)r[REG_ESP];
	unsigned int low = (unsigned int)__executable_start, high = (unsigned int)etext;
	int i;
	if (signal_number == SIGSEGV && sse_fixup(info, state))
		return;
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
	/* the aligned moves' fix-up: on unless the environment says 0 */
	sse_fixup_on = !(getenv("PORT_TEST_SSE_FIXUP") && strcmp(getenv("PORT_TEST_SSE_FIXUP"), "0") == 0);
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

#endif /* _WIN32 */

#else

/* an empty file is not valid C; the test needs the native families */
typedef int port_link_test_host_offline;

#endif
