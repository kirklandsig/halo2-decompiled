/* port/compat/not_x86/same_answers.c: calls the game's functions one after another with made-up values and writes down
   what each answers. same_answers.py builds it once for a PC and once for each kind of ARM, with the game's own objects
   and a table of calls, and holds the answers against each other.

   Everything that an answer can depend on is the same in each program: the values, a piece of memory at a fixed address
   that the pointers point into, a stack at a fixed address that is cleared before each call, and the program's own place.
   Each function has a process of its own, so what it leaves in the game's variables does not reach the next. A call that
   crashes (most pointers in the made-up memory lead nowhere) or does not end is written down as that.

   Arguments: OUT FIRST STEP TRIALS [NUMBER TRIAL]: every STEP-th function from FIRST on. */
#define _GNU_SOURCE
#include <fenv.h>
#include <pthread.h>
#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <ucontext.h>
#include <unistd.h>

struct row {
	void (*call)(const uint32_t *in, uint32_t *out);
	const char *kinds; /* of the values, a letter each */
};
extern const struct row rows[];
extern const int row_count;
/* the addresses of the functions that run before main: 4 bytes each, in 64-bit ARM code too */
extern const uint32_t __start_game_starts[] __attribute__((weak)), __stop_game_starts[] __attribute__((weak));

#define PROGRAM 0x50000000u /* same_answers.py links the program here */
#define STACK 0x58000000u
#define STACK_SIZE 0x100000u
#define MEMORY 0x60000000u
#define MEMORY_WORDS 0x1000u
#define KEPT 200 /* changed words written down one by one */
enum { VALUES = 16, LIMIT_MS = 150, MOST_STARTS = 4096 };

struct answer {
	uint32_t row, trial, status, result[2], changed, sum, words[KEPT][3];
};

static struct answer *shared;
static uint32_t *before;
static sigjmp_buf back;
static volatile sig_atomic_t stopped, calling, showing;

static uint32_t next(uint64_t *state)
{
	uint64_t z = (*state += 0x9e3779b97f4a7c15ull);
	z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
	z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
	return (uint32_t)(z ^ (z >> 31));
}

/* a float below 1.9 in size: its bits, taken for an address, lie where no program has memory */
static uint32_t float_bits(uint64_t *state)
{
	union { float f; uint32_t u; } v;
	uint32_t r = next(state);
	v.f = (float)(int32_t)(next(state) & 0xffffff) / 8388608.0f * 1.9f - 1.9f;
	return r % 16 == 0 ? 0 : r % 16 == 1 ? 0x3f800000u : r % 16 == 2 ? 0xbf800000u : v.u;
}

static uint32_t small_number(uint64_t *state)
{
	uint32_t r = next(state);
	return r % 32 == 0 ? 0xffffffffu : r % 32 == 1 ? r >> 16 : r % 32 < 8 ? 0 : (r >> 8) & 15;
}

static uint32_t place(uint64_t *state)
{
	return MEMORY + (next(state) % (MEMORY_WORDS / 2) & ~3u) * 4;
}

/* the memory by the kind of the trial: floats, whole numbers, all three mixed, addresses, or zeros with some floats */
static void fill(uint32_t *memory, int kind, uint64_t *state)
{
	for (uint32_t i = 0; i < MEMORY_WORDS; i++) {
		uint32_t r = next(state) % 8;
		memory[i] = kind == 0 ? float_bits(state) : kind == 1 ? small_number(state) :
			kind == 2 ? (r < 4 ? float_bits(state) : r < 6 ? small_number(state) : place(state)) :
			kind == 3 ? place(state) : r ? 0 : float_bits(state);
	}
}

/* an address in the program or on the stack is another one in each program */
static uint32_t plain(uint32_t word)
{
	return word - PROGRAM < STACK - PROGRAM ? 0xc0de0000u : word - STACK < 2 * STACK_SIZE ? 0x57ac0000u : word;
}

static uintptr_t stop_place, stop_address, stop_caller;

