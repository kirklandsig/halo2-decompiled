/* Call game functions with the same inputs on a PC and on ARM so same_answers.py
   can compare their results and memory changes. Start at work for the choice
   between a batch and a single call. write_answers runs the batch for one function.
   A child runs successive trials. After a crash the parent starts a fresh child
   for any further trials. run_trial records one call and show prints it in detail. */
#define _GNU_SOURCE
#include <errno.h>
#include <fenv.h>
#include <limits.h>
#include <pthread.h>
#include <setjmp.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <ucontext.h>
#include <unistd.h>

typedef void trial_call(const uint32_t *in, uint32_t *out);

struct row {
	trial_call *call;
	const char *kinds; /* One type code per argument, from SPELLED in same_answers.py. */
};
extern const struct row rows[];
extern const int row_count;
/* the addresses of the game constructors that work runs before the trials: 4 bytes each, in 64-bit ARM code too */
extern const uint32_t __start_game_starts[] __attribute__((weak)), __stop_game_starts[] __attribute__((weak));

#define PROGRAM 0x50000000u /* same_answers.py links the program here */
#define STACK 0x58000000u
#define STACK_SIZE 0x100000u
#define MEMORY 0x60000000u
#define MEMORY_WORDS 0x1000u
#define MEMORY_BYTES (MEMORY_WORDS * sizeof(uint32_t))
#define POINTER_STRIDE_BYTES 0x400u /* per argument word, including both words of a double */
#define FNV_OFFSET_BASIS 2166136261u
#define FNV_PRIME 16777619u
#define KEPT 200 /* changed words written down one by one */
enum { VALUES = 16, LIMIT_MS = 150, MAX_TRIALS = 250, CHILD_SECONDS = 60, SIGNAL_STACK_SIZE = 65536 };

struct answer {
	uint32_t row, trial, status, result[2], changed, sum, words[KEPT][3];
};

/* The parent reads only complete records after waitpid. A child can
   die at any point, including while it is filling in the next one. */
static struct batch {
	volatile sig_atomic_t completed;
	int timer_error;
	struct answer answers[MAX_TRIALS];
} *shared;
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

/* Returns the bits of a random small float, favoring zero and both signs of one. */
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
	return MEMORY + (next(state) % (MEMORY_WORDS / 2) & ~3u) * sizeof(uint32_t);
}

enum memory_pattern {
	FLOATS, SMALL_INTEGERS, MIXED, POINTERS, MOSTLY_ZERO, PATTERN_COUNT
};

/* Fill trial memory from the same random sequence on every processor.
   Each word consumes the first draw even when the pattern ignores it. */
static void fill(uint32_t *memory, enum memory_pattern pattern, uint64_t *state)
{
	for (uint32_t i = 0; i < MEMORY_WORDS; i++) {
		uint32_t r = next(state) % 8;
		switch (pattern) {
		case FLOATS:
			memory[i] = float_bits(state);
			break;
		case SMALL_INTEGERS:
			memory[i] = small_number(state);
			break;
		case MIXED:
			memory[i] = r < 4 ? float_bits(state) : r < 6 ? small_number(state) : place(state);
			break;
		case POINTERS:
			memory[i] = place(state);
			break;
		case MOSTLY_ZERO:
		default:
			memory[i] = r ? 0 : float_bits(state);
			break;
		}
	}
}

/* Replaces a word in the program or stack address range with a marker for that range.
   The addresses can differ between builds. */
static uint32_t normalize_address_word(uint32_t word)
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
	/* A signal outside a guarded call may mean the test program's
	   own data is damaged. Stop without recording another answer. */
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
/* On unmapped memory, libc's dc zva and 32-byte moves can crash
   qemu-user 8.2. Use smaller accesses so the test program can catch
   the fault. */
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
	if (setitimer(ITIMER_VIRTUAL, &t, NULL)) {
		shared->timer_error = errno;
		_exit(2);
	}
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

/* Generates the arguments for a trial call and returns the number of words they occupy.
   Doubles and 64-bit integers take two words each. */
