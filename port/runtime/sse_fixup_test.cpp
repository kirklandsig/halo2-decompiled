/* port/runtime/sse_fixup_test.cpp: the test of the runtime's fix-up of
   SSE instructions at unaligned addresses (sse_fixup.c, host_faults.h), built as a game object
   is (port/runtime/test.py), on Linux and as a Windows program under Wine.

   Each move the fix-up makes is run at an address that is not on a 16-byte
   boundary, by an instruction written here (inline assembly, so each form
   of the memory operand is the one named): the loads and stores of
   movaps, movapd, movdqa, movntps, movntpd and movntdq, with a base, a
   displacement of 8 and 32 bits, an index with each scale, an address
   alone, an index with no base, the stack pointer and the frame pointer
   as base. The test checks the 16 bytes moved, the bytes around them, the
   other registers, the flags, and the count. Then the game's own shape of
   the fault: an object built in a char buffer at an address 4 past a
   16-byte boundary and read at -O0, as havok_tree_walk_ray_cells's leaf buffer is
   (port/online/README.md, "What can stop a game or a player"): through the compiler layer's __m128, which
   since -fmax-type-align (port/probe.py) is read with moves that take any
   address and needs no fix-up, and through a structure whose declaration
   states its alignment, as the game's own aligned types do, which keeps
   the aligned moves the fix-up makes. Then
   what the fix-up must leave alone, with a catcher of the test's own as
   the next handler: a computation on memory that is not there, a move to
   or from a page that is not there or not writable, the 16 bytes of a
   store whose end is on a page that refuses it (nothing written), and the
   switch (HALO2_PORT_SSE_FIXUP=0). And a handler set after the fix-up,
   which takes its place until port_sse_fixup_install puts the fix-up in
   front again; a move on another thread; and how a fault the fix-up
   leaves ends a program with nothing else to handle it: on Linux a child
   process ends by SIGSEGV, as without the fix-up; on Windows (the "crash"
   way, HALO2_PORT_TEST_MODE) the start-up's crash report ends it with 3,
   and so it does after a call to address 0 (the "nowhere" way), where the
   fix-up has no instruction to look at.
   On Linux also the program's own interrupt (port_host_interrupt, the
   other call of host_faults.h; the start-up's test covers Windows's), in
   child processes: with the default action the child ends by the
   interrupt signal, also when the signal was ignored or blocked on the
   calling thread, and a handler the child has set runs as at Ctrl+C.
   And on Linux a stack overflow, in child processes too: the
   alternate signal stack each thread is given (port_host_fault_stack: the
   main thread's at the start, a game thread's from CreateThread, a host
   thread's from its own call; HALO2_PORT_FAULT_STACK=0 gives none), and a
   function that calls itself until its thread's stack is gone, on each of
   those threads: the runtime's report of it (one line each, which test.py
   reads), then the process ends as before, by SIGSEGV with the default
   action next, or in a next handler of the test's own that asks for no
   alternate stack (as the run image's report does) and finds itself on
   one; with no alternate stack no handler runs at all. On both hosts the
   call's result on the main thread.

   Last, the packed instructions that compute on memory: each is run on an
   aligned operand, by the processor alone, and on a copy of it at an odd
   address, by the fix-up, on numbers of every kind (none, infinite, tiny,
   negative, whole) and with the ways of rounding a thread can ask for. The
   register and the marks must be the same to the bit.

   The checks print as test.h's do; the standard error has the fix-up's
   own report of each place, which test.py reads (sse_fixup.c). */

#include "test.h"
#include "test_root.h"
#include "host_faults.h"
#include <stdio.h>
#include <xmmintrin.h>

extern "C" char *__cdecl getenv(const char *name);

/* where the test's catcher sends a faulting thread on: the address after
   the instruction, set just before it runs; 0 when no fault is expected */
static volatile unsigned long g_resume;
/* the faults the catcher has seen, and the last one's code (Linux: the
   signal's si_code; Windows: the exception's code) */
static volatile long g_caught;
static volatile unsigned long g_caught_code;

/* ---- the test's own catcher ---- */

#ifdef __ELF__

/* the C library's sigaction (32-bit x86 Linux): the call, the mask, the
   flags, the restorer */
struct test_action
{
	void (__cdecl *call)(int signal_number, void *information, void *context);
	unsigned long mask[32];
	int flags;
	void (__cdecl *restorer)(void);
};
extern "C" int __cdecl sigaction(int signal_number, const test_action *action, test_action *before);
extern "C" void __cdecl _exit(int status);
extern "C" int __cdecl fork(void);
extern "C" int __cdecl waitpid(int process, int *status, int options);
extern "C" int __cdecl mprotect(void *address, unsigned long length, int protection);
extern "C" int __cdecl prctl(int option, ...);
#define TEST_PR_SET_DUMPABLE 4
#define TEST_SIGSEGV 11
#define TEST_SIGINT 2
#define TEST_SIG_BLOCK 0
extern "C" int __cdecl sigprocmask(int how, const unsigned long *set, unsigned long *before);
#define TEST_SA_SIGINFO 4
/* the thread's state: ucontext's 20 bytes, then the registers, EIP the
   15th; the signal's information: number, error, code */
#define TEST_CONTEXT_EIP 76
#define TEST_INFORMATION_CODE 8
#define TEST_SI_KERNEL 0x80
#define TEST_PROT_NONE 0
#define TEST_PROT_READ 1

static void __cdecl test_catch(int signal_number, void *information, void *context)
{
	if (!g_resume)
	{
		printf("FAIL port_sse_fixup_install a fault no check expects (signal %d)\n", signal_number);
		fflush(NULL);
		_exit(1);
	}
	g_caught++;
	g_caught_code = (unsigned long)*(int *)((char *)information + TEST_INFORMATION_CODE);
	*(unsigned long *)((char *)context + TEST_CONTEXT_EIP) = g_resume;
	g_resume = 0;
}

/* the catcher as the SIGSEGV action, in place of whatever was there */
static bool test_catcher_set(void)
{
	test_action action;
	test_fill(&action, 0, sizeof(action));
	action.call = test_catch;
	action.flags = TEST_SA_SIGINFO;
	return sigaction(TEST_SIGSEGV, &action, NULL) == 0;
}

static bool test_protect(void *address, unsigned long length, bool none)
{
	return mprotect(address, length, none ? TEST_PROT_NONE : TEST_PROT_READ) == 0;
}

/* a plain handler (no SA_SIGINFO), for the check that the fix-up calls
   one that was next: it opens the page it is given for reading, once */
static unsigned char *volatile g_plain_page;
static volatile long g_plain;

static void __cdecl test_plain(int signal_number)
{
	unsigned char *page = g_plain_page;
	g_plain_page = 0;
	g_plain++;
	if (!page)
	{
		printf("FAIL port_sse_fixup_install the plain handler called with no page to open (signal %d)\n", signal_number);
		fflush(NULL);
		_exit(1);
	}
	mprotect(page, 0x1000, TEST_PROT_READ);
}

/* the interrupt's handler in the child that sets one: it ends the child
   with a status of its own */
static void __cdecl interrupt_heard(int signal_number)
{
	_exit(signal_number == TEST_SIGINT ? 7 : 8);
}

/* the handler of a program whose end never finishes: it returns, and nothing
   ends the child */
static void __cdecl interrupt_kept(int signal_number)
{
	(void)signal_number;
}

/* ---- a stack overflow (Linux) ---- */

/* the C library's alternate signal stack (stack_t: the stack, the flags,
   the size), and its threads (pthread_t is a word) */
struct test_stack
{
	void *at;
	int flags;
	unsigned long size;
};
extern "C" int __cdecl sigaltstack(const test_stack *stack, test_stack *before);
extern "C" int __cdecl pthread_create(unsigned long *thread, const void *attributes, void *(__cdecl *routine)(void *),
	void *argument);
extern "C" int __cdecl pthread_join(unsigned long thread, void **result);
extern "C" int __cdecl mincore(void *address, unsigned long length, unsigned char *pages);
#define TEST_SS_ONSTACK 1
#define TEST_SS_DISABLE 2
#define TEST_INFORMATION_ADDRESS 12
#define TEST_CONTEXT_ESP 48
#define TEST_FAULT_STACK_LEAST 0x10000ul

static volatile int g_never;
/* where the last frame lay: its array and its frame pointer */
static char *volatile g_frame;
static void *volatile g_frame_pointer;

/* a function that calls itself with frames of over 1,000 bytes until its
   thread's stack is gone (the sum after the call keeps each frame). The
   array's address and the frame's are taken, so the compiler keeps the
   whole array and a frame pointer, as the game's code built at -O0 does
   (the report's callers come from the frame pointer chain) */
