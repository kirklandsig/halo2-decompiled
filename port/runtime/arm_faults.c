/* port/runtime/arm_faults.c: what sse_fixup.c does for faults on x86, for ARM
   Linux: a crash's report, optional per-thread signal stacks, and the program's own
   interrupt (host_faults.h). A report goes to the standard error: the signal,
   the registers, and the words on the stack that may be callers. The handler
   restores the previous signal action. It leaves abort() to raise SIGABRT
   again. */

#define _GNU_SOURCE

#if (defined(__arm__) || defined(__aarch64__)) && defined(__linux__)

#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>

#include "host_faults.h"
#include "host_settings.h"
#include "fault_line.h"

#define PORT_FAULT_STACK 65536u /* bytes of a thread's signal stack */

/* the start of the executable and the end of its text, from the linker */
extern const char __executable_start[] __attribute__((weak));
extern const char etext[] __attribute__((weak));

/* the signals of a crash, with their words */
static const struct { int number; const char *words; } port_fault_signals[] = {
	{SIGSEGV, "memory it has no access to"},
	{SIGBUS, "an address the load cannot take"},
	{SIGILL, "an instruction the processor does not have"},
	{SIGFPE, "an arithmetic fault, mostly a whole number divided by zero"},
	{SIGABRT, "its own abort"},
};
#define PORT_FAULT_SIGNALS ((int)(sizeof(port_fault_signals) / sizeof(port_fault_signals[0])))
static struct sigaction port_fault_before[PORT_FAULT_SIGNALS];

static void port_fault_put_named(struct port_fault_line *line, const char *name, uint64_t value)
{
	port_fault_put(line, name);
	port_fault_put_hex(line, value);
}

/* Restore the previous signal handler and report the crash. A faulting
   instruction runs again on return, so the previous handler gets the fault.
   An abort continues on its own. Raise a presumed division signal again
   after the report because the division helper could otherwise return.
   For other signals sent by a thread or process, skip the report and raise
   the signal again. There is no faulting instruction to retry. */
static void port_fault_handler(int signal, siginfo_t *info, void *context)
{
	const mcontext_t *at = &((const ucontext_t *)context)->uc_mcontext;
#if defined(__arm__)
	static const char *const names[] = {"r0 ", " r1 ", " r2 ", " r3 ", " r4 ", " r5 ", " r6 ", " r7 ", " r8 ", " r9 ",
		" r10 ", " fp ", " ip ", " sp ", " lr ", " pc "};
	const unsigned long *registers = &at->arm_r0;
	uintptr_t pc = at->arm_pc, caller = at->arm_lr, sp = at->arm_sp;
#else
	static const char *const names[] = {"x0 ", " x1 ", " x2 ", " x3 ", " x4 ", " x5 ", " x6 ", " x7 ", " x8 ", " x9 ",
		" x10 ", " x11 ", " x12 ", " x13 ", " x14 ", " x15 ", " x16 ", " x17 ", " x18 ", " x19 ", " x20 ", " x21 ",
		" x22 ", " x23 ", " x24 ", " x25 ", " x26 ", " x27 ", " x28 ", " fp ", " lr ", " sp ", " pc "};
	const unsigned long long *registers = &at->regs[0]; /* sp and pc follow the 31 */
	uintptr_t pc = at->pc, caller = at->regs[30], sp = at->sp;
#endif
	const uintptr_t *stack = (const uintptr_t *)(sp & ~(sizeof(uintptr_t) - 1));
	/* A 32-bit ARM division helper can raise SIGFPE for a zero divisor. On either ARM target, treat a
	   thread-directed SIGFPE from this process as a division fault. */
	const int divided = signal == SIGFPE && info->si_code == SI_TKILL && info->si_pid == getpid();
	struct port_fault_line line = {{0}, 0};
	int i, said = 0, which = 0;
	while (which < PORT_FAULT_SIGNALS - 1 && port_fault_signals[which].number != signal)
		which++;
	sigaction(signal, &port_fault_before[which], NULL);
	/* A signal sent by another thread or process has no faulting instruction to retry. */
	if (signal != SIGABRT && !divided && info->si_code <= 0)
	{
		raise(signal);
		return;
	}
	port_fault_put(&line, "port runtime: the game crashed: ");
	port_fault_put(&line, port_fault_signals[which].words);
	if (info->si_code > 0) /* a raised signal has the sender's number in its place */
		port_fault_put_named(&line, ", address ", (uintptr_t)info->si_addr);
	port_fault_put_named(&line, ", at ", pc);
	port_fault_put_named(&line, ", called from ", caller);
	port_fault_write(&line);
	port_fault_put(&line, "port runtime: ");
	for (i = 0; i < (int)(sizeof(names) / sizeof(names[0])); i++)
		port_fault_put_named(&line, names[i], registers[i]);
	port_fault_write(&line);
	/* Report up to 40 stack words in the range [__executable_start, etext).
	   Stop at the next 4096-byte boundary because the next page may be absent.
	   If reading the stack raises the same fault signal again, that signal
	   is blocked here.
	   A different fault signal can still run its own handler. */
	port_fault_put(&line, "port runtime: on the stack:");
	for (i = 0; said < 40 && (i == 0 || ((uintptr_t)(stack + i) & 0xfff)); i++)
		if (etext && stack[i] >= (uintptr_t)__executable_start && stack[i] < (uintptr_t)etext)
		{
			port_fault_put_named(&line, " ", stack[i]);
			said++;
		}
	port_fault_write(&line);
	if (divided)
		raise(signal); /* a division helper could otherwise return */
}

