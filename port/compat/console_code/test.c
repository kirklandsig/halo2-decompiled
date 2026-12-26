/* port/compat/console_code/test.c: calls functions of the console's program and the port's of the same name on the same
   made-up input and counts the results that differ. console_code_test.py writes the table of functions (functions.h), makes
   this a library, and has the port's own program load it: it runs ahead of the program's start-up code and ends the
   program. */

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
#include <unistd.h>

#include "call.h"
#include "input.h"
#include "learn.h"
#include "ways.h"
#include "truths.h"
struct part { unsigned address, offset, size, writable; };
#include "functions.h"

enum { AT_ONCE = 6, SECONDS = 3, SHOWN = 3, NUMBERS_SHOWN = 12, MOST_LOOKS = 60 };
/* what a line says instead of a count of differences (console_code_test.py, WHY_NOT) */
enum { NO_WAY = -1, SEVERAL_WAYS = -2, NOT_LEARNT = -3 };

static void tell_shape(struct function const *f)
{
	static char const *const places[] = {"eax", "ecx", "edx", "ebx", "esi", "edi"};
	int i;
	printf("# %s: ", f->name);
	for (i = 0; f->arguments[i]; i++)
		if (best.way.where[i] >= 'X')
			printf("xmm%d ", best.way.where[i] - 'X');
		else
			printf("%s ", best.way.where[i] == 'S' ? "stack" : places[best.way.where[i]]);
	printf("(%d of %d tries far off)%s\n", best.far, TRIES, best.way.from_unit ? ", back on the float unit" : "");
	for (i = 0; i < shape.blocks * NUMBERS; i++)
		if (shape.kind[i] != NUMBER || shape.truths[i])
		{
			printf("# block %d, +0x%x: ", i / NUMBERS + 1, i % NUMBERS * 4);
			printf(shape.kind[i] == POINTER ? "points to block %d\n" : shape.kind[i] == WHOLE ? "a small number\n" :
				"has truths\n", shape.to[i] + 1);
		}
}

/* names the words of an input that a difference comes from: with another number there it goes */
static void tell_causes(struct function const *f, struct trial *input)
{
	int i;
	show = 0;
	for (i = 0; i < shape.blocks * NUMBERS; i++)
	{
		const unsigned word = input->words[i];
		if (shape.kind[i] == POINTER)
			continue;
		input->words[i] = shape.kind[i] == WHOLE ? !word : word ^ 0x80400040;
		if (apart_with(f, input) == SAME)
			printf("#     by block %d, +0x%x: %08x (%.9g)\n", i / NUMBERS + 1, i % NUMBERS * 4, word, *(float const *)&word);
		input->words[i] = word;
	}
}

/* the difference of the input with this number, once every truth is known that it could come from */
static int difference_of(struct function const *f, unsigned number, struct trial *input)
{
	static int looked;
	int apart;
	do
	{
		make_input(f, number, input);
		apart = apart_with(f, input);
	} while ((apart == NEAR || apart == OTHERWISE) && looked++ < MOST_LOOKS && learn_truth(f, input));
	return apart == NEAR || apart == OTHERWISE;
}

/* how many of so many inputs give another result than the console's, or why that cannot be said */
static int differences(struct function const *f, unsigned many, int told)
{
	static struct trial input;
	unsigned i;
	int differ = 0;
	find_port_way(f);
	if (!learn(f))
		return NOT_LEARNT;
	for (only_truths = 0; best.score <= 0 && only_truths < 2; only_truths++)
		find_way(f);
	only_truths = 0;
	if (best.score <= 0)
		return NO_WAY;
	for (i = 0; i < many; i++)
		if (difference_of(f, TRIES + i, &input) && ++differ <= SHOWN && told)
		{
			show = NUMBERS_SHOWN;
			apart_with(f, &input);
			tell_causes(f, &input);
		}
	if (told)
		tell_shape(f);
	return differ && best.ways > 1 ? SEVERAL_WAYS : differ;
}

/* ---- a process for each function: called the wrong way, it may write anywhere ---- */

/* the test itself cannot go on */
static void __attribute__((noreturn)) give_up(char const *what)
{
	perror(what);
	_exit(2);
}

static void __attribute__((noreturn)) test_one(struct function const *f, unsigned many, int told)
{
	const struct rlimit limit = {SECONDS, SECONDS};
	const struct itimerval clock = {{0, 10000}, {0, 10000}};
	if (setrlimit(RLIMIT_CPU, &limit) || setitimer(ITIMER_VIRTUAL, &clock, NULL))
		give_up("the time limits of a comparison");
	const int differ = differences(f, many, told);
	printf("%s\t%d\t%d\n", f->name, best.variety, differ);
	if (fflush(stdout) || ferror(stdout))
		give_up("the results of a comparison");
	_exit(0);
}

/* waits for one of them. A function that ended its process, or wrote over the test, says nothing and is told as untested
   (console_code_test.py); 0 when the test itself could not go on */
static int wait_for_one(void)
{
	int status;
	while (wait(&status) < 0)
		if (errno != EINTR)
			give_up("waiting for a comparison");
	return !WIFEXITED(status) || WEXITSTATUS(status) == 0 || WEXITSTATUS(status) == WRITTEN_OVER;
}

/* 0 when one could not be tested for a reason of the test's own: none begins after that, and the others are waited for */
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

/* the console's program where it was linked to run: its code, its constants, and its variables as they are before its start */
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

/* the port's constants can be written: the console keeps some of them among its variables, and made-up ones go there */
static int open_constants(struct dl_phdr_info *program, size_t size, void *state)
{
	int i;
	(void)size, (void)state;
	for (i = 0; i < program->dlpi_phnum; i++)
	{
		const ElfW(Phdr) *part = &program->dlpi_phdr[i];
		const unsigned start = (program->dlpi_addr + part->p_vaddr) & ~4095u;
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