static int __cdecl test_deeper(int depth)
{
	char frame[1000];
	frame[0] = (char)depth;
	frame[999] = (char)(depth >> 8);
	g_frame = frame;
	g_frame_pointer = __builtin_frame_address(0);
	if (g_never)
		return 0;
	return test_deeper(depth + 1) + g_frame[0] + frame[999];
}

/* a next handler of the test's own, as the run image's report is set (no
   SA_ONSTACK): the fix-up in front calls it; it ends the child with 3
   when it runs on an alternate stack and the fault's address lies within
   64 KB of the stack pointer, 6 when not on one, 7 for another address */
static void __cdecl test_overflow_heard(int signal_number, void *information, void *context)
{
	test_stack now;
	unsigned long address = *(unsigned long *)((char *)information + TEST_INFORMATION_ADDRESS);
	unsigned long pointer = *(unsigned long *)((char *)context + TEST_CONTEXT_ESP);
	if (sigaltstack(NULL, &now) != 0 || !(now.flags & TEST_SS_ONSTACK))
		_exit(6);
	_exit(address + 0x10000 >= pointer && address < pointer + 0x10000 ? 3 : 7);
}

/* the child's next handler: the default action, or the test's own */
static void test_overflow_next(bool own)
{
	test_action action;
	test_fill(&action, 0, sizeof(action));
	if (own)
	{
		action.call = test_overflow_heard;
		action.flags = TEST_SA_SIGINFO;
	}
	sigaction(TEST_SIGSEGV, &action, NULL);
	port_sse_fixup_install();
}

/* a game thread (CreateThread) whose stack runs out */
static DWORD WINAPI test_overflow_game_thread(void *parameter)
{
	return (DWORD)test_deeper(0);
}

/* a host thread (pthread_create) whose stack runs out after its call */
static void *__cdecl test_overflow_host_thread(void *parameter)
{
	port_host_fault_stack();
	return (void *)(unsigned long)test_deeper(0);
}

/* what a thread finds: its alternate stack before and after the call,
   the call's results, the stack a second call leaves, and whether a read
   of the page below the stack it was given faulted (to the catcher) */
struct test_thread_stacks
{
	test_stack before, after, again;
	int given, given_again;
	bool below_faults;
};
static test_thread_stacks g_host_stacks;
static test_stack g_game_stack;

static void *__cdecl test_host_stacks(void *parameter)
{
	test_thread_stacks *seen = (test_thread_stacks *)parameter;
	sigaltstack(NULL, &seen->before);
	seen->given = port_host_fault_stack();
	sigaltstack(NULL, &seen->after);
	seen->given_again = port_host_fault_stack();
	sigaltstack(NULL, &seen->again);
	if (seen->given == 1 && !(seen->after.flags & TEST_SS_DISABLE))
	{
		long caught = g_caught;
		const char *below = (const char *)seen->after.at - 4;
		__asm__ __volatile__(
			"movl $1f, %[resume]\n\t"
			"movl (%[below]), %%eax\n"
			"1:\n\t"
			"movl $0, %[resume]"
			: [resume] "=m"(g_resume)
			: [below] "r"(below)
			: "eax", "memory");
		seen->below_faults = g_caught == caught + 1;
	}
	return NULL;
}

static DWORD WINAPI test_game_stack(void *parameter)
{
	sigaltstack(NULL, &g_game_stack);
	return 0;
}

/* 1 when the page at address is mapped */
static bool test_mapped(void *address)
{
	unsigned char page = 0;
	return mincore((void *)((unsigned long)address & ~0xffful), 0x1000, &page) == 0;
}

/* a child that overflows a stack: on the main thread (0), a game thread
   (1) or a host thread (2), with the test's own handler next or the
   default action; its status (-1 when it could not be had) */
static int test_overflow_child(int where, bool own, bool no_stack)
{
	fflush(NULL);
	int child = fork();
	if (child == 0)
	{
		prctl(TEST_PR_SET_DUMPABLE, 0);
		if (no_stack)
			setenv("HALO2_PORT_FAULT_STACK", "0", 1);
		test_overflow_next(own);
		if (where == 0)
			test_deeper(0);
		else if (where == 1)
		{
			HANDLE thread = CreateThread(NULL, 0x4000, test_overflow_game_thread, NULL, 0, NULL);
			WaitForSingleObject(thread, INFINITE);
		}
		else
		{
			unsigned long thread;
			if (pthread_create(&thread, NULL, test_overflow_host_thread, NULL) == 0)
				pthread_join(thread, NULL);
		}
		_exit(4);
	}
	int status = 0;
	return child > 0 && waitpid(child, &status, 0) == child ? status : -1;
}

#else

extern "C" __declspec(dllimport) void *__stdcall AddVectoredExceptionHandler(unsigned long first,
	long (__stdcall *handler)(void *pointers));
/* the Ex form, which the runtime imports too (test.py's import library
   gives the argument bytes only to the calls the runtime's files import) */
extern "C" __declspec(dllimport) void *__stdcall GetCurrentProcess(void);
extern "C" __declspec(dllimport) int __stdcall VirtualProtectEx(void *process, void *address, unsigned long length,
	unsigned long protection, unsigned long *before);
extern "C" int __cdecl _flushall(void);
/* in the thread's state (CONTEXT, 32-bit x86): EIP */
#define TEST_CONTEXT_EIP 0xb8
#define TEST_PAGE_NOACCESS 0x01
#define TEST_PAGE_READONLY 0x02

static long __stdcall test_catch(void *pointers)
{
	unsigned long *record = ((unsigned long **)pointers)[0];
	unsigned char *context = ((unsigned char **)pointers)[1];
	if (!g_resume)
		return 0;   /* not the test's: on to the next handler */
	g_caught++;
	g_caught_code = record[0];
	*(unsigned long *)(context + TEST_CONTEXT_EIP) = g_resume;
	g_resume = 0;
	return -1;      /* go on at the address set */
}

/* the catcher as the first vectored handler, in front of the fix-up */
static bool test_catcher_set(void)
{
	return AddVectoredExceptionHandler(1, test_catch) != NULL;
}

static bool test_protect(void *address, unsigned long length, bool none)
{
	unsigned long before;
	return VirtualProtectEx(GetCurrentProcess(), address, length, none ? TEST_PAGE_NOACCESS : TEST_PAGE_READONLY,
		&before) != 0;
}

#endif

/* ---- bytes ---- */

static bool test_bytes_are(const unsigned char *bytes, const unsigned char *want, unsigned long count)
{
	for (unsigned long i = 0; i < count; i++)
		if (bytes[i] != want[i])
			return false;
	return true;
}

static bool test_bytes_all(const unsigned char *bytes, unsigned char value, unsigned long count)
{
	for (unsigned long i = 0; i < count; i++)
		if (bytes[i] != value)
			return false;
	return true;
}

/* 16 bytes the moves carry, and a second and third set */
static const unsigned char g_one[16] = {0x10, 0x21, 0x32, 0x43, 0x54, 0x65, 0x76, 0x87,
                                        0x98, 0xa9, 0xba, 0xcb, 0xdc, 0xed, 0xfe, 0x0f};
static const unsigned char g_two[16] = {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08,
                                        0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f, 0x10};
static const unsigned char g_three[16] = {0xf0, 0xe1, 0xd2, 0xc3, 0xb4, 0xa5, 0x96, 0x87,
                                          0x78, 0x69, 0x5a, 0x4b, 0x3c, 0x2d, 0x1e, 0x0f};

/* a 16-byte aligned area: the moves' addresses are offsets into it */
static __declspec(align(16)) unsigned char g_area[0x1200];
/* a 16-byte aligned global the address-alone forms read */
static __declspec(align(16)) unsigned char g_global[64];

/* the area's bytes at offset, filled with the first set, the rest 0xcc */
static unsigned char *test_source(unsigned long offset)
{
	test_fill(g_area, 0xcc, sizeof(g_area));
	for (int i = 0; i < 16; i++)
		g_area[offset + i] = g_one[i];
	return g_area + offset;
}

/* the area cleared to 0xcc for a store at offset */
static unsigned char *test_canvas(unsigned long offset)
{
	test_fill(g_area, 0xcc, sizeof(g_area));
	return g_area + offset;
}

/* a store's 16 bytes are there and the bytes around them untouched */
static bool test_stored(unsigned long offset, const unsigned char *want)
{
	return test_bytes_are(g_area + offset, want, 16) && test_bytes_all(g_area, 0xcc, offset) &&
		test_bytes_all(g_area + offset + 16, 0xcc, sizeof(g_area) - offset - 16);
}

static unsigned long test_moves(void)
{
	return port_sse_fixup_moves(NULL);
}

static unsigned long test_places(void)
{
	unsigned long places = 0;
	port_sse_fixup_moves(&places);
	return places;
}

/* ---- the loads: the instruction between the label's set and the label ---- */