/* ---- the x86 fix-up's calls (host_faults.h): there is none here ---- */

int PORT_HOST_CALL port_sse_fixup_install(void)
{
	return 0;
}

unsigned long PORT_HOST_CALL port_sse_fixup_count(unsigned long *places)
{
	if (places)
		*places = 0;
	return 0;
}

/* ---- stacks allocated here for the handler, given back when the thread ends ---- */

static pthread_key_t port_fault_key;
static int port_fault_keyed;
static pthread_once_t port_fault_once = PTHREAD_ONCE_INIT;

static void port_fault_thread_ends(void *memory)
{
	stack_t none = {0};
	none.ss_flags = SS_DISABLE;
	sigaltstack(&none, NULL);
	munmap(memory, PORT_FAULT_STACK);
}

static void port_fault_make_key(void)
{
	port_fault_keyed = pthread_key_create(&port_fault_key, port_fault_thread_ends) == 0;
}

int PORT_HOST_CALL port_host_fault_stack(void)
{
	stack_t stack;
	if (port_setting_off("HALO2_PORT_FAULT_STACK"))
		return 0;
	if (sigaltstack(NULL, &stack) != 0)
		return 0;
	if (!(stack.ss_flags & SS_DISABLE))
		return 1;
	/* Arrange for cleanup before installing a new stack. */
	pthread_once(&port_fault_once, port_fault_make_key);
	if (!port_fault_keyed)
		return 0;
	stack.ss_sp = mmap(NULL, PORT_FAULT_STACK, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (stack.ss_sp == MAP_FAILED)
		return 0;
	stack.ss_size = PORT_FAULT_STACK;
	stack.ss_flags = 0;
	if (pthread_setspecific(port_fault_key, stack.ss_sp) != 0)
	{
		munmap(stack.ss_sp, PORT_FAULT_STACK);
		return 0;
	}
	if (sigaltstack(&stack, NULL) != 0)
	{
		if (pthread_setspecific(port_fault_key, NULL) == 0)
			munmap(stack.ss_sp, PORT_FAULT_STACK);
		return 0;
	}
	return 1;
}

#include "program_end_linux.h"

__attribute__((constructor)) static void port_fault_start(void)
{
	struct sigaction action = {0};
	int i;
	port_host_fault_stack();
	action.sa_sigaction = port_fault_handler;
	action.sa_flags = SA_SIGINFO | SA_ONSTACK;
	sigemptyset(&action.sa_mask);
	for (i = 0; i < PORT_FAULT_SIGNALS; i++)
		sigaction(port_fault_signals[i].number, &action, &port_fault_before[i]);
}

#else

/* an empty file is not valid C */
typedef int port_arm_faults_not_arm;

#endif
