/* port/compat/console_code_test.c: calls functions of the console's program and the port's of the same name on the same
   made-up input and counts the results that differ. console_code_test.py writes the table of functions (console_code.h),
   links this file with the port's objects and runs it.

   The console's linker hands a function its arguments in whatever registers suit its callers, so the program tries every
   way and keeps the one that gives the port's results nearly always. */

#define _GNU_SOURCE
#include <fcntl.h>
#include <math.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

enum { ARGUMENTS = 8, NUMBERS = 64, TRIES = 1500, FIRST_TRIES = 50, AT_ONCE = 6, SECONDS = 10 };
enum { EAX, ECX, EDX, EBX, ESI, EDI, REGISTERS };

/* P a pointer, f a float, b a bool or a byte, s a short, i another whole number; and what comes back: one of them, or v for
   nothing */
struct function
{
	char const *name;
	void *port;
	unsigned console;
	char const *arguments; /* in the order of the source */
	char result;
	char convention; /* the port's: I fastcall, G stdcall, A cdecl */
	int on_stack;    /* how many the console's function takes off the stack */
};
struct part { unsigned address, offset, size; };
#include "console_code.h"

struct call
{
	void *at;
	unsigned registers[REGISTERS];
	float vectors[4];
	int count;
	unsigned stack[ARGUMENTS];
	unsigned whole; /* what came back in eax, in xmm0 and on the float unit */
	float vector;
	double unit;
};

/* ---- one call ---- */

void __attribute__((naked, cdecl)) make_call(struct call *call)
{
	__asm__("push %ebp\n mov %esp, %ebp\n push %ebx\n push %esi\n push %edi\n"
		"mov 8(%ebp), %eax\n mov 44(%eax), %ecx\n"
		"1: test %ecx, %ecx\n jz 2f\n pushl 44(%eax,%ecx,4)\n dec %ecx\n jmp 1b\n"
		"2: pushl (%eax)\n"
		"movss 28(%eax), %xmm0\n movss 32(%eax), %xmm1\n movss 36(%eax), %xmm2\n movss 40(%eax), %xmm3\n"
		"mov 8(%eax), %ecx\n mov 12(%eax), %edx\n mov 16(%eax), %ebx\n mov 20(%eax), %esi\n mov 24(%eax), %edi\n mov 4(%eax), %eax\n"
		"push %ebp\n mov 4(%esp), %ebp\n mov %ebp, called\n pop %ebp\n add $4, %esp\n call *called\n"
		"mov 8(%ebp), %ecx\n mov %eax, 80(%ecx)\n movss %xmm0, 84(%ecx)\n fstpl 88(%ecx)\n fninit\n fldcw control\n"
		"lea -12(%ebp), %esp\n pop %edi\n pop %esi\n pop %ebx\n pop %ebp\n ret\n"
		".bss\n .p2align 2\n called: .long 0\n .text\n .data\n .globl control\n control: .word 0x27f\n .text\n");
}

static sigjmp_buf out_of_the_call;
static volatile unsigned call_number, call_runs;
static void faulted(int number) { siglongjmp(out_of_the_call, number); }

/* every twentieth of a second of the process's own time: a call that still runs since the last look goes round for ever */
static void looked_at_the_clock(int number)
{
	static unsigned seen;
	if (call_runs && seen == call_number)
		siglongjmp(out_of_the_call, number);
	seen = call_number;
}

static int calls(struct call *call)
{
	int good = 1;
	call_number++;
	call_runs = 1;
	if (!sigsetjmp(out_of_the_call, 1))
		make_call(call);
	else
	{
		__asm__("fninit\n fldcw control");
		good = 0;
	}
	call_runs = 0;
	return good;
}

/* ---- the made-up input, and what a call makes of it ---- */

static unsigned long long state;
static unsigned next(void)
{
	state ^= state << 13;
	state ^= state >> 7;
	state ^= state << 17;
	return (unsigned)(state >> 16);
}

struct trial
{
	float memory[ARGUMENTS][NUMBERS];
	unsigned words[ARGUMENTS]; /* the arguments themselves */
};
static struct trial given;
/* what a call works on; a count that is made up too large leads into the zeros behind it */
static struct { struct trial trial; unsigned zeros[1 << 17]; } left;

/* Numbers of a length near one, or as they are in a level; three in a row are a direction every other time. */
static void make_input(struct function const *f, struct trial *t)
{
	const float scale = next() & 1 ? 1.0f : 8.0f;
	const int directions = next() & 1;
	int i, j;
	for (i = 0; f->arguments[i]; i++)
	{
		const char kind = f->arguments[i];
		float one = (float)(next() & 0xffffff) / 16777216.0f;
		for (j = 0; j < NUMBERS; j++)
			t->memory[i][j] = scale * ((float)(next() & 0xffffff) / 8388608.0f - 1.0f);
		for (j = 0; directions && j + 2 < NUMBERS; j += 3)
		{
			float *v = &t->memory[i][j], length = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
			v[0] /= length, v[1] /= length, v[2] /= length;
		}
		if (kind == 'f')
			memcpy(&t->words[i], &one, 4);
		else
			t->words[i] = kind == 'b' ? next() & 1 : next() % 6;
	}
}