/* movaps (%eax), %xmm1: a base alone */
static void load_base(const void *from, unsigned char *to)
{
	__asm__ __volatile__(
		"movl $1f, %[resume]\n\t"
		"xorps %%xmm1, %%xmm1\n\t"
		"movaps (%%eax), %%xmm1\n"
		"1:\n\t"
		"movl $0, %[resume]\n\t"
		"movups %%xmm1, (%%edx)"
		: [resume] "=m"(g_resume)
		: "a"(from), "d"(to)
		: "xmm1", "memory");
}

/* movapd 0x10(%ecx), %xmm2: a displacement of 8 bits */
static void load_disp8(const void *from, unsigned char *to)
{
	__asm__ __volatile__(
		"movl $1f, %[resume]\n\t"
		"xorps %%xmm2, %%xmm2\n\t"
		"movapd 0x10(%%ecx), %%xmm2\n"
		"1:\n\t"
		"movl $0, %[resume]\n\t"
		"movups %%xmm2, (%%edx)"
		: [resume] "=m"(g_resume)
		: "c"((const unsigned char *)from - 0x10), "d"(to)
		: "xmm2", "memory");
}

/* load_base and load_disp8 in functions of their own, never inlined, so
   that every call makes its move at one place: the count line's test
   counts the places (each inlined copy of a load is a place of its own) */
static __attribute__((noinline)) void load_counted(const void *from, unsigned char *to)
{
	load_base(from, to);
}

static __attribute__((noinline)) void load_counted_second(const void *from, unsigned char *to)
{
	load_disp8(from, to);
}

/* movdqa 0x1000(%edx), %xmm3: a displacement of 32 bits */
static void load_disp32(const void *from, unsigned char *to)
{
	__asm__ __volatile__(
		"movl $1f, %[resume]\n\t"
		"pxor %%xmm3, %%xmm3\n\t"
		"movdqa 0x1000(%%edx), %%xmm3\n"
		"1:\n\t"
		"movl $0, %[resume]\n\t"
		"movdqu %%xmm3, (%%eax)"
		: [resume] "=m"(g_resume)
		: "d"((const unsigned char *)from - 0x1000), "a"(to)
		: "xmm3", "memory");
}

/* movaps (%ebx,%esi,4), %xmm4: a base and an index scaled by 4 */
static void load_index4(const void *from, unsigned char *to)
{
	__asm__ __volatile__(
		"movl $1f, %[resume]\n\t"
		"xorps %%xmm4, %%xmm4\n\t"
		"movaps (%%ebx,%%esi,4), %%xmm4\n"
		"1:\n\t"
		"movl $0, %[resume]\n\t"
		"movups %%xmm4, (%%edi)"
		: [resume] "=m"(g_resume)
		: "b"((const unsigned char *)from - 4 * 7), "S"(7), "D"(to)
		: "xmm4", "memory");
}

/* movaps -0x8(%edi,%ecx,2), %xmm5: a base, an index scaled by 2 and a
   negative displacement */
static void load_index2(const void *from, unsigned char *to)
{
	__asm__ __volatile__(
		"movl $1f, %[resume]\n\t"
		"xorps %%xmm5, %%xmm5\n\t"
		"movaps -0x8(%%edi,%%ecx,2), %%xmm5\n"
		"1:\n\t"
		"movl $0, %[resume]\n\t"
		"movups %%xmm5, (%%eax)"
		: [resume] "=m"(g_resume)
		: "D"((const unsigned char *)from + 8 - 2 * 3), "c"(3), "a"(to)
		: "xmm5", "memory");
}

/* movaps g_global+3, %xmm6: an address alone */
static void load_absolute(unsigned char *to)
{
	__asm__ __volatile__(
		"movl $1f, %[resume]\n\t"
		"xorps %%xmm6, %%xmm6\n\t"
		"movaps %c[at], %%xmm6\n"
		"1:\n\t"
		"movl $0, %[resume]\n\t"
		"movups %%xmm6, (%%eax)"
		: [resume] "=m"(g_resume)
		: [at] "i"(g_global + 3), "a"(to)
		: "xmm6", "memory");
}

/* movaps g_global+1(,%ecx,8), %xmm7 with ecx 2: an index scaled by 8 and
   no base, reading g_global+17 */
static void load_index_alone(unsigned char *to)
{
	__asm__ __volatile__(
		"movl $1f, %[resume]\n\t"
		"xorps %%xmm7, %%xmm7\n\t"
		"movaps %c[at](,%%ecx,8), %%xmm7\n"
		"1:\n\t"
		"movl $0, %[resume]\n\t"
		"movups %%xmm7, (%%eax)"
		: [resume] "=m"(g_resume)
		: [at] "i"(g_global + 1), "c"(2), "a"(to)
		: "xmm7", "memory");
}

/* movaps 0x11(%esp), %xmm0: the stack pointer as base, on a stack area
   of the test's own (the fault's frame goes below the stack pointer) */
static void load_stack(const void *from, unsigned char *to)
{
	__asm__ __volatile__(
		"movl %%esp, %%edx\n\t"
		"subl $64, %%esp\n\t"
		"andl $-16, %%esp\n\t"
		"movups (%%eax), %%xmm0\n\t"
		"movups %%xmm0, 0x11(%%esp)\n\t"
		"xorps %%xmm0, %%xmm0\n\t"
		"movl $1f, %[resume]\n\t"
		"movaps 0x11(%%esp), %%xmm0\n"
		"1:\n\t"
		"movl %%edx, %%esp\n\t"
		"movl $0, %[resume]\n\t"
		"movups %%xmm0, (%%ecx)"
		: [resume] "=m"(g_resume)
		: "a"(from), "c"(to)
		: "edx", "xmm0", "memory");
}

/* movaps 0x10(%ebp), %xmm2: the frame pointer as base (kept and given
   back around the move) */
static void load_frame(const void *from, unsigned char *to)
{
	__asm__ __volatile__(
		"pushl %%ebp\n\t"
		"movl %%esi, %%ebp\n\t"
		"xorps %%xmm2, %%xmm2\n\t"
		"movl $1f, %[resume]\n\t"
		"movaps 0x10(%%ebp), %%xmm2\n"
		"1:\n\t"
		"popl %%ebp\n\t"
		"movl $0, %[resume]\n\t"
		"movups %%xmm2, (%%edi)"
		: [resume] "=m"(g_resume)
		: "S"((const unsigned char *)from - 0x10), "D"(to)
		: "xmm2", "memory");
}

/* ---- the stores ---- */

/* movaps %xmm1, (%eax) */
static void store_movaps(const unsigned char *from, void *to)
{
	__asm__ __volatile__(
		"movups (%%edx), %%xmm1\n\t"
		"movl $1f, %[resume]\n\t"
		"movaps %%xmm1, (%%eax)\n"
		"1:\n\t"
		"movl $0, %[resume]"
		: [resume] "=m"(g_resume)
		: "a"(to), "d"(from)
		: "xmm1", "memory");
}

/* movapd %xmm2, 3(%ecx) */
static void store_movapd(const unsigned char *from, void *to)
{
	__asm__ __volatile__(
		"movupd (%%edx), %%xmm2\n\t"
		"movl $1f, %[resume]\n\t"
		"movapd %%xmm2, 3(%%ecx)\n"
		"1:\n\t"
		"movl $0, %[resume]"
		: [resume] "=m"(g_resume)
		: "c"((unsigned char *)to - 3), "d"(from)
		: "xmm2", "memory");
}

/* movntps %xmm3, (%edx) */
static void store_movntps(const unsigned char *from, void *to)
{
	__asm__ __volatile__(
		"movups (%%eax), %%xmm3\n\t"
		"movl $1f, %[resume]\n\t"
		"movntps %%xmm3, (%%edx)\n"
		"1:\n\t"
		"movl $0, %[resume]\n\t"
		"sfence"
		: [resume] "=m"(g_resume)
		: "d"(to), "a"(from)
		: "xmm3", "memory");
}

/* movntpd %xmm4, (%ebx,%esi,1) */
static void store_movntpd(const unsigned char *from, void *to)
{
	__asm__ __volatile__(
		"movupd (%%eax), %%xmm4\n\t"
		"movl $1f, %[resume]\n\t"
		"movntpd %%xmm4, (%%ebx,%%esi,1)\n"
		"1:\n\t"
		"movl $0, %[resume]\n\t"
		"sfence"
		: [resume] "=m"(g_resume)
		: "b"((unsigned char *)to - 5), "S"(5), "a"(from)
		: "xmm4", "memory");
}

/* movdqa %xmm5, 0x100(%edi) */
static void store_movdqa(const unsigned char *from, void *to)
{
	__asm__ __volatile__(
		"movdqu (%%eax), %%xmm5\n\t"
		"movl $1f, %[resume]\n\t"
		"movdqa %%xmm5, 0x100(%%edi)\n"
		"1:\n\t"
		"movl $0, %[resume]"
		: [resume] "=m"(g_resume)
		: "D"((unsigned char *)to - 0x100), "a"(from)
		: "xmm5", "memory");
}

