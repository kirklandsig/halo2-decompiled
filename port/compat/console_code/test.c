/* Compare console and port functions on identical generated inputs. Count differences
   in their return values and the memory they change. Ignore pointer return values.
   console_code_test.py generates functions.h and loads this library into the port.
   Start at the constructor start for setup and differences for one comparison.
   Each function runs in its own process. The constructor exits before the game starts. */

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <link.h>
#include <math.h>
#include <setjmp.h>
#include <signal.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "call.h"
#include "input.h"
#include "learn.h"
#include "ways.h"
#include "truths.h"
struct part { unsigned address, offset, size, writable; };
#include "functions.h"

/* How many processes work at once, and the seconds that each has for a function: of the processor's time, and by the clock. */
enum { AT_ONCE = 6, SECONDS = 5, SECONDS_BY_THE_CLOCK = 120 };
/* With details asked for: the inputs with a difference that are told of, and the numbers that are told for each. */
enum { INPUTS_SHOWN = 3, NUMBERS_SHOWN = 12 };
/* how often a function's differences may be searched for a byte that is a bool */
enum { MOST_BOOL_SEARCHES = 60 };
/* what a line says instead of a count of differences (console_code_test.py, WHY_NOT) */
enum { NO_WAY = -1, SEVERAL_WAYS = -2, NOT_LEARNED = -3, NO_TIME = -4 };

static void tell_shape(struct function const *f)
{
	static char const *const places[] = {"eax", "ecx", "edx", "ebx", "esi", "edi"};
	int i;
	printf("# %s: ", f->name);
	for (i = 0; f->arguments[i]; i++)
		if (best.way.where[i] >= FIRST_VECTOR_REGISTER)
			printf("xmm%d ", best.way.where[i] - FIRST_VECTOR_REGISTER);
		else
			printf("%s ", best.way.where[i] == STACK_ARGUMENT ? "stack" :
				best.way.where[i] == LEFT_OUT ? "nowhere" : places[best.way.where[i]]);
	printf("(%d of %d tries far off)%s\n", best.far, TRIES, best.way.from_unit ? ", back on the float unit" : "");
	for (i = 0; i < shape.blocks * WORDS_PER_BLOCK; i++)
		if (shape.kind[i] != NUMBER || shape.truths[i])
		{
			tell_block_position("# ", i);
			printf(shape.kind[i] == POINTER ? "points to block %d\n" : shape.kind[i] == WHOLE ? "a small number\n" :
				"has truths\n", shape.to[i] + 1);
		}
}

/* Report each non-pointer block word whose replacement makes the two results agree. */
static void tell_causes(struct function const *f, struct trial *input)
{
	const unsigned sign_and_two_fraction_bits = 0x80400040u;
	int i;
	show = 0;
	for (i = 0; i < shape.blocks * WORDS_PER_BLOCK; i++)
	{
		const unsigned word = input->words[i];
		if (shape.kind[i] == POINTER)
			continue;
		input->words[i] = shape.kind[i] == WHOLE ? !word : word ^ sign_and_two_fraction_bits;
		if (compare_with_best_way(f, input) == SAME)
		{
			tell_block_position("#     by ", i);
			printf("%08x (%.9g)\n", word, *(float const *)&word);
		}
		input->words[i] = word;
	}
}

/* Compare the two functions on the numbered input, which is made in *input. Return 1 if they differ,
   or 0 if they agree or a call fails. After a difference, look for a byte that is a bool, limit it to 0 or 1
   and compare again. The function shares a budget of MOST_BOOL_SEARCHES across all its inputs. */
static int difference_of(struct function const *f, unsigned number, struct trial *input)
{
	static int searches;
	int apart;
	do
	{
		make_input(f, number, input);
		apart = compare_with_best_way(f, input);
	} while ((apart == NEAR || apart == OTHERWISE) && searches++ < MOST_BOOL_SEARCHES && learn_truth(f, input));
	return apart == NEAR || apart == OTHERWISE;
}

/* Whether the way found may be wrong: another fits as well, or nearly as well where this one has answers far off. */
static int is_doubtful(void)
{
	enum { DOUBTFUL_RUNNER_UP_PERCENT = 95 };
	return best.next == best.score || (best.far && best.next * 100 >= best.score * DOUBTFUL_RUNNER_UP_PERCENT);
}

/* Count fresh inputs on which the port and console functions differ after learning the layout and calling convention.
   If learning fails or no calling convention scores above zero, return a negative reason code and leave *tried unchanged.
   Otherwise, set *tried to the number of fresh inputs tried. Print details when told is set.
   Return a negative reason code if there is no time for a fresh input or if the functions differ and the convention
   is doubtful. */
static int differences(struct function const *f, unsigned many, int told, unsigned *tried)
{
	static struct trial input;
	unsigned i;
	int differ = 0;
	find_port_way(f);
	if (!learn(f))
		return NOT_LEARNED;

	/* If no calling convention scores above zero, try again with possible bool bytes limited to 0 and 1. */
	for (only_truths = 0; best.score <= 0 && only_truths < 2; only_truths++)
		find_way(f);
	only_truths = 0;
	if (best.score <= 0)
		return NO_WAY;
	for (i = 0; i < many && clock() < (SECONDS - 1) * CLOCKS_PER_SEC; i++)
		if (difference_of(f, TRIES + i, &input) && ++differ <= INPUTS_SHOWN && told)
		{
			show = NUMBERS_SHOWN;
			compare_with_best_way(f, &input);
			tell_causes(f, &input);
		}
	*tried = i;
	if (told)
		tell_shape(f);
	if (!i)
		return NO_TIME;
	return differ && is_doubtful() ? SEVERAL_WAYS : differ;
}