static void on_signal(int number, siginfo_t *info, void *context)
{
	mcontext_t *at = &((ucontext_t *)context)->uc_mcontext;
	stop_address = (uintptr_t)info->si_addr;
#if defined(__i386__)
	stop_place = (uintptr_t)at->gregs[REG_EIP];
	stop_caller = 0;
#elif defined(__arm__)
	stop_place = at->arm_pc;
	stop_caller = at->arm_lr;
#else
	stop_place = at->pc;
	stop_caller = at->regs[30];
#endif
	/* outside a call it is this program's own variables that a function has spoilt: no answer from this process */
	if (!calling)
	{
		static const char line[] = "the function has written over this program's own variables\n";
		if (showing && write(1, line, sizeof line - 1) < 0)
			; /* nothing else to tell it to */
		_exit(3);
	}
	calling = 0;
	stopped = number;
	siglongjmp(back, 1);
}

#if defined(__aarch64__)
/* The C library's own clear and copy whole lines with instructions (dc zva, and moves of 32 bytes) that crash the
   emulator (qemu-user 8.2) instead of the program where nobody has memory; the program then goes on somewhere else. */
#define PLAIN(result, name) __attribute__((no_builtin)) result name
PLAIN(void *, memset)(void *to, int byte, size_t size)
{
	unsigned char *at = to;
	uint64_t eight = (unsigned char)byte * 0x0101010101010101ull;
	for (; size && (uintptr_t)at & 7; size--)
		*at++ = (unsigned char)byte;
	for (; size >= 8; size -= 8, at += 8)
		*(volatile uint64_t *)at = eight;
	while (size--)
		*(volatile unsigned char *)at++ = (unsigned char)byte;
	return to;
}
PLAIN(void *, memmove)(void *to, const void *from, size_t size)
{
	volatile unsigned char *a = to;
	const volatile unsigned char *b = from;
	if (a > b && a < b + size)
		while (size--)
			a[size] = b[size];
	else
		for (size_t i = 0; i < size; i++)
			a[i] = b[i];
	return to;
}
PLAIN(void *, memcpy)(void *to, const void *from, size_t size)
{
	return memmove(to, from, size);
}
PLAIN(size_t, strlen)(const char *text)
{
	size_t length = 0;
	while (((const volatile char *)text)[length])
		length++;
	return length;
}
PLAIN(char *, strncpy)(char *to, const char *from, size_t size)
{
	size_t i = 0;
	for (; i < size && ((const volatile char *)from)[i]; i++)
		((volatile char *)to)[i] = from[i];
	for (; i < size; i++)
		((volatile char *)to)[i] = 0;
	return to;
}
#endif

static void __attribute__((noinline)) clear_stack(void)
{
	volatile unsigned char below[0x18000];
	memset((void *)below, 0, sizeof below);
	__asm__ __volatile__("" : : "r"(below) : "memory");
}

static void limit(int ms)
{
	struct itimerval t = { { 0, 0 }, { ms / 1000, ms % 1000 * 1000 } };
	setitimer(ITIMER_VIRTUAL, &t, NULL);
}

static void processor_state(void)
{
	fesetenv(FE_DFL_ENV);
#if defined(__i386__)
	/* the old float unit rounds to 53 bits while the game runs */
	unsigned short word = 0x27f;
	__asm__ __volatile__("fldcw %0" : : "m"(word));
#endif
}

/* the made-up values for a call, in words; how many words */
static int make_values(const char *kinds, uint64_t *state, uint32_t *in)
{
	int k = 0;
	for (; *kinds && k < 2 * VALUES - 1; kinds++) {
		union { double d; uint32_t u[2]; } wide;
		union { float f; uint32_t u; } v;
		switch (*kinds) {
		case 'p': in[k] = MEMORY + (uint32_t)(k + 1) * 0x400u; k++; break;
		case 'f': in[k++] = float_bits(state); break;
		case 'd': v.u = float_bits(state); wide.d = v.f; in[k++] = wide.u[0]; in[k++] = wide.u[1]; break;
		case 'l': in[k++] = small_number(state); in[k] = (int32_t)in[k - 1] < 0 ? 0xffffffffu : 0; k++; break;
		case '1': in[k++] = next(state) & 1; break;
		default: in[k++] = small_number(state); break;
		}
	}
	return k;
}