/* movntdq %xmm6, (%eax) */
static void store_movntdq(const unsigned char *from, void *to)
{
	__asm__ __volatile__(
		"movdqu (%%edx), %%xmm6\n\t"
		"movl $1f, %[resume]\n\t"
		"movntdq %%xmm6, (%%eax)\n"
		"1:\n\t"
		"movl $0, %[resume]\n\t"
		"sfence"
		: [resume] "=m"(g_resume)
		: "a"(to), "d"(from)
		: "xmm6", "memory");
}

/* ---- what the move leaves: the other registers and the flags ---- */

struct test_state
{
	unsigned long ecx, ebx, esi, edi, flags;
	unsigned char xmm0[16], xmm1[16], xmm2[16];
};

/* xmm0 and xmm2 hold the second and third sets, four general registers
   known values and the zero flag is set (a compare of equals) when
   movaps (%eax), %xmm1 runs; all are written out after it */
static void load_keeping(const void *from, test_state *state)
{
	__asm__ __volatile__(
		"movups %[two], %%xmm0\n\t"
		"movups %[three], %%xmm2\n\t"
		"xorps %%xmm1, %%xmm1\n\t"
		"pushl %%edx\n\t"
		"movl $0x0c0c0c0c, %%ecx\n\t"
		"movl $0xb0b0b0b0, %%ebx\n\t"
		"movl $0x5e5e5e5e, %%esi\n\t"
		"movl $0xd1d1d1d1, %%edi\n\t"
		"movl $1f, %[resume]\n\t"
		"cmpl $0x0c0c0c0c, %%ecx\n\t"
		"movaps (%%eax), %%xmm1\n"
		"1:\n\t"
		"pushfl\n\t"
		"popl %%eax\n\t"
		"popl %%edx\n\t"
		"movl %%ecx, 0(%%edx)\n\t"
		"movl %%ebx, 4(%%edx)\n\t"
		"movl %%esi, 8(%%edx)\n\t"
		"movl %%edi, 12(%%edx)\n\t"
		"movl %%eax, 16(%%edx)\n\t"
		"movups %%xmm0, 20(%%edx)\n\t"
		"movups %%xmm1, 36(%%edx)\n\t"
		"movups %%xmm2, 52(%%edx)\n\t"
		"movl $0, %[resume]"
		: [resume] "=m"(g_resume), "+a"(from)
		: "d"(state), [two] "m"(*(const unsigned char (*)[16])g_two),
		  [three] "m"(*(const unsigned char (*)[16])g_three)
		: "ecx", "ebx", "esi", "edi", "xmm0", "xmm1", "xmm2", "memory", "cc");
}

/* ---- what the fix-up leaves to the next handler ---- */

/* mulps 3(%eax), %xmm0; xmm0 as it was afterwards */
static void multiply_unaligned(const void *at, unsigned char *xmm0)
{
	__asm__ __volatile__(
		"movups (%%edx), %%xmm0\n\t"
		"movl $1f, %[resume]\n\t"
		"mulps 3(%%eax), %%xmm0\n"
		"1:\n\t"
		"movl $0, %[resume]\n\t"
		"movups %%xmm0, (%%edx)"
		: [resume] "=m"(g_resume)
		: "a"(at), "d"(xmm0)
		: "xmm0", "memory");
}

/* ---- the game's shape of the fault ---- */

/* two 16-byte columns of a transform, as the leaf's code reads them */
struct test_columns
{
	__m128 first;
	__m128 second;
};

/* the same with the alignment its declaration states, as the game's
   __declspec(align(16)) types do: -fmax-type-align leaves such a type's
   aligned moves as they are */
struct __attribute__((aligned(16))) test_declared_columns
{
	__m128 first;
	__m128 second;
};

/* An object built in a char buffer at 4 past a 16-byte boundary and read at
   -O0 (optnone: as port/link.py builds the game), through the columns'
   type: COLUMNS is test_columns or test_declared_columns. */
#define TEST_SHAPE_BODY(COLUMNS) \
	char buffer[0x100]; \
	char *at = buffer; \
	while (((unsigned long)at & 15) != 4) \
		at++; \
	for (int i = 0; i < 8; i++) \
		((float *)at)[i] = values[i]; \
	COLUMNS *columns = (COLUMNS *)at; \
	__m128 sum = _mm_add_ps(columns->first, columns->second); \
	return sum.m128_f32[0] + sum.m128_f32[1] * 10.0f + sum.m128_f32[2] * 100.0f + sum.m128_f32[3] * 1000.0f;

__attribute__((noinline, optnone)) static float test_game_shape(const float *values)
{
	TEST_SHAPE_BODY(test_columns)
}

__attribute__((noinline, optnone)) static float test_declared_shape(const float *values)
{
	TEST_SHAPE_BODY(test_declared_columns)
}

/* ---- the packed instructions that compute on memory ---- */

typedef void test_packed_call(const unsigned char *to, const unsigned char *operand, unsigned char *result, unsigned long *state);

/* the instruction in the text, with its operand 0x20 past %ecx, on %xmm5;
   STATE is the word of rounding and marks before and after it */
template <int number> struct test_packed;
#define TEST_PACKED(number, text) \
	template <> struct test_packed<number> \
	{ \
		static __attribute__((noinline)) void run(const unsigned char *to, const unsigned char *operand, unsigned char *result, \
			unsigned long *state) \
		{ \
			unsigned long usual; \
			__asm__ __volatile__( \
				"stmxcsr %[usual]\n\t" \
				"movups (%%eax), %%xmm5\n\t" \
				"ldmxcsr (%%edx)\n\t" \
				text " 0x20(%%ecx), %%xmm5\n\t" \
				"stmxcsr (%%edx)\n\t" \
				"ldmxcsr %[usual]\n\t" \
				"movups %%xmm5, (%%esi)" \
				: [usual] "=m"(usual) \
				: "a"(to), "c"(operand - 0x20), "d"(state), "S"(result) \
				: "xmm5", "memory"); \
		} \
		static const char *name() { return text; } \
	};