/* ---- a process for each function: called the wrong way, it may write anywhere ---- */

/* The exit status when the test itself cannot go on. A comparison's process takes one that no function under test
   ends its program with. */
enum { BROKEN = 2, COMPARISON_BROKEN = 97 };
static int broken = BROKEN;
static void __attribute__((noreturn)) give_up(char const *what)
{
	perror(what);
	_exit(broken);
}

static void __attribute__((noreturn)) test_one(struct function const *f, unsigned many, int told)
{
	const struct rlimit limit = {SECONDS, SECONDS};
	enum { TICK_MICROSECONDS = 10000 };  /* call.h stops a call on its second tick. */
	const struct itimerval clock = {{0, TICK_MICROSECONDS}, {0, TICK_MICROSECONDS}};
	broken = COMPARISON_BROKEN;
	if (setrlimit(RLIMIT_CPU, &limit) || setitimer(ITIMER_VIRTUAL, &clock, NULL))
		give_up("the time limits of a comparison");
	/* A function that wrote over a lock may then wait for it for ever, which takes no time of the processor. */
	alarm(SECONDS_BY_THE_CLOCK);
	unsigned tried = 0;
	const int differ = differences(f, many, told, &tried);
	printf("%s\t%d\t%d\t%u\n", f->name, best.variety, differ, tried);
	if (fflush(stdout) || ferror(stdout))
		give_up("the results of a comparison");
	_exit(0);
}

/* Reap one child. One that a signal ends, or that call.h ends with WRITTEN_OVER, leaves its function untested.
   Return 0 if the comparison itself broke so the parent stops launching tests. */
static int wait_for_one(void)
{
	int status;
	while (wait(&status) < 0)
		if (errno != EINTR)
			give_up("waiting for a comparison");
	return !WIFEXITED(status) || WEXITSTATUS(status) != COMPARISON_BROKEN;
}

/* Run up to AT_ONCE children. On a test harness failure, stop starting children,
   wait for the rest and return 0. */
static int test_all(unsigned many, int told)
{
	const unsigned count = sizeof(functions) / sizeof(functions[0]);
	unsigned i, running = 0;
	int good = 1;
	for (i = 0; i < count && good; i++)
	{
		if (running == AT_ONCE)
		{
			running--;
			good = wait_for_one();
			if (!good)
				break;
		}
		const pid_t child = fork();
		if (!child)
			test_one(&functions[i], many, told);
		if (child < 0)
			perror("the start of a comparison");
		good = child > 0;
		running += good;
	}
	for (; running; running--)
		good = wait_for_one() && good;
	return good;
}

/* Load the console image at its link address without running its startup code. */
static void load_console(char const *path)
{
	const int file = open(path, O_RDONLY);
	unsigned i;
	if (file < 0)
		give_up(path);
	if (mmap((void *)CONSOLE_BASE, CONSOLE_SIZE, PROT_READ | PROT_WRITE | PROT_EXEC,
			MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) != (void *)CONSOLE_BASE)
		give_up("the place of the console's program");
	for (i = 0; i < sizeof(parts) / sizeof(parts[0]); i++)
	{
		const ssize_t size = pread(file, (void *)parts[i].address, parts[i].size, parts[i].offset);
		if (size >= 0 && size != (ssize_t)parts[i].size)
			errno = EIO;
		if (size != (ssize_t)parts[i].size)
			give_up("the console's program");
		if (!parts[i].writable)
			mprotect((void *)parts[i].address, parts[i].size, PROT_READ | PROT_EXEC);
	}
	close(file);
}

/* Make the main program's loaded data writable so copy_globals can supply
   the same input to both programs. Some console globals are constants in
   the port. Return 1 to stop before visiting any libraries. */
static int open_constants(struct dl_phdr_info *program, size_t size, void *state)
{
	int i;
	(void)size, (void)state;
	for (i = 0; i < program->dlpi_phnum; i++)
	{
		const ElfW(Phdr) *part = &program->dlpi_phdr[i];
		const unsigned start = (program->dlpi_addr + part->p_vaddr) & ~(unsigned)PAGE_OFFSET_MASK;
		if (part->p_type == PT_LOAD && !(part->p_flags & PF_X))
			mprotect((void *)start, program->dlpi_addr + part->p_vaddr + part->p_memsz - start, PROT_READ | PROT_WRITE);
	}
	return 1;        /* the program is the first, and no library is wanted */
}

static void __attribute__((constructor)) start(int count, char **words)
{
	char *end = "";
	errno = 0;
	const long many = count < 3 ? 0 : strtol(words[2], &end, 10);
	if (errno || *end || many <= 0 || many > INT_MAX - TRIES)
	{
		fprintf(stderr, "expected the console's program and how many inputs, from 1 to %d\n", INT_MAX - TRIES);
		_exit(2);
	}
	load_console(words[1]);
	if (!make_room() || !catch_faults())
		give_up("the room and the signals of the test");
	dl_iterate_phdr(open_constants, NULL);
	_exit(test_all((unsigned)many, count > 3) ? 0 : 2);
}