static int make_values(const char *kinds, uint64_t *state, uint32_t *in)
{
	int k = 0;
	for (; *kinds && k < 2 * VALUES - 1; kinds++) {
		union { double d; uint32_t u[2]; } wide;
		union { float f; uint32_t u; } v;
		switch (*kinds) {
		case 'p':
			in[k] = MEMORY + (uint32_t)(k + 1) * POINTER_STRIDE_BYTES;
			k++;
			break;
		case 'f':
			in[k++] = float_bits(state);
			break;
		case 'd':
			v.u = float_bits(state);
			wide.d = v.f;
			in[k++] = wide.u[0];
			in[k++] = wide.u[1];
			break;
		case 'l':
			in[k++] = small_number(state);
			in[k] = (int32_t)in[k - 1] < 0 ? 0xffffffffu : 0;
			k++;
			break;
		case '1':
			in[k++] = next(state) & 1;
			break;
		default:
			in[k++] = small_number(state);
			break;
		}
	}
	return k;
}

/* Print the arguments and a preview of trial memory at each aligned pointer. */
static void print_values(const char *kinds, const uint32_t *in, int count, const uint32_t *memory)
{
	enum { preview_words = 8 };
	printf("%s:", kinds);
	for (int i = 0; i < count; i++)
		printf(" %08x", in[i]);
	printf("\n");
	for (int i = 0; i < count; i++)
		if (in[i] - MEMORY < MEMORY_BYTES - preview_words * sizeof(*memory) && in[i] % sizeof(*memory) == 0) {
			printf("  at %08x:", in[i]);
			for (int w = 0; w < preview_words; w++)
				printf(" %08x", memory[(in[i] - MEMORY) / sizeof(*memory) + w]);
			printf("\n");
		}
	fflush(stdout);
}

/* Counts and hashes the words the call changed in trial memory, including their indices.
   Saves the first KEPT changes individually so same_answers.py can compare their values. */
static void note_changes(struct answer *a, const uint32_t *memory)
{
	a->sum = FNV_OFFSET_BASIS;
	for (uint32_t i = 0; i < MEMORY_WORDS; i++) {
		uint32_t word = memory[i];
		if (word == before[i])
			continue;
		word = normalize_address_word(word);
		if (a->changed < KEPT) {
			a->words[a->changed][0] = i * sizeof(word);
			a->words[a->changed][1] = word;
			a->words[a->changed][2] = before[i];
		}
		a->changed++;
		a->sum = (a->sum ^ i) * FNV_PRIME;
		a->sum = (a->sum ^ word) * FNV_PRIME;
	}
}

/* Return the signal that interrupted the call, or zero on success.
   The frame holding sigsetjmp must stay active until the call finishes. */
static int guard_call(trial_call *call, const uint32_t *in, uint32_t *out)
{
	stopped = 0;
	if (sigsetjmp(back, 1) == 0) {
		processor_state();
		limit(LIMIT_MS);
		calling = 1;
		call(in, out);
		calling = 0;
	}
	limit(0);
	return stopped;
}

/* Runs one trial of a game function and records its result and memory changes.
   The row and trial determine the inputs so a replay gets the same values.
   A caught signal leaves its number in status and no result or memory changes. */
static void run_trial(int number, int trial, struct answer *a, int print)
{
	uint32_t *memory = (uint32_t *)(uintptr_t)MEMORY, in[2 * VALUES], out[2] = { 0, 0 };
	uint64_t state = (uint64_t)number * 1000003u + (uint64_t)trial * 7919u + 17;
	int count;
	memset(a, 0, sizeof *a);
	a->row = (uint32_t)number;
	a->trial = (uint32_t)trial;
	fill(memory, trial % PATTERN_COUNT, &state);
	memcpy(before, memory, MEMORY_BYTES);
	count = make_values(rows[number].kinds, &state, in);
	if (print)
		print_values(rows[number].kinds, in, count, memory);
	/* Only trials need repeatable stack contents and a clean float state for recording the result. */
	clear_stack();
	a->status = (uint32_t)guard_call(rows[number].call, in, out);
	processor_state();
	if (a->status)
		return;
	a->result[0] = normalize_address_word(out[0]);
	a->result[1] = out[1];
	note_changes(a, memory);
}