/* Calls either side with this input. where has a place for each argument: 'S' the stack, 'X' and up a vector register, or one
   of the registers above. What the function left is in left, its result in *result. 0 when it faulted. */
static int run(struct function const *f, struct call *call, unsigned char const *where, int from_unit, struct trial const *input,
	unsigned *result)
{
	int i, on_stack = 0;
	float number;
	left.trial = *input;
	for (i = 0; i < REGISTERS; i++)
		call->registers[i] = (unsigned)left.trial.memory[ARGUMENTS - 1]; /* a register nobody set points to something */
	for (i = 0; f->arguments[i]; i++)
	{
		const unsigned word = f->arguments[i] == 'P' ? (unsigned)left.trial.memory[i] : left.trial.words[i];
		if (where[i] == 'S')
			call->stack[on_stack++] = word;
		else if (where[i] >= 'X')
			memcpy(&call->vectors[where[i] - 'X'], &word, 4);
		else
			call->registers[where[i]] = word;
	}
	call->count = on_stack;
	if (!calls(call))
		return 0;
	number = from_unit ? (float)call->unit : call->vector;
	switch (f->result)
	{
	case 'f': memcpy(result, &number, 4); break;
	case 'b': *result = call->whole & 0xff; break;
	case 's': *result = call->whole & 0xffff; break;
	case 'i': *result = call->whole; break;
	default: *result = 0; /* nothing, or a pointer, which says no more than what it points to */
	}
	return 1;
}

/* ---- the port's side and the console's ---- */

/* where the port's function has its arguments: by its convention, the first two that are no floats in ecx and edx */
static void port_places(struct function const *f, unsigned char *where)
{
	int i, registers = 0;
	for (i = 0; f->arguments[i]; i++)
		where[i] = f->convention != 'I' || f->arguments[i] == 'f' || registers == 2 ? 'S' : registers++ ? EDX : ECX;
}

static int same_word(unsigned a, unsigned b)
{
	const int neither = (a & 0x7fffffff) > 0x7f800000 && (b & 0x7fffffff) > 0x7f800000;
	return a == b || neither;
}

/* whether a word is a float of a size that the input can lead to; else it is a whole number, a bool or a pointer */
static int is_number(unsigned a)
{
	const unsigned size = a >> 23 & 0xff;
	return !(a << 1) || (size > 60 && size < 190);
}

static int near_word(unsigned a, unsigned b)
{
	float x, y;
	memcpy(&x, &a, 4), memcpy(&y, &b, 4);
	return same_word(a, b) || (is_number(a) && is_number(b) && fabsf(x - y) <= 1e-3f * (fabsf(x) + fabsf(y)) + 1e-4f);
}

static int show; /* so many differences are still to be told */

/* one input on both sides: 0 the same, 1 nearly the same, 2 otherwise */
static int compare(struct function const *f, unsigned char const *port, unsigned char const *console, int from_unit,
	struct trial const *input, unsigned *kinds)
{
	static struct call call;
	static struct trial ours;
	unsigned a, b, i, worst = 0;
	call.at = f->port;
	if (!run(f, &call, port, 1, input, &a))
		return 2;
	ours = left.trial;
	call.at = (void *)f->console;
	if (!run(f, &call, console, from_unit, input, &b))
		return 2;
	*kinds = a;
	for (i = 0; i <= sizeof(ours.memory) / 4; i++)
	{
		const unsigned x = i ? ((unsigned *)ours.memory)[i - 1] : a, y = i ? ((unsigned *)left.trial.memory)[i - 1] : b;
		if (i)
			*kinds = *kinds * 31 + (x != ((unsigned *)input->memory)[i - 1] ? x : 0);
		if (same_word(x, y))
			continue;
		worst = worst == 2 || !near_word(x, y) ? 2 : 1;
		if (show > 0 && show--)
		{
			if (i)
				printf("# argument %u, word %u: ", (i - 1) / NUMBERS + 1, (i - 1) % NUMBERS);
			else
				printf("# result: ");
			printf("the console %08x (%.9g), the port %08x (%.9g)\n", y, *(float const *)&y, x, *(float const *)&x);
		}
	}
	return (int)worst;
}

/* ---- how the console's function takes its arguments ---- */

static struct trial tests[TRIES];
static unsigned char best[ARGUMENTS + 1];
static int best_unit, best_score, best_variety, best_far, best_ways; /* (so many ways are as good) */

/* A way is given up at its fourth result that is not even near. Two arguments that changed places can give the right
   answer most of the time, a miss for a miss: so the best way is the one with the most equal results of all. */