TEST_PACKED(0, "unpcklps") TEST_PACKED(1, "unpckhps") TEST_PACKED(2, "sqrtps") TEST_PACKED(3, "rsqrtps") TEST_PACKED(4, "rcpps")
TEST_PACKED(5, "andps") TEST_PACKED(6, "andnps") TEST_PACKED(7, "orps") TEST_PACKED(8, "xorps") TEST_PACKED(9, "addps")
TEST_PACKED(10, "mulps") TEST_PACKED(11, "cvtdq2ps") TEST_PACKED(12, "subps") TEST_PACKED(13, "minps") TEST_PACKED(14, "divps")
TEST_PACKED(15, "maxps") TEST_PACKED(16, "unpcklpd") TEST_PACKED(17, "unpckhpd") TEST_PACKED(18, "sqrtpd") TEST_PACKED(19, "andpd")
TEST_PACKED(20, "andnpd") TEST_PACKED(21, "orpd") TEST_PACKED(22, "xorpd") TEST_PACKED(23, "addpd") TEST_PACKED(24, "mulpd")
TEST_PACKED(25, "cvtpd2ps") TEST_PACKED(26, "cvtps2dq") TEST_PACKED(27, "subpd") TEST_PACKED(28, "minpd") TEST_PACKED(29, "divpd")
TEST_PACKED(30, "maxpd") TEST_PACKED(31, "cvttps2dq") TEST_PACKED(32, "cvttpd2dq") TEST_PACKED(33, "cvtpd2dq")
TEST_PACKED(34, "punpcklbw") TEST_PACKED(35, "punpcklwd") TEST_PACKED(36, "punpckldq") TEST_PACKED(37, "packsswb")
TEST_PACKED(38, "pcmpgtb") TEST_PACKED(39, "pcmpgtw") TEST_PACKED(40, "pcmpgtd") TEST_PACKED(41, "packuswb")
TEST_PACKED(42, "punpckhbw") TEST_PACKED(43, "punpckhwd") TEST_PACKED(44, "punpckhdq") TEST_PACKED(45, "packssdw")
TEST_PACKED(46, "punpcklqdq") TEST_PACKED(47, "punpckhqdq") TEST_PACKED(48, "pcmpeqb") TEST_PACKED(49, "pcmpeqw")
TEST_PACKED(50, "pcmpeqd") TEST_PACKED(51, "psrlw") TEST_PACKED(52, "psrld") TEST_PACKED(53, "psrlq") TEST_PACKED(54, "paddq")
TEST_PACKED(55, "pmullw") TEST_PACKED(56, "psubusb") TEST_PACKED(57, "psubusw") TEST_PACKED(58, "pminub") TEST_PACKED(59, "pand")
TEST_PACKED(60, "paddusb") TEST_PACKED(61, "paddusw") TEST_PACKED(62, "pmaxub") TEST_PACKED(63, "pandn") TEST_PACKED(64, "pavgb")
TEST_PACKED(65, "psraw") TEST_PACKED(66, "psrad") TEST_PACKED(67, "pavgw") TEST_PACKED(68, "pmulhuw") TEST_PACKED(69, "pmulhw")
TEST_PACKED(70, "psubsb") TEST_PACKED(71, "psubsw") TEST_PACKED(72, "pminsw") TEST_PACKED(73, "por") TEST_PACKED(74, "paddsb")
TEST_PACKED(75, "paddsw") TEST_PACKED(76, "pmaxsw") TEST_PACKED(77, "pxor") TEST_PACKED(78, "psllw") TEST_PACKED(79, "pslld")
TEST_PACKED(80, "psllq") TEST_PACKED(81, "pmuludq") TEST_PACKED(82, "pmaddwd") TEST_PACKED(83, "psadbw") TEST_PACKED(84, "psubb")
TEST_PACKED(85, "psubw") TEST_PACKED(86, "psubd") TEST_PACKED(87, "psubq") TEST_PACKED(88, "paddb") TEST_PACKED(89, "paddw")
TEST_PACKED(90, "paddd") TEST_PACKED(91, "cmpps $0,") TEST_PACKED(92, "cmpps $1,") TEST_PACKED(93, "cmpps $2,")
TEST_PACKED(94, "cmpps $3,") TEST_PACKED(95, "cmpps $4,") TEST_PACKED(96, "cmpps $5,") TEST_PACKED(97, "cmpps $6,")
TEST_PACKED(98, "cmpps $7,") TEST_PACKED(99, "cmppd $0,") TEST_PACKED(100, "cmppd $1,") TEST_PACKED(101, "cmppd $2,")
TEST_PACKED(102, "cmppd $3,") TEST_PACKED(103, "cmppd $4,") TEST_PACKED(104, "cmppd $5,") TEST_PACKED(105, "cmppd $6,")
TEST_PACKED(106, "cmppd $7,") TEST_PACKED(107, "shufps $0x1b,") TEST_PACKED(108, "shufps $0xc6,") TEST_PACKED(109, "shufpd $1,")
TEST_PACKED(110, "shufpd $2,") TEST_PACKED(111, "pshufd $0x93,") TEST_PACKED(112, "pshufd $0x2d,") TEST_PACKED(113, "pshufhw $0x1b,")
TEST_PACKED(114, "pshuflw $0x72,")
#define TEST_PACKED_COUNT 115

/* the numbers, four 32-bit parts each: usual floats, floats of every other
   kind, doubles, small whole numbers and counts */
static const unsigned long g_packed_values[][4] = {
	{0x3f800000, 0xc0490fdb, 0x42f6e979, 0x3eaaaaab}, {0x40400000, 0x3dcccccd, 0xc479ffff, 0x4b7fffff},
	{0x7fc00001, 0x7f800000, 0xff800000, 0x00000001}, {0x7fa00000, 0x00000000, 0x80000000, 0x007fffff},
	{0x7f7fffff, 0xff7fffff, 0x00800000, 0x4f000000}, {0x54442d18, 0x400921fb, 0x9999999a, 0xbfb99999},
	{0x00000000, 0x7ff00000, 0x00000001, 0x00000000}, {0x00000003, 0x00000000, 0xfffffff0, 0x12345678},
	{0x00000001, 0x7fff8000, 0x80017fff, 0xffffffff}};
#define TEST_PACKED_VALUES (sizeof(g_packed_values) / sizeof(g_packed_values[0]))

/* one instruction on every pair, and in the four ways of rounding, one of
   them with tiny numbers taken for zero: NULL, or what differed first */
static const char *packed_differs(test_packed_call *run, const char *name)
{
	static const unsigned long states[] = {0x1f80, 0x3f80, 0x5fc0, 0xff80};
	static char words[200];
	for (unsigned long way = 0; way < sizeof(states) / sizeof(states[0]); way++)
		for (unsigned long i = 0; i < TEST_PACKED_VALUES * TEST_PACKED_VALUES; i++)
		{
			const unsigned char *to = (const unsigned char *)g_packed_values[i / TEST_PACKED_VALUES];
			const unsigned char *operand = (const unsigned char *)g_packed_values[i % TEST_PACKED_VALUES];
			unsigned char own[16], made[16];
			unsigned long own_state = states[way], made_state = states[way], moves = test_moves();
			for (int k = 0; k < 16; k++)
				g_area[0x40 + k] = g_area[0x85 + i % 3 + k] = operand[k];
			run(to, g_area + 0x40, own, &own_state);
			const bool alone = test_moves() == moves;
			/* (the copy is made anew: the two places are far enough apart) */
			run(to, g_area + 0x85 + i % 3, made, &made_state);
			if (alone && test_moves() == moves + 1 && test_bytes_are(made, own, 16) && made_state == own_state)
				continue;
			sprintf(words, "%s, pair %lu, state 0x%lx: %s, state 0x%lx and not 0x%lx, %lu made", name, i, states[way],
				test_bytes_are(made, own, 16) ? "the same bytes" : "other bytes", made_state, own_state, test_moves() - moves);
			return words;
		}
	return 0;
}

template <int number> static int packed_check()
{
	const char *differs = packed_differs(test_packed<number>::run, test_packed<number>::name());
	if (differs)
		printf("NOTE %s\n", differs);
	return (differs != 0) + packed_check<number + 1>();
}
template <> int packed_check<TEST_PACKED_COUNT>() { return 0; }

/* ---- another thread ---- */

static unsigned char g_thread_bytes[16];

static DWORD WINAPI test_thread(void *parameter)
{
	load_base(test_source(0x205), g_thread_bytes);
	return 0;
}

/* ---- the ways out ---- */

/* the fault the fix-up leaves, with nothing else to handle it: a load
   from an address that is not there */
static void fault_left(void)
{
	__asm__ __volatile__("movaps 0x11, %%xmm1" : : : "xmm1", "memory");
}

/* put in place when the program started */
static void test_in_place()
{
	unsigned char result[16];
	unsigned long moves = test_moves();
	load_counted(test_source(0x101), result);
	TEST_CHECK("port_sse_fixup_install", "the fix-up is in place when main begins (a load at 1 past a boundary)",
		test_bytes_are(result, g_one, 16));
	TEST_CHECK("port_sse_fixup_moves", "counts the move", test_moves() == moves + 1);
	load_base(test_source(0x100), result);
	TEST_CHECK("port_sse_fixup_moves", "an aligned move is the processor's own: not counted",
		test_bytes_are(result, g_one, 16) && test_moves() == moves + 1);
	/* Linux: the runtime's alternate stack, given when the program
	   started (looked at before any call of the test's), kept by the
	   call; Windows: the start-up's room is there */
#ifdef __ELF__
	test_stack now, after;
	bool queried = sigaltstack(NULL, &now) == 0;
	TEST_CHECK("port_host_fault_stack", "the main thread has an alternate stack of 64 KB or more when main begins, "
		"and is not on it", queried && !(now.flags & (TEST_SS_DISABLE | TEST_SS_ONSTACK)) &&
		now.size >= TEST_FAULT_STACK_LEAST && test_mapped(now.at));
#endif
	TEST_CHECK("port_host_fault_stack", "on the main thread, 1 (Linux: the stack given at the start is kept; "
		"Windows: the program has the start-up)", port_host_fault_stack() == 1);
#ifdef __ELF__
	TEST_CHECK("port_host_fault_stack", "the call keeps the main thread's stack (the same one)",
		sigaltstack(NULL, &after) == 0 && after.at == now.at && after.size == now.size);
#endif
}

/* the count line on the standard error, at 1000 moves and each power of ten after: moves at the first place alone
   (test_in_place's load) up to 1000 ("at 1 place"), then at a second up to 10000 ("at 2 places"); test.py reads both
   lines */
static void test_count_lines()
{
	unsigned char result[16];
	unsigned long made = test_moves(), at = test_places();
	bool counted = made < 1000 && at == 1;
	if (counted)
	{
		const unsigned char *first = test_source(0x101);
		while (test_moves() < 1000)
			load_counted(first, result);
		counted = test_moves() == 1000 && test_places() == 1;
		const unsigned char *second = test_source(0x203);
		while (test_moves() < 10000)
			load_counted_second(second, result);
		counted = counted && test_moves() == 10000 && test_places() == 2 && test_bytes_are(result, g_one, 16);
	}
	else
		printf("NOTE before the count's moves: %lu moves at %lu places (1 at 1 expected)\n", made, at);
	TEST_CHECK("port_sse_fixup_moves", "1000 moves at one place, then 10000 at two, each counted", counted);
}