/* Call the constructor at the four-byte address in the game_starts table. */
static void call_constructor(const uint32_t *entry, uint32_t *unused)
{
	(void)unused;
	((void (*)(void))(uintptr_t)*entry)();
}

/* Runs the game constructors before the trials and counts those that return normally.
   A caught signal or timeout leaves the next constructor to run. */
static int starts(void)
{
	int count = 0;
	for (const uint32_t *f = __start_game_starts; f && f < __stop_game_starts; f++) {
		if (!*f)
			continue; /* Skip zero padding between object files. */
		if (!guard_call(call_constructor, f, NULL))
			count++;
	}
	return count;
}

/* Replay one trial and print its inputs, result, any fault and the saved changes. */
static void show(int number, int trial)
{
	struct answer *a = &shared->answers[0];
	showing = 1;
	alarm(CHILD_SECONDS);
	run_trial(number, trial, a, 1);
	printf("status %u, result %08x %08x, %u words changed, sum %08x\n", a->status, a->result[0], a->result[1],
		a->changed, a->sum);
	if (a->status)
		printf("stopped at %08lx, called from %08lx, on the address %lx\n",
			(unsigned long)stop_place, (unsigned long)stop_caller, (unsigned long)stop_address);
	for (uint32_t i = 0; i < a->changed && i < KEPT; i++)
		printf("  %04x: %08x -> %08x\n", a->words[i][0], a->words[i][2], a->words[i][1]);
}

/* Runs one function's remaining trials in a child until a trial stops or all finish.
   Returns the child's wait status or -1 on error. */
static int call_in_a_process(int number, int trial, int trials)
{
	int wait_status;
	shared->completed = trial;
	pid_t child = fork();
	if (child < 0)
		return -1;
	if (!child) {
		alarm(CHILD_SECONDS);
		for (int i = trial; i < trials; i++) {
			struct answer *a = &shared->answers[i];
			run_trial(number, i, a, 0);
			shared->completed = i + 1;
			if (a->status)
				break;
		}
		_exit(0);
	}
	while (waitpid(child, &wait_status, 0) < 0)
		if (errno != EINTR)
			return -1;
	if (shared->timer_error) {
		errno = shared->timer_error;
		return -1;
	}
	return wait_status;
}

/* Write one answer and return true only if the entire record is written.
   The reader in same_answers.py expects seven words followed by
   triples of offset, new value and original value. */
static int write_answer(FILE *out, const struct answer *a)
{
	size_t kept = a->changed < KEPT ? a->changed : KEPT;
	size_t count = (offsetof(struct answer, words) + kept * sizeof(a->words[0])) / sizeof(uint32_t);
	return fwrite(a, sizeof(uint32_t), count, out) == count;
}

/* Run one function's trials and write their answers. Return zero on a
   process, timer or write error. Return one on success, even when
   repeated crashes or timeouts end the trials early. */
static int write_answers(int number, int trials, FILE *out)
{
	int crashes = 0, slow = 0;
	for (int trial = 0; trial < trials;) {
		int wait_status = call_in_a_process(number, trial, trials);
		if (wait_status < 0)
			return 0;
		int caught = 0;
		while (trial < shared->completed) {
			const struct answer *a = &shared->answers[trial++];
			caught = a->status != 0;
			crashes = caught ? crashes + 1 : 0;
			slow += a->status == SIGVTALRM;
			if (!write_answer(out, a))
				return 0;
		}
		/* A caught signal already has a record. An uncaught one
		   interrupts the next call. A direct exit gives no answer. */
		if (!caught && trial < trials) {
			if (WIFSIGNALED(wait_status)) {
				struct answer a = { .row = number, .trial = trial, .status = WTERMSIG(wait_status) };
				if (!write_answer(out, &a))
					return 0;
				crashes++;
			}
			trial++;
		}
		/* Stop after two recorded SIGVTALRM timeouts or if all five initial trials crash.
		   An uncaught child alarm counts as a crash. */
		if (slow > 1 || (crashes >= 5 && crashes == trial))
			break;
	}
	return 1;
}