static void score(struct function const *f, unsigned char const *port, unsigned char const *console)
{
	int from_unit, i;
	for (from_unit = 0; from_unit <= (f->result == 'f'); from_unit++)
	{
		int equal = 0, far = 0, variety = 0;
		unsigned last = 0, kinds = 0;
		for (i = 0; i < TRIES && far < 4 + i / FIRST_TRIES; i++)
		{
			const int apart = compare(f, port, console, from_unit, &tests[i], &kinds);
			equal += apart == 0;
			far += apart == 2;
			variety += i && kinds != last;
			last = kinds;
		}
		if (i == TRIES && equal * 2 - far == best_score)
			best_ways++;
		if (i == TRIES && equal * 2 - far > best_score)
		{
			best_ways = 1;
			best_score = equal * 2 - far, best_unit = from_unit, best_variety = variety, best_far = far;
			memcpy(best, console, ARGUMENTS);
		}
	}
}

/* tries every way to hand over the arguments from number i on; taken has a bit for each register and vector that is used up */
static void try_ways(struct function const *f, unsigned char const *port, unsigned char *console, int i, unsigned taken, int on_stack)
{
	const char kind = f->arguments[i];
	int r;
	if (best_score == 2 * TRIES && best_ways > 1)
		return;
	if (!kind)
	{
		if (on_stack == f->on_stack || f->convention == 'A')
			score(f, port, console);
		return;
	}
	if (on_stack < f->on_stack || f->convention == 'A')
	{
		console[i] = 'S';
		try_ways(f, port, console, i + 1, taken, on_stack + 1);
	}
	for (r = 0; r < (kind == 'f' ? 4 : REGISTERS); r++)
		if (!(taken >> (kind == 'f' ? 8 + r : r) & 1))
		{
			console[i] = kind == 'f' ? 'X' + r : r;
			try_ways(f, port, console, i + 1, taken | 1u << (kind == 'f' ? 8 + r : r), on_stack);
		}
}

/* prints a function's name, how many different results it gave, and how many are not the console's: -1 with no way to call it,
   -2 with several. told: ahead of that how the console takes the arguments, and the first differences */
static void test(struct function const *f, unsigned many, int told)
{
	unsigned char port[ARGUMENTS + 1] = {0}, console[ARGUMENTS + 1] = {0};
	unsigned kinds, i;
	int differ = 0;
	state = 88172645463325252ull;
	for (i = 0; i < TRIES; i++)
		make_input(f, &tests[i]);
	port_places(f, port);
	try_ways(f, port, console, 0, 0, 0);
	if (told)
	{
		static char const *const places[] = {"eax", "ecx", "edx", "ebx", "esi", "edi"};
		printf("# %s: ", f->name);
		for (i = 0; f->arguments[i]; i++)
			if (best[i] >= 'X')
				printf("xmm%d ", best[i] - 'X');
			else
				printf("%s ", best[i] == 'S' ? "stack" : places[best[i]]);
		printf("(%d of %d tries far off)%s\n", best_far, TRIES, best_unit ? ", back on the float unit" : "");
		show = 12;
	}
	for (i = 0; best_score > 0 && i < many; i++)
	{
		make_input(f, &given);
		differ += compare(f, port, best, best_unit, &given, &kinds) != 0;
	}
	if (differ && best_ways > 1)
		differ = -2;
	printf("%s\t%d\t%d\n", f->name, best_variety, best_score > 0 ? differ : -1);
	fflush(stdout);
}

int main(int count, char **words)
{
	static char room[65536];
	stack_t own = {room, 0, sizeof(room)};
	const struct rlimit limit = {SECONDS, SECONDS};
	const struct itimerval clock = {{0, 50000}, {0, 50000}};
	struct sigaction act = {0};
	const int file = open(words[1], O_RDONLY), many = atoi(words[2]);
	unsigned i;
	/* the console's program where it was linked to run: its code, its constants, and its variables as they are before its start */
	void *place = mmap((void *)CONSOLE_BASE, CONSOLE_SIZE, PROT_READ | PROT_WRITE | PROT_EXEC,
		MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
	if (count < 3 || file < 0 || place != (void *)CONSOLE_BASE)
		return perror("the console's program"), 2;
	for (i = 0; i < sizeof(parts) / sizeof(parts[0]); i++)
		if (pread(file, (void *)parts[i].address, parts[i].size, parts[i].offset) != (ssize_t)parts[i].size)
			return perror("the console's program"), 2;
	act.sa_handler = faulted;
	act.sa_flags = SA_ONSTACK | SA_NODEFER;
	sigaltstack(&own, NULL);
	sigaction(SIGSEGV, &act, NULL), sigaction(SIGFPE, &act, NULL), sigaction(SIGILL, &act, NULL), sigaction(SIGBUS, &act, NULL);
	act.sa_handler = looked_at_the_clock;
	sigaction(SIGVTALRM, &act, NULL);
	/* a process for each function: called the wrong way, it may write anywhere */
	for (i = 0; i < sizeof(functions) / sizeof(functions[0]); i++)
	{
		if (i >= AT_ONCE)
			wait(NULL);
		if (!fork())
		{
			setrlimit(RLIMIT_CPU, &limit);
			setitimer(ITIMER_VIRTUAL, &clock, NULL);
			test(&functions[i], (unsigned)many, count > 3);
			_exit(0);
		}
	}
	while (wait(NULL) > 0)
		;
	return 0;
}