/* the values, and the first words of the memory that a pointer among them leads to */
static void print_values(const char *kinds, const uint32_t *in, int count, const uint32_t *memory)
{
	printf("%s:", kinds);
	for (int i = 0; i < count; i++)
		printf(" %08x", in[i]);
	printf("\n");
	for (int i = 0; i < count; i++)
		if (in[i] - MEMORY < MEMORY_WORDS * 4 - 32 && !(in[i] & 3)) {
			printf("  at %08x:", in[i]);
			for (int w = 0; w < 8; w++)
				printf(" %08x", memory[(in[i] - MEMORY) / 4 + w]);
			printf("\n");
		}
	fflush(stdout);
}

/* the words of the memory that the call has changed */
static void note_changes(struct answer *a, const uint32_t *memory)
{
	a->sum = 2166136261u;
	for (uint32_t i = 0; i < MEMORY_WORDS; i++) {
		uint32_t word = memory[i];
		if (word == before[i])
			continue;
		word = plain(word);
		if (a->changed < KEPT) {
			a->words[a->changed][0] = i * 4;
			a->words[a->changed][1] = word;
			a->words[a->changed][2] = before[i];
		}
		a->changed++;
		a->sum = (a->sum ^ i) * 16777619u;
		a->sum = (a->sum ^ word) * 16777619u;
	}
}

/* one call and its answer */
static void one(int number, int trial, struct answer *a, int print)
{
	uint32_t *memory = (uint32_t *)(uintptr_t)MEMORY, in[2 * VALUES], out[2] = { 0, 0 };
	uint64_t state = (uint64_t)number * 1000003u + (uint64_t)trial * 7919u + 17;
	int count;
	memset(a, 0, sizeof *a);
	a->row = (uint32_t)number;
	a->trial = (uint32_t)trial;
	fill(memory, trial % 5, &state);
	memcpy(before, memory, MEMORY_WORDS * 4);
	count = make_values(rows[number].kinds, &state, in);
	if (print)
		print_values(rows[number].kinds, in, count, memory);
	stopped = 0;
	if (sigsetjmp(back, 1) == 0) {
		clear_stack();
		processor_state();
		limit(LIMIT_MS);
		calling = 1;
		rows[number].call(in, out);
		calling = 0;
	}
	limit(0);
	processor_state();
	a->status = (uint32_t)stopped;
	if (stopped)
		return;
	a->result[0] = plain(out[0]);
	a->result[1] = out[1];
	note_changes(a, memory);
}

/* what the game does before main: its variables' starting values. One that needs the missing side is left */
static int starts(void)
{
	int count = 0;
	for (const uint32_t *f = __start_game_starts; f && f < __stop_game_starts; f++) {
		if (!*f)
			continue; /* the linker's room between two objects' */
		stopped = 0;
		if (sigsetjmp(back, 1) == 0) {
			processor_state();
			limit(LIMIT_MS);
			calling = 1;
			((void (*)(void))(uintptr_t)*f)();
			calling = 0;
		}
		limit(0);
		count += stopped == 0;
	}
	return count;
}

/* one call, with everything that is known of it */
static void show(int number, int trial)
{
	showing = 1;
	alarm(60);
	one(number, trial, shared, 1);
	printf("status %u, result %08x %08x, %u words changed, sum %08x\n", shared->status, shared->result[0], shared->result[1],
		shared->changed, shared->sum);
	if (shared->status)
		printf("stopped at %08lx, called from %08lx, on the address %lx\n", (unsigned long)stop_place, (unsigned long)stop_caller,
			(unsigned long)stop_address);
	for (uint32_t i = 0; i < shared->changed && i < KEPT; i++)
		printf("  %04x: %08x -> %08x\n", shared->words[i][0], before[shared->words[i][0] / 4], shared->words[i][1]);
}

/* the calls of a function from one trial on, in a process of its own, until one stops; how that process ended, or -1 */
static int call_in_a_process(int number, int trial, int trials)
{
	int how = 0;
	for (int i = trial; i < trials; i++)
		shared[i].status = 0xffffffffu;
	pid_t child = fork();
	if (child == 0) {
		alarm(60); /* whatever a function has done to this process, it ends */
		for (int i = trial; i < trials; i++) {
			one(number, i, &shared[i], 0);
			if (shared[i].status)
				_exit(1);
		}
		_exit(0);
	}
	return child < 0 || waitpid(child, &how, 0) != child ? -1 : how;
}