/* a call through a pointer that holds nothing (volatile, so that the compiler makes nothing of it) */
static void (__cdecl *volatile g_nowhere)(void);
static __declspec(noinline) void call_nowhere(void)
{
	g_nowhere();
	g_nowhere = NULL; /* so that the call is no jump */
}

/* the Windows ways out, after the fix-up's moves: a fault it cannot mend */
static int crash_left(void (*fault)(void))
{
	unsigned char result[16];
	load_base(test_source(0x103), result);
	TEST_CHECK("port_sse_fixup_install", "makes moves in the crash way too", test_bytes_are(result, g_one, 16));
	printf("done %s\n", test_failures ? "with failures" : "ok");
	fflush(NULL);
#ifndef __ELF__
	_flushall();
#endif
	fault();
	TEST_CHECK("port_sse_fixup_install", "a fault the fix-up leaves ends the program", false);
	return 1;
}

/* each load, each form of operand, at each offset from a boundary */
static void test_loads()
{
	unsigned char result[16];
	static const unsigned long offsets[] = {0x301, 0x404, 0x508, 0x60f};
	bool loads_right = true;
	unsigned long moves = test_moves();
	for (int k = 0; k < 4; k++)
	{
		unsigned long o = offsets[k];
		load_base(test_source(o), result);
		loads_right = loads_right && test_bytes_are(result, g_one, 16);
	}
	TEST_CHECK("port_sse_fixup_install", "movaps (base) at 1, 4, 8 and 15 past a boundary", loads_right);
	load_disp8(test_source(0x309), result);
	TEST_CHECK("port_sse_fixup_install", "movapd, base and 8-bit displacement", test_bytes_are(result, g_one, 16));
	load_disp32(test_source(0x1102), result);
	TEST_CHECK("port_sse_fixup_install", "movdqa, base and 32-bit displacement", test_bytes_are(result, g_one, 16));
	load_index4(test_source(0x40c), result);
	TEST_CHECK("port_sse_fixup_install", "movaps, base and index times 4", test_bytes_are(result, g_one, 16));
	load_index2(test_source(0x506), result);
	TEST_CHECK("port_sse_fixup_install", "movaps, base, index times 2 and a negative displacement",
		test_bytes_are(result, g_one, 16));
	for (int i = 0; i < 16; i++)
		g_global[3 + i] = g_two[i];
	load_absolute(result);
	TEST_CHECK("port_sse_fixup_install", "movaps, an address alone", test_bytes_are(result, g_two, 16));
	for (int i = 0; i < 16; i++)
		g_global[17 + i] = g_three[i];
	load_index_alone(result);
	TEST_CHECK("port_sse_fixup_install", "movaps, an index times 8 and no base", test_bytes_are(result, g_three, 16));
	load_stack(g_one, result);
	TEST_CHECK("port_sse_fixup_install", "movaps, the stack pointer as base", test_bytes_are(result, g_one, 16));
	load_frame(test_source(0x70d), result);
	TEST_CHECK("port_sse_fixup_install", "movaps, the frame pointer as base", test_bytes_are(result, g_one, 16));
	TEST_CHECK("port_sse_fixup_moves", "counts each load (12)", test_moves() == moves + 12);
}

/* the other registers and the flags */
static void test_registers()
{
	test_state state;
	load_keeping(test_source(0x802), &state);
	TEST_CHECK("port_sse_fixup_install", "the loaded register has the 16 bytes", test_bytes_are(state.xmm1, g_one, 16));
	TEST_CHECK("port_sse_fixup_install", "the other XMM registers keep theirs",
		test_bytes_are(state.xmm0, g_two, 16) && test_bytes_are(state.xmm2, g_three, 16));
	TEST_CHECK("port_sse_fixup_install", "the general registers keep theirs",
		state.ecx == 0x0c0c0c0c && state.ebx == 0xb0b0b0b0 && state.esi == 0x5e5e5e5e && state.edi == 0xd1d1d1d1);
	TEST_CHECK("port_sse_fixup_install", "the flags keep theirs (the zero flag)", (state.flags & 0x40) != 0);
}

/* each store */
static void test_stores()
{
	unsigned long moves = test_moves();
	store_movaps(g_one, test_canvas(0x901));
	TEST_CHECK("port_sse_fixup_install", "movaps store, 16 bytes and nothing around them", test_stored(0x901, g_one));
	store_movapd(g_two, test_canvas(0x90b));
	TEST_CHECK("port_sse_fixup_install", "movapd store", test_stored(0x90b, g_two));
	store_movntps(g_three, test_canvas(0x904));
	TEST_CHECK("port_sse_fixup_install", "movntps store", test_stored(0x904, g_three));
	store_movntpd(g_one, test_canvas(0x908));
	TEST_CHECK("port_sse_fixup_install", "movntpd store", test_stored(0x908, g_one));
	store_movdqa(g_two, test_canvas(0x90e));
	TEST_CHECK("port_sse_fixup_install", "movdqa store", test_stored(0x90e, g_two));
	store_movntdq(g_three, test_canvas(0x90f));
	TEST_CHECK("port_sse_fixup_install", "movntdq store", test_stored(0x90f, g_three));
	TEST_CHECK("port_sse_fixup_moves", "counts each store (6)", test_moves() == moves + 6);
}

/* the game's shape */
static void test_game_shapes()
{
	static const float values[8] = {1, 2, 3, 4, 10, 20, 30, 40};
	const float expected = 11 + 22 * 10 + 33 * 100 + 44 * 1000;
	unsigned long moves = test_moves();
	unsigned long places = test_places();
	float plain = test_game_shape(values);
	unsigned long plain_moved = test_moves() - moves;
	TEST_CHECK("port_sse_fixup_install", "an object in a char buffer read through __m128 at -O0 (stop 10's shape)",
		plain == expected);
	TEST_CHECK("port_sse_fixup_moves", "read through __m128, which states no alignment, it needs no move made "
		"(-fmax-type-align)", plain_moved == 0);
	moves = test_moves();
	places = test_places();
	float first = test_declared_shape(values);
	unsigned long moved = test_moves() - moves, placed = test_places() - places;
	float second = test_declared_shape(values);
	TEST_CHECK("port_sse_fixup_install", "the same through a type that states its alignment",
		first == expected && second == first);
	printf("NOTE the game's shape: %lu moves made through __m128, %lu at %lu places through a declared "
		"alignment, each time\n", plain_moved, moved, placed);
	TEST_CHECK("port_sse_fixup_moves", "the declared type's reads are moves the fix-up makes", moved >= 2 && placed == moved);
	TEST_CHECK("port_sse_fixup_moves", "a place made again is counted as a move, not as a place",
		test_moves() - moves == 2 * moved && test_places() - places == placed);
}

/* another thread */
static void test_other_thread()
{
	unsigned long moves = test_moves();
	HANDLE thread = CreateThread(NULL, 0x4000, test_thread, NULL, 0, NULL);
	WaitForSingleObject(thread, INFINITE);
	CloseHandle(thread);
	TEST_CHECK("port_sse_fixup_install", "makes a move on another thread",
		test_bytes_are(g_thread_bytes, g_one, 16) && test_moves() == moves + 1);
}

/* a handler set after the fix-up takes its place (Linux: the action; Windows: the first vectored handler) */
static void test_handler_order()
{
	unsigned char result[16];
	long caught = g_caught;
	unsigned long moves = test_moves();
	TEST_CHECK("port_sse_fixup_install", "the test's catcher is set", test_catcher_set());
	load_base(test_source(0x111), result);
	TEST_CHECK("port_sse_fixup_install", "a handler set later sees the fault first",
		g_caught == caught + 1 && test_moves() == moves);
	TEST_CHECK("port_sse_fixup_install", "puts the fix-up in front again (1)", port_sse_fixup_install() == 1);
	load_base(test_source(0x111), result);
	TEST_CHECK("port_sse_fixup_install", "the fix-up in front makes the move, the catcher sees nothing",
		test_bytes_are(result, g_one, 16) && g_caught == caught + 1 && test_moves() == moves + 1);
	TEST_CHECK("port_sse_fixup_install", "a second call leaves it in front (1)", port_sse_fixup_install() == 1);
}

