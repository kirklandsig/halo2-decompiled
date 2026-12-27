/* port/runtime/arm_faults.c: what sse_fixup.c does for faults on x86, for ARM
   Linux: a crash's report, a signal stack for each thread, and the program's own
   interrupt (host_faults.h). A report goes to the standard error: the signal,
   the registers, and the words on the stack that may be callers. The signal
   then goes to whoever had it before. */

#define _GNU_SOURCE

#if (defined(__arm__) || defined(__aarch64__)) && defined(__linux__)

#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <sys/mman.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>

#include "host_faults.h"
#include "host_settings.h"

#define PORT_FAULT_STACK 65536u /* bytes of a thread's signal stack */

/* the ends of the program's code, from the linker */
extern const char __executable_start[] __attribute__((weak));
extern const char etext[] __attribute__((weak));

static const int port_fault_signals[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT};
enum { PORT_FAULT_SIGNALS = sizeof(port_fault_signals) / sizeof(port_fault_signals[0]) };
static struct sigaction port_fault_before[PORT_FAULT_SIGNALS];

/* a line of the report, built without the C library's buffers: the program may
   have crashed in them */
struct port_fault_line
{
	char text[1024];
	unsigned length;
};

static void port_fault_say(struct port_fault_line *line, const char *text)
{
	while (*text && line->length < sizeof(line->text) - 1)
		line->text[line->length++] = *text++;
}

/* Append the name and hexadecimal value to the report line. Use eight digits
   unless the value needs sixteen. The program itself lies below 4 GB even
   in a 64-bit build. */
static void port_fault_hex(struct port_fault_line *line, const char *name, uint64_t value)
{
	char digits[] = "0x0000000000000000";
	int last = value >> 32 ? 17 : 9, i;
	digits[last + 1] = 0;
	for (i = last; i > 1; i--, value >>= 4)
		digits[i] = "0123456789abcdef"[value & 15];
	port_fault_say(line, name);
	port_fault_say(line, digits);
}

static void port_fault_end_line(struct port_fault_line *line)
{
	line->text[line->length++] = '\n';
	if (write(2, line->text, line->length) < 0)
		; /* nothing else to tell it to */
	line->length = 0;
}

/* Restore the previous signal handler and report the crash. A faulting
   instruction runs again on return, so the previous handler gets the fault.
   An abort continues on its own. Raise the division signal again after the
   report because the division would otherwise continue.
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
	/* 64-bit ARM divides by zero without a fault. 32-bit ARM divides whole numbers in a function of the compiler's
	   library, and that raises the signal itself for a zero */
	const int divided = signal == SIGFPE && info->si_code == SI_TKILL && info->si_pid == getpid();
	struct port_fault_line line = {{0}, 0};
	int i, said = 0;
	for (i = 0; i < PORT_FAULT_SIGNALS; i++)
		if (port_fault_signals[i] == signal)
			sigaction(signal, &port_fault_before[i], NULL);
	/* A signal sent by another thread or process has no faulting instruction to retry. */
	if (signal != SIGABRT && !divided && info->si_code <= 0)
	{
		raise(signal);
		return;
	}
	port_fault_say(&line, "port runtime: the game crashed: ");
	port_fault_say(&line, signal == SIGSEGV ? "memory it has no access to" : signal == SIGBUS ? "an address the load cannot take" :
		signal == SIGILL ? "an instruction the processor does not have" : signal == SIGFPE ?
		"an arithmetic fault, mostly a whole number divided by zero" : "its own abort");
	if (info->si_code > 0) /* a raised signal has the sender's number in its place */
		port_fault_hex(&line, ", address ", (uintptr_t)info->si_addr);
	port_fault_hex(&line, ", at ", pc);
	port_fault_hex(&line, ", called from ", caller);
	port_fault_end_line(&line);
	port_fault_say(&line, "port runtime: ");
	for (i = 0; i < (int)(sizeof(names) / sizeof(names[0])); i++)
		port_fault_hex(&line, names[i], registers[i]);
	port_fault_end_line(&line);
	/* Report up to 40 stack words that point into the program's code.
	   Stop at the next 4096-byte boundary because the next page may be absent.
	   If reading the stack faults again, the signal is blocked here, so the
	   process ends as it would on the first fault. */
	port_fault_say(&line, "port runtime: on the stack:");
	for (i = 0; i < 4096 && said < 40 && ((uintptr_t)(stack + i) & 0xfff || !i); i++)
		if (etext && stack[i] >= (uintptr_t)__executable_start && stack[i] < (uintptr_t)etext)
		{
			port_fault_hex(&line, " ", stack[i]);
			said++;
		}
	port_fault_end_line(&line);
	if (divided)
		raise(signal); /* the division would go on after a return */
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

/* ---- each thread's stack for the handler, given back when the thread ends ---- */

static pthread_key_t port_fault_key;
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
	pthread_key_create(&port_fault_key, port_fault_thread_ends);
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
	stack.ss_sp = mmap(NULL, PORT_FAULT_STACK, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (stack.ss_sp == MAP_FAILED)
		return 0;
	stack.ss_size = PORT_FAULT_STACK;
	stack.ss_flags = 0;
	if (sigaltstack(&stack, NULL) != 0)
	{
		munmap(stack.ss_sp, PORT_FAULT_STACK);
		return 0;
	}
	pthread_once(&port_fault_once, port_fault_make_key);
	pthread_setspecific(port_fault_key, stack.ss_sp);
	return 1;
}

/* ---- the program's own interrupt ---- */

/* files.c's; a weak name, null in a program without it */
void port_files_finish(void) __attribute__((weak));

/* Send SIGINT as at Ctrl+C. A handler may return. Unlike the x86 handler
   in sse_fixup.c, the ARM handler has no shutdown timer. The two-second
   fallback below applies only when the default action should end the program. */
void PORT_HOST_CALL port_host_interrupt(void)
{
	static const char line[] = "port runtime: an interrupt from the program (port_host_interrupt); the program "
		"ends as at Ctrl+C (the interrupt signal)\n";
	struct sigaction now;
	sigset_t interrupt;
	int handled = 0;
	if (sigaction(SIGINT, NULL, &now) == 0)
	{
		if (!(now.sa_flags & SA_SIGINFO) && now.sa_handler == SIG_IGN)
			signal(SIGINT, SIG_DFL);
		else
			handled = (now.sa_flags & SA_SIGINFO) || now.sa_handler != SIG_DFL;
	}
	if (write(2, line, sizeof(line) - 1) < 0)
		; /* the line is a courtesy */
	/* the signal's default action runs no exit-time function, so a saved
	   file being written is waited for here (files.c) */
	if (!handled && port_files_finish)
		port_files_finish();
	sigemptyset(&interrupt);
	sigaddset(&interrupt, SIGINT);
	pthread_sigmask(SIG_UNBLOCK, &interrupt, NULL);
	kill(getpid(), SIGINT);
	if (!handled)
	{
		struct timespec wait = {2, 0};
		nanosleep(&wait, NULL);
		_exit(128 + SIGINT);
	}
}

__attribute__((constructor)) static void port_fault_start(void)
{
	struct sigaction action = {0};
	int i;
	port_host_fault_stack();
	action.sa_sigaction = port_fault_handler;
	action.sa_flags = SA_SIGINFO | SA_ONSTACK;
	sigemptyset(&action.sa_mask);
	for (i = 0; i < PORT_FAULT_SIGNALS; i++)
		sigaction(port_fault_signals[i], &action, &port_fault_before[i]);
}

#else

/* an empty file is not valid C */
typedef int port_arm_faults_not_arm;

#endif