/* a function's answers to all trials into the file; 0 when no process could be made */
static int write_answers(int number, int trials, FILE *out)
{
	int crashes = 0, slow = 0;
	for (int trial = 0; trial < trials;) {
		int how = call_in_a_process(number, trial, trials);
		if (how == -1)
			return 0;
		while (trial < trials && shared[trial].status != 0xffffffffu) {
			struct answer *a = &shared[trial++];
			crashes = a->status ? crashes + 1 : 0;
			slow += a->status == SIGVTALRM;
			fwrite(a, 4, 7 + 3 * (a->changed < KEPT ? a->changed : KEPT), out);
		}
		if (how && WIFSIGNALED(how)) {
			/* it ended without a word: this trial has no answer */
			struct answer a = { .row = (uint32_t)number, .trial = (uint32_t)trial++, .status = (uint32_t)WTERMSIG(how) };
			fwrite(&a, 4, 7, out);
			crashes++;
		} else if (how && WEXITSTATUS(how) != 1)
			trial++; /* the function ended the program, or spoilt this one's variables */
		/* one call with each kind of memory, and none came back: no other will */
		if (slow > 1 || (crashes >= 5 && crashes == trial))
			break;
	}
	return 1;
}

static void catch_signals(void)
{
	static const int caught[] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGTRAP, SIGABRT, SIGVTALRM, SIGSYS };
	stack_t other = { .ss_sp = malloc(65536), .ss_size = 65536 };
	struct sigaction action = { .sa_sigaction = on_signal, .sa_flags = SA_ONSTACK | SA_NODEFER | SA_SIGINFO };
	sigaltstack(&other, NULL);
	for (unsigned i = 0; i < sizeof caught / sizeof *caught; i++)
		sigaction(caught[i], &action, NULL);
}

static char **words; /* the program's arguments */
static int word_count, status;

static void *work(void *unused)
{
	(void)unused;
	catch_signals();
	int made = starts();
	if (word_count > 6) {
		show(atoi(words[5]), atoi(words[6]));
		return NULL;
	}
	int first = atoi(words[2]), step = atoi(words[3]), trials = atoi(words[4]);
	FILE *out = fopen(words[1], "wb");
	if (!out) {
		status = 1;
		return NULL;
	}
	fprintf(stderr, "%d functions, %d starting values\n", row_count, made);
	for (int number = first; number < row_count && !status; number += step)
		status = !write_answers(number, trials, out);
	fclose(out);
	return NULL;
}

int main(int argc, char **argv)
{
	int flags = MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE;
	pthread_attr_t attributes;
	pthread_t thread;
	if (argc < 5)
		return 2;
	words = argv;
	word_count = argc;
	/* above the stack zeros: with made-up counts a function reads past its frame, whose size is another in each program */
	mmap((void *)(uintptr_t)(STACK + STACK_SIZE), STACK_SIZE, PROT_READ | PROT_WRITE, flags, -1, 0);
	void *stack = mmap((void *)(uintptr_t)STACK, STACK_SIZE, PROT_READ | PROT_WRITE, flags, -1, 0);
	void *memory = mmap((void *)(uintptr_t)MEMORY, MEMORY_WORDS * 4, PROT_READ | PROT_WRITE, flags, -1, 0);
	before = malloc(MEMORY_WORDS * 4);
	shared = mmap(NULL, 256 * sizeof *shared, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
	if (stack != (void *)(uintptr_t)STACK || memory != (void *)(uintptr_t)MEMORY || shared == MAP_FAILED) {
		perror("the fixed memory");
		return 2;
	}
	/* the game's code keeps addresses in 4 bytes, those on the stack too */
	pthread_attr_init(&attributes);
	pthread_attr_setstack(&attributes, stack, STACK_SIZE);
	if (pthread_create(&thread, &attributes, work, NULL) || pthread_join(thread, NULL))
		return 2;
	return status;
}