/* what goes on to the catcher */
static void test_goes_on()
{
	long caught = g_caught;
	unsigned char xmm0[16];
	unsigned long moves = test_moves();
	for (int i = 0; i < 16; i++)
		xmm0[i] = g_two[i];
	multiply_unaligned((const void *)0xe, xmm0);
	TEST_CHECK("port_sse_fixup_install", "a computation on memory that is not there goes on, once, unmade",
		g_caught == caught + 1 && test_bytes_are(xmm0, g_two, 16));
	printf("NOTE the fault's code as the catcher sees it: 0x%lx\n", g_caught_code);
#ifdef __ELF__
	TEST_CHECK("port_sse_fixup_install", "it comes as a general protection fault (SI_KERNEL)",
		g_caught_code == TEST_SI_KERNEL);
#endif
	g_resume = 0;
	__asm__ __volatile__(
		"movl $1f, %[resume]\n\t"
		"movaps 0x11, %%xmm1\n"
		"1:\n\t"
		"movl $0, %[resume]"
		: [resume] "=m"(g_resume) : : "xmm1", "memory");
	TEST_CHECK("port_sse_fixup_install", "a load from an address with nothing there goes on", g_caught == caught + 2);
	TEST_CHECK("port_sse_fixup_moves", "neither is counted", test_moves() == moves);
}

/* pages that refuse: a read-only page, and a store whose end is on one */
static void test_refusing_pages()
{
	unsigned char result[16];
	long caught = g_caught;
	unsigned char *pages = (unsigned char *)VirtualAlloc(NULL, 0x2000, MEM_COMMIT, PAGE_READWRITE);
	TEST_CHECK("port_sse_fixup_install", "two pages for the refusals", pages != NULL);
	if (pages)
	{
		test_fill(pages, 0x77, 0x2000);
		bool protected_one = test_protect(pages + 0x1000, 0x1000, false);
		TEST_CHECK("port_sse_fixup_install", "the second page made read-only", protected_one);
		unsigned long moves = test_moves();
		store_movaps(g_one, pages + 0x1101);
		TEST_CHECK("port_sse_fixup_install", "a store to a read-only page goes on, nothing written",
			g_caught == caught + 1 && test_bytes_all(pages + 0x1000, 0x77, 0x1000));
		store_movaps(g_one, pages + 0x0ff8);
		TEST_CHECK("port_sse_fixup_install", "a store whose last 8 bytes are on that page goes on, nothing written",
			g_caught == caught + 2 && test_bytes_all(pages, 0x77, 0x2000));
		bool protected_none = test_protect(pages + 0x1000, 0x1000, true);
		TEST_CHECK("port_sse_fixup_install", "the second page made inaccessible", protected_none);
		load_base(pages + 0x0ffa, result);
		TEST_CHECK("port_sse_fixup_install", "a load whose end is on an inaccessible page goes on", g_caught == caught + 3);
		load_base(pages + 0x0f01, result);
		TEST_CHECK("port_sse_fixup_install", "a load inside the first page is still made",
			g_caught == caught + 3 && test_bytes_all(result, 0x77, 16));
		TEST_CHECK("port_sse_fixup_moves", "counts only the move made", test_moves() == moves + 1);
	}
}

/* the switch */
static void test_switch()
{
	unsigned char result[16];
	long caught = g_caught;
	unsigned long moves = test_moves();
	setenv("HALO2_PORT_SSE_FIXUP", "0", 1);
	TEST_CHECK("port_sse_fixup_install", "HALO2_PORT_SSE_FIXUP=0 takes it away (0)", port_sse_fixup_install() == 0);
	load_base(test_source(0x131), result);
	TEST_CHECK("port_sse_fixup_install", "off, a move goes on to the catcher", g_caught == caught + 1 && test_moves() == moves);
	setenv("HALO2_PORT_SSE_FIXUP", "1", 1);
	TEST_CHECK("port_sse_fixup_install", "any other value puts it back (1)", port_sse_fixup_install() == 1);
	load_base(test_source(0x131), result);
	TEST_CHECK("port_sse_fixup_install", "on again, the move is made",
		test_bytes_are(result, g_one, 16) && g_caught == caught + 1 && test_moves() == moves + 1);
}

#ifdef __ELF__
/* a plain handler next (no SA_SIGINFO): the fix-up calls it with the signal's number alone. A load from a page with
   no access comes to it (an access fault, not one the fix-up makes); it opens the page, the load runs again and
   faults as unaligned, and the fix-up makes it */
static void test_plain_handler()
{
	unsigned char result[16];
	long caught = g_caught;
	unsigned char *page = (unsigned char *)VirtualAlloc(NULL, 0x1000, MEM_COMMIT, PAGE_READWRITE);
	TEST_CHECK("port_sse_fixup_install", "a page for the plain handler", page != NULL);
	if (page)
	{
		test_fill(page, 0x55, 0x1000);
		bool closed = test_protect(page, 0x1000, true);
		test_action action;
		test_fill(&action, 0, sizeof(action));
		action.call = (void (__cdecl *)(int, void *, void *))test_plain;
		bool set = sigaction(TEST_SIGSEGV, &action, NULL) == 0;
		TEST_CHECK("port_sse_fixup_install", "the page closed, a plain handler set and the fix-up put in front of it (1)",
			closed && set && port_sse_fixup_install() == 1);
		unsigned long moves = test_moves();
		g_plain = 0;
		g_plain_page = page;
		load_base(page + 0x101, result);
		TEST_CHECK("port_sse_fixup_install", "the plain handler hears of the access fault, once, and the move is then made",
			g_plain == 1 && test_bytes_all(result, 0x55, 16) && test_moves() == moves + 1 && g_caught == caught);
		TEST_CHECK("port_sse_fixup_install", "the test's catcher set again, the fix-up in front (1)",
			test_catcher_set() && port_sse_fixup_install() == 1);
	}
}

/* a fault the fix-up leaves, with the default action next: the process ends by SIGSEGV, as it would without the
   fix-up */
static void test_default_action()
{
	unsigned char result[16];
	fflush(NULL);
	int child = fork();
	if (child == 0)
	{
		/* no core file of the child's end */
		prctl(TEST_PR_SET_DUMPABLE, 0);
		test_action action;
		test_fill(&action, 0, sizeof(action));
		sigaction(TEST_SIGSEGV, &action, NULL);
		port_sse_fixup_install();
		load_base(test_source(0x141), result);
		if (!test_bytes_are(result, g_one, 16))
			_exit(3);
		fault_left();
		_exit(4);
	}
	int status = 0;
	bool waited = child > 0 && waitpid(child, &status, 0) == child;
	TEST_CHECK("port_sse_fixup_install", "with the default action next, a fault it leaves ends the process by SIGSEGV",
		waited && (status & 0x7f) == TEST_SIGSEGV);
	if (waited && (status & 0x7f) != TEST_SIGSEGV)
		printf("NOTE the child's status: 0x%x\n", status);
}

/* the alternate stacks: a game thread has one from the runtime's thread start; a host thread has none until its
   call, which gives it one with a page below it that faults (the catcher, set above, hears it), and a second call
   keeps it; the switch gives none; a thread's stack is unmapped when it ends */
static void test_alternate_stacks()
{
	HANDLE thread = CreateThread(NULL, 0x4000, test_game_stack, NULL, 0, NULL);
	WaitForSingleObject(thread, INFINITE);
	CloseHandle(thread);
	TEST_CHECK("port_host_fault_stack", "a game thread (CreateThread) has an alternate stack of 64 KB or more from "
		"its start", !(g_game_stack.flags & TEST_SS_DISABLE) && g_game_stack.size >= TEST_FAULT_STACK_LEAST);
	unsigned long host;
	test_fill(&g_host_stacks, 0, sizeof(g_host_stacks));
	bool ran = pthread_create(&host, NULL, test_host_stacks, &g_host_stacks) == 0 && pthread_join(host, NULL) == 0;
	TEST_CHECK("port_host_fault_stack", "a host thread (pthread_create) has none before its call",
		ran && (g_host_stacks.before.flags & TEST_SS_DISABLE));
	TEST_CHECK("port_host_fault_stack", "its call gives it one of 64 KB or more (1)",
		ran && g_host_stacks.given == 1 && !(g_host_stacks.after.flags & TEST_SS_DISABLE) &&
		g_host_stacks.after.size >= TEST_FAULT_STACK_LEAST);
	TEST_CHECK("port_host_fault_stack", "a read of the page below it faults (the test's catcher hears it)",
		ran && g_host_stacks.below_faults);
	TEST_CHECK("port_host_fault_stack", "a second call keeps it (1, the same stack)",
		ran && g_host_stacks.given_again == 1 && g_host_stacks.again.at == g_host_stacks.after.at &&
		g_host_stacks.again.size == g_host_stacks.after.size);
	TEST_CHECK("port_host_fault_stack", "when the thread ends, its stack and the page below it are unmapped",
		ran && g_host_stacks.after.at && !test_mapped(g_host_stacks.after.at) &&
		!test_mapped((char *)g_host_stacks.after.at - 0x1000));
	setenv("HALO2_PORT_FAULT_STACK", "0", 1);
	test_fill(&g_host_stacks, 0, sizeof(g_host_stacks));
	ran = pthread_create(&host, NULL, test_host_stacks, &g_host_stacks) == 0 && pthread_join(host, NULL) == 0;
	setenv("HALO2_PORT_FAULT_STACK", "1", 1);
	TEST_CHECK("port_host_fault_stack", "HALO2_PORT_FAULT_STACK=0 gives none (0)",
		ran && g_host_stacks.given == 0 && (g_host_stacks.after.flags & TEST_SS_DISABLE));
}

