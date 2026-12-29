/* Exercise input generation and scoring on the host. console_code_helpers_test.py
   builds this without the x86 call instructions. The stand-in returns a known word. */

#define _GNU_SOURCE
#include <assert.h>
#include <math.h>
#include <setjmp.h>
#include <signal.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define __asm__(...) __asm__("")
#include "call.h"
#undef __asm__

/* The non-PIE build keeps this static word within reach of the runner's 32-bit pointers. */
static unsigned global_word;
static int misses, fail_mapping, fail_call;

/* Simulate a call and return 1 on success or 0 on the requested failure.
   On success, store the first stack argument or zero in call->whole.
   The first misses calls to the console (nonzero address) answer one instead. */
static int answer(struct call *call)
{
	if (fail_call && !--fail_call)
		return 0;
	call->whole = call->count ? call->stack[0] : 0;
	if (call->at && misses > 0)
	{
		misses--;
		call->whole = 1;
	}
	return 1;
}

#define mmap(...) (fail_mapping ? MAP_FAILED : mmap(__VA_ARGS__))
#define calls answer
#include "input.h"
#undef calls
#undef mmap
#include "learn.h"
#include "ways.h"

/* Check result_of for every result type code, including truncation.
   The last argument selects xmm0 (0) or the x87 stack (1) for floats. Other results ignore it. */
static void check_results(void)
{
	struct call call = {.whole = 0xabcdef12, .vector = -1.0f, .unit = 0.5};
	struct function f = {.result = 'f'};
	assert(result_of(&f, &call, 0) == 0xbf800000);
	assert(result_of(&f, &call, 1) == 0x3f000000);
	f.result = 'b';
	assert(result_of(&f, &call, 0) == 0x12);
	f.result = 's';
	assert(result_of(&f, &call, 0) == 0xef12);
	f.result = 'i';
	assert(result_of(&f, &call, 0) == call.whole);
	f.result = 'P';
	assert(!result_of(&f, &call, 0));
	f.result = 'v';
	assert(!result_of(&f, &call, 0));
}

/* Check where the port passes arguments for fastcall (I), thiscall (E)
   and stdcall (G). Float arguments leave the integer registers available
   to the next argument. */
static void check_port_way(void)
{
	static const unsigned char fastcall[] = {STACK_ARGUMENT, ECX, EDX, STACK_ARGUMENT, STACK_ARGUMENT};
	static const unsigned char thiscall[] = {ECX, STACK_ARGUMENT, STACK_ARGUMENT};
	static const unsigned char stdcall[] = {STACK_ARGUMENT, STACK_ARGUMENT, STACK_ARGUMENT};
	struct function f = {.arguments = "fPifi", .convention = 'I'};
	find_port_way(&f);
	assert(!memcmp(port_way.where, fastcall, sizeof(fastcall)));
	f.convention = 'E';
	f.arguments = "Pfi";
	find_port_way(&f);
	assert(!memcmp(port_way.where, thiscall, sizeof(thiscall)));
	f.convention = 'G';
	find_port_way(&f);
	assert(!memcmp(port_way.where, stdcall, sizeof(stdcall)));
}

/* A global follows both pointer blocks even with scalar arguments between them.
   check_inputs in console_code_helpers_test.py compares the printed words with the ones noted there. */
static void check_blocks(void)
{
	enum { PORT_SIDE = 0 };
	enum { INTO_PROGRAM = 0, BACK_TO_TRIAL = 1 };
	struct global global = {.port = (unsigned)&global_word, .size = sizeof(global_word)};
	struct function f = {.arguments = "PfibP", .globals = &global, .global_count = 1};
	struct trial t;
	assert(learn(&f) && shape.blocks == 3);
	for (unsigned i = 0; i < 2; i++)
	{
		make_input(&f, i, &t);
		assert(t.arguments[0] == (unsigned)block_at(0) && t.arguments[4] == (unsigned)block_at(1));
		printf("%08x %08x %08x\n", t.arguments[1], t.words[0], t.words[3 * WORDS_PER_BLOCK - 1]);
	}
	block_at(2)[0] = 42;
	copy_globals(&f, PORT_SIDE, INTO_PROGRAM);
	assert(global_word == 42);
	global_word++;
	copy_globals(&f, PORT_SIDE, BACK_TO_TRIAL);
	assert(block_at(2)[0] == 43);
}

/* The next trial starts just after the argument slots and the blocks in use. */
static void check_trial_spacing(void)
{
	static struct trial tests[2];
	assert(trial_at(tests, 0) == tests);
	shape.blocks = 0;
	assert((void *)trial_at(tests, 1) == tests[0].words);
	shape.blocks = 1;
	assert((void *)trial_at(tests, 1) == &tests[0].words[WORDS_PER_BLOCK]);
	shape.blocks = BLOCKS;
	assert(trial_at(tests, 1) == &tests[1]);
}

/* One large difference costs three points compared with a perfect score.
   A worse or equal candidate can become the runner-up. A better one makes the old best the runner-up. */
static void check_scores(void)
{
	struct function f = {.arguments = "", .result = 'i', .console = 1};
	struct way way = {0};
	assert(learn(&f) && !shape.blocks);
	struct trial *tests = calloc(1, TRIES * trial_size() + sizeof(struct trial));
	assert(tests);
	misses = 1;
	score(&f, tests, &way);
	assert(best.score == 2 * TRIES - 3 && best.next == 0);
	misses = 2;
	score(&f, tests, &way);
	assert(best.score == 2 * TRIES - 3 && best.next == 2 * TRIES - 6);
	misses = 1;
	score(&f, tests, &way);
	assert(best.score == 2 * TRIES - 3 && best.next == best.score);
	score(&f, tests, &way);
	assert(best.score == 2 * TRIES && best.next == 2 * TRIES - 3);
	/* Fail the first port call, then the first console call. Both runs have 19 changes. */
	f.arguments = "i";
	f.convention = 'A';
	find_port_way(&f);
	way.where[0] = STACK_ARGUMENT;
	for (int i = 1; i < TRIES; i++)
		trial_at(tests, i)->arguments[0] = i < 20 ? i : 20;
	for (int first = 1; first <= 2; first++)
	{
		best.score = 0;
		fail_call = first;
		score(&f, tests, &way);
		assert(best.variety == 19);
	}
	free(tests);
}

int main(void)
{
	fail_mapping = 1;
	assert(!make_room());
	fail_mapping = 0;
	assert(make_room());
	check_results();
	check_port_way();
	check_blocks();
	check_trial_spacing();
	check_scores();
	return 0;
}