static int catch_signals(void)
{
	static const int caught[] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGTRAP, SIGABRT, SIGVTALRM, SIGSYS };
	stack_t other = { .ss_sp = malloc(SIGNAL_STACK_SIZE), .ss_size = SIGNAL_STACK_SIZE };
	struct sigaction action = { .sa_sigaction = on_signal, .sa_flags = SA_ONSTACK | SA_NODEFER | SA_SIGINFO };
	if (!other.ss_sp || sigaltstack(&other, NULL))
		return 0;
	for (unsigned i = 0; i < sizeof caught / sizeof *caught; i++)
		if (sigaction(caught[i], &action, NULL))
			return 0;
	return 1;
}

static const char *output;
static int first, step, trials, show_row = -1, show_trial, status;

static void *work(void *unused)
{
	(void)unused;
	if (!catch_signals()) {
		status = 2;
		return NULL;
	}
	int made = starts();
	if (show_row >= 0) {
		show(show_row, show_trial);
		return NULL;
	}
	FILE *out = fopen(output, "wb");
	if (!out) {
		perror(output);
		status = 1;
		return NULL;
	}
	fprintf(stderr, "%d functions, %d starting values\n", row_count, made);
	for (long long number = first; number < row_count && !status; number += step)
		status = !write_answers((int)number, trials, out);
	if (fclose(out))
		status = 1;
	if (status)
		perror(output);
	return NULL;
}

static int argument(const char *text, int minimum, int maximum, int *out)
{
	char *end;
	errno = 0;
	long value = strtol(text, &end, 10);
	if (errno || end == text || *end || value < minimum || value > maximum)
		return 0;
	*out = (int)value;
	return 1;
}

int main(int argc, char **argv)
{
	int flags = MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE;
	pthread_attr_t attributes;
	pthread_t thread;
	if ((argc != 5 && argc != 7) || !argument(argv[2], 0, INT_MAX, &first) ||
		!argument(argv[3], 1, INT_MAX, &step) || !argument(argv[4], 1, MAX_TRIALS, &trials) ||
		(argc == 7 && (!argument(argv[5], 0, row_count - 1, &show_row) || !argument(argv[6], 0, INT_MAX, &show_trial)))) {
		fprintf(stderr, "usage: %s OUT FIRST STEP TRIALS [ROW TRIAL] (1 to %d trials)\n", argv[0], MAX_TRIALS);
		return 2;
	}
	output = argv[1];

	/* Leave zeros above the stack for calls that read past their frame.
	   Every build must see the same addresses and initial bytes. */
	void *stack = mmap((void *)(uintptr_t)STACK, 2 * STACK_SIZE, PROT_READ | PROT_WRITE, flags, -1, 0);
	void *memory = mmap((void *)(uintptr_t)MEMORY, MEMORY_BYTES, PROT_READ | PROT_WRITE, flags, -1, 0);
	before = malloc(MEMORY_BYTES);
	shared = mmap(NULL, sizeof *shared, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
	if (!before || stack != (void *)(uintptr_t)STACK || memory != (void *)(uintptr_t)MEMORY || shared == MAP_FAILED) {
		fprintf(stderr, "cannot allocate the fixed stack, trial memory or answers\n");
		return 2;
	}

	/* A system stack could put game pointers above 4 GB. */
	int error = pthread_attr_init(&attributes);
	if (!error) {
		error = pthread_attr_setstack(&attributes, stack, STACK_SIZE);
		if (!error)
			error = pthread_create(&thread, &attributes, work, NULL);
		pthread_attr_destroy(&attributes);
	}
	if (!error)
		error = pthread_join(thread, NULL);
	if (error) {
		fprintf(stderr, "trial thread: %s\n", strerror(error));
		return 2;
	}
	return status;
}