/* a stack overflow, in a child process each: the runtime's line (on the standard error, which test.py reads), then
   the end it had */
static void test_stack_overflows()
{
	static const char *const places[3] = {"the main thread", "a game thread", "a host thread"};
	int reports = 0;
	for (int where = 0; where < 3; where++)
	{
		int status = test_overflow_child(where, false, false);
		char what[160];
		sprintf(what, "a stack overflow on %s, the default action next: the report, then the process ends by "
			"SIGSEGV", places[where]);
		TEST_CHECK("port_host_fault_stack", what, status != -1 && (status & 0x7f) == TEST_SIGSEGV);
		if (status != -1 && (status & 0x7f) != TEST_SIGSEGV)
			printf("NOTE the %s child's status: 0x%x\n", places[where], status);
		reports++;
		status = test_overflow_child(where, true, false);
		sprintf(what, "a stack overflow on %s: a next handler that asks for no alternate stack runs on one (3)",
			places[where]);
		TEST_CHECK("port_host_fault_stack", what, status == 0x300);
		if (status != 0x300)
			printf("NOTE the %s child's status with the test's handler: 0x%x\n", places[where], status);
		reports++;
	}
	int status = test_overflow_child(2, true, true);
	TEST_CHECK("port_host_fault_stack", "with HALO2_PORT_FAULT_STACK=0 no handler runs at a host thread's "
		"overflow: the process ends by SIGSEGV, unreported", status != -1 && (status & 0x7f) == TEST_SIGSEGV);
	if (status != -1 && (status & 0x7f) != TEST_SIGSEGV)
		printf("NOTE the child with no alternate stack: status 0x%x\n", status);
	printf("NOTE stack overflow reports: %d (main thread %d, others %d)\n", reports, 2, reports - 2);
}

/* a child process whose end never finishes: the interrupt signal ends it after 15 s */
static int never_ends()
{
	fflush(NULL);
	int child = fork();
	if (child)
		return child;
	prctl(TEST_PR_SET_DUMPABLE, 0);
	test_action action;
	test_fill(&action, 0, sizeof(action));
	action.call = (void (__cdecl *)(int, void *, void *))interrupt_kept;
	sigaction(TEST_SIGINT, &action, NULL);
	port_host_interrupt();
	port_host_interrupt();
	for (int i = 0; i < 600; i++)
		Sleep(100);
	_exit(4);
}

/* and one that was to end with a status of its own */
static int never_exits()
{
	int child = fork();
	if (child)
		return child;
	prctl(TEST_PR_SET_DUMPABLE, 0);
	port_host_end_limit(6);
	port_host_end_limit(9);
	for (int i = 0; i < 600; i++)
		Sleep(100);
	_exit(4);
}

/* a child process that asks for its own interrupt, in one of the ways of test_interrupt */
static int interrupt_child(int way)
{
	fflush(NULL);
	int child = fork();
	if (child)
		return child;
	prctl(TEST_PR_SET_DUMPABLE, 0);
	test_action action;
	test_fill(&action, 0, sizeof(action));
	if (way == 1)
		action.call = (void (__cdecl *)(int, void *, void *))1; /* SIG_IGN */
	else if (way == 2)
		action.call = (void (__cdecl *)(int, void *, void *))interrupt_heard;
	sigaction(TEST_SIGINT, &action, NULL);
	if (way == 3)
	{
		unsigned long mask[32];
		test_fill(mask, 0, sizeof(mask));
		mask[0] = 1ul << (TEST_SIGINT - 1);
		sigprocmask(TEST_SIG_BLOCK, mask, NULL);
	}
	port_host_interrupt();
	/* the handler's way: the handler ends the child; should the
	   call return before it has, the child waits for it */
	for (int i = 0; i < 300; i++)
		Sleep(10);
	_exit(4);
}

/* the program's own interrupt, in a child process each: the child's status (-1 when it could not be had) */
static void test_interrupt()
{
	static const char *const ways[4] = {"default", "ignored", "handler", "blocked"};
	int statuses[4];
	for (int way = 0; way < 4; way++)
	{
		int child = interrupt_child(way);
		int status = 0;
		statuses[way] = child > 0 && waitpid(child, &status, 0) == child ? status : -1;
		if (statuses[way] != -1 && (way == 2 ? statuses[way] != 0x700 : (statuses[way] & 0x7f) != TEST_SIGINT))
			printf("NOTE the %s child's status: 0x%x\n", ways[way], statuses[way]);
	}
	TEST_CHECK("port_host_interrupt", "with the default action the process ends by the interrupt signal",
		statuses[0] != -1 && (statuses[0] & 0x7f) == TEST_SIGINT);
	TEST_CHECK("port_host_interrupt", "an ignored interrupt signal is set back to the default first",
		statuses[1] != -1 && (statuses[1] & 0x7f) == TEST_SIGINT);
	TEST_CHECK("port_host_interrupt", "a handler the program set runs, as at Ctrl+C (it ends with its own status)",
		statuses[2] == 0x700);
	TEST_CHECK("port_host_interrupt", "the signal blocked on the calling thread still ends the process",
		statuses[3] != -1 && (statuses[3] & 0x7f) == TEST_SIGINT);
}

/* how the two children that never finish are ended. from: when they began */
static void test_ends_that_never_finish(int ends, int exits, DWORD from)
{
	int kept_status = 0;
	if (ends <= 0 || waitpid(ends, &kept_status, 0) != ends)
		kept_status = -1;
	DWORD kept_for = GetTickCount() - from;
	printf("NOTE an end that never finishes: status 0x%x after %lu ms\n", kept_status, (unsigned long)kept_for);
	TEST_CHECK("port_host_interrupt", "an end that never finishes is ended by the interrupt signal after 15 s",
		kept_status != -1 && (kept_status & 0x7f) == TEST_SIGINT && kept_for >= 14900 && kept_for < 45000);
	if (exits <= 0 || waitpid(exits, &kept_status, 0) != exits)
		kept_status = -1;
	TEST_CHECK("port_host_end_limit", "an end by exit that never finishes ends with its own status, the first one given",
		kept_status == 0x600);
}

#endif

/* the packed instructions */
static void test_packed_instructions()
{
	static const float one[4] = {1.5f, -2.0f, 3.0f, 0.25f}, two[4] = {2.0f, 4.0f, 0.5f, 8.0f}, product[4] = {3.0f, -8.0f, 1.5f, 2.0f};
	unsigned char xmm0[16];
	for (int i = 0; i < 16; i++)
	{
		xmm0[i] = ((const unsigned char *)one)[i];
		g_area[0x124 + i] = ((const unsigned char *)two)[i];
	}
	long caught = g_caught;
	multiply_unaligned(g_area + 0x121, xmm0);
	g_resume = 0;
	TEST_CHECK("port_sse_fixup_install", "a product with an unaligned operand is made", g_caught == caught &&
		test_bytes_are(xmm0, (const unsigned char *)product, 16));
	const int differ = packed_check<0>();
	TEST_CHECK("port_sse_fixup_install", "each packed instruction gives the processor's own result and marks",
		differ == 0 && g_caught == caught);
	printf("NOTE packed instructions: %d of %d as the processor has them\n", TEST_PACKED_COUNT - differ, TEST_PACKED_COUNT);
}

int main()
{
	test_own_root();
	const char *mode = getenv("HALO2_PORT_TEST_MODE");
	test_in_place();
	test_count_lines();
	if (mode && test_same(mode, "crash"))
		return crash_left(fault_left);
	if (mode && test_same(mode, "nowhere"))
	{
		printf("NOTE the call to nowhere is made in 0x%08lx\n", (unsigned long)call_nowhere);
		return crash_left(call_nowhere);
	}
	test_loads();
	test_registers();
	test_stores();
	test_game_shapes();
	test_other_thread();
	test_handler_order();
	test_goes_on();
	test_refusing_pages();
	test_switch();
#ifdef __ELF__
	test_plain_handler();
	test_default_action();
	test_alternate_stacks();
	test_stack_overflows();
	/* (begun before the other children, as they take 15 s) */
	DWORD from = GetTickCount();
	int ends = never_ends(), exits = never_exits();
	test_interrupt();
	test_ends_that_never_finish(ends, exits, from);
#endif
	test_packed_instructions(); /* last, since it fills the list of places */
	unsigned long places = 0, moves = port_sse_fixup_moves(&places);
	printf("NOTE moves made: %lu, at %lu places\n", moves, places);
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
