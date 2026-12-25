/* port/compat/reciprocal_block_test.c: the five routines of msvc_runtime.c
   that stand where the game's assembly blocks had the processor's approximate
   reciprocal (the names in compat/msvc.h). reciprocal_test.py builds it,
   links it with the runtime and runs it.

   A routine is called in an instruction's place, so it must be the
   instruction to everything around it. Each call is made twice from one
   state of the whole processor: once to a routine that does nothing, once to
   the port's. The two states afterwards must be the same in every register,
   the flags, the stack's place, the float unit and the control word, but for
   the result: the processor's own word without the setting, the table's word
   (compat/reciprocal.h) with it, and in the scalar forms the result
   register's three other elements kept.

   On a processor of the maker the tables were measured on, the two words are
   the same, and the results cannot say which way a call went. A mark in the
   unused stack below the caller says it: the instruction leaves it, and the
   way through the table saves the processor's state over it. */

#include <stdio.h>
#include <string.h>
#include "reciprocal.h"

extern int port_reciprocal_by_table;
void port_rsqrtps_xmm0(void);
void port_rsqrtss_xmm0(void);
void port_rsqrtss_xmm0_from(void);
void port_rcpss_xmm1_xmm0(void);
void port_rcpss_xmm0_from(void);

/* the names of this file's own assembly, the same in every object format
   (a Windows object would put an underscore before a C name) */
#define NAMED(name) __asm__(#name)
void nothing(void) NAMED(nothing);
void nothing_from(void) NAMED(nothing_from);

struct registers
{
	unsigned int general[7]; /* 0: eax ecx edx ebx esi edi ebp */
	unsigned int stack;      /* 28 */
	unsigned int flags;      /* 32 */
	unsigned int control;    /* 36: the control word of the vector unit */
	unsigned int pushed;     /* 40: the argument of a FROM routine */
	unsigned int mark;       /* 44: out, a word of the unused stack 400 bytes below the caller */
	unsigned int xmm[8][4];  /* 48 */
	unsigned char unit[112]; /* 176: the float unit as fnsave writes it, 108 bytes */
};

/* loads every register from IN, calls ROUTINE (with IN's argument pushed when
   PUSH is set), and writes every register to OUT */
void harness(const struct registers *in, struct registers *out, void (*routine)(void), int push) NAMED(harness);
unsigned int harness_out NAMED(harness_out), harness_routine NAMED(harness_routine), harness_stack NAMED(harness_stack);
unsigned int harness_eax NAMED(harness_eax), harness_control NAMED(harness_control);

__asm__(
	".text\n"
	"nothing:\n"
	"\tret\n"
	"nothing_from:\n"
	"\tret $4\n"
	".globl harness\n"
	"harness:\n"
	"\tpushl %ebp\n"
	"\tpushl %ebx\n"
	"\tpushl %esi\n"
	"\tpushl %edi\n"
	"\tmovl 20(%esp), %eax\n"
	"\tmovl 24(%esp), %ecx\n"
	"\tmovl %ecx, harness_out\n"
	"\tmovl 28(%esp), %ecx\n"
	"\tmovl %ecx, harness_routine\n"
	"\tmovl %esp, harness_stack\n"
	"\tstmxcsr harness_control\n"
	"\tfninit\n"
	"\tfldpi\n"
	"\tfldl2e\n"
	"\tfld1\n"
	"\tldmxcsr 36(%eax)\n"
	"\tmovups 48(%eax), %xmm0\n"
	"\tmovups 64(%eax), %xmm1\n"
	"\tmovups 80(%eax), %xmm2\n"
	"\tmovups 96(%eax), %xmm3\n"
	"\tmovups 112(%eax), %xmm4\n"
	"\tmovups 128(%eax), %xmm5\n"
	"\tmovups 144(%eax), %xmm6\n"
	"\tmovups 160(%eax), %xmm7\n"
	"\tmovl $0x5a5a5a5a, -400(%esp)\n"
	"\tcmpl $0, 32(%esp)\n"
	"\tje 1f\n"
	"\tpushl 40(%eax)\n"
	"1:\tpushl 32(%eax)\n"
	"\tpopfl\n"
	"\tmovl 4(%eax), %ecx\n"
	"\tmovl 8(%eax), %edx\n"
	"\tmovl 12(%eax), %ebx\n"
	"\tmovl 16(%eax), %esi\n"
	"\tmovl 20(%eax), %edi\n"
	"\tmovl 24(%eax), %ebp\n"
	"\tmovl 0(%eax), %eax\n"
	"\tcall *harness_routine\n"
	"\tmovl %eax, harness_eax\n"
	"\tmovl harness_out, %eax\n"
	"\tmovl %ecx, 4(%eax)\n"
	"\tmovl %edx, 8(%eax)\n"
	"\tmovl %ebx, 12(%eax)\n"
	"\tmovl %esi, 16(%eax)\n"
	"\tmovl %edi, 20(%eax)\n"
	"\tmovl %ebp, 24(%eax)\n"
	"\tmovl %esp, 28(%eax)\n"
	"\tmovl harness_eax, %ecx\n"
	"\tmovl %ecx, 0(%eax)\n"
	"\tmovl harness_stack, %ecx\n"
	"\tmovl -400(%ecx), %ecx\n"
	"\tmovl %ecx, 44(%eax)\n"
	"\tpushfl\n"
	"\tpopl %ecx\n"
	"\tmovl %ecx, 32(%eax)\n"
	"\tcld\n"
	"\tstmxcsr 36(%eax)\n"
	"\tmovups %xmm0, 48(%eax)\n"
	"\tmovups %xmm1, 64(%eax)\n"
	"\tmovups %xmm2, 80(%eax)\n"
	"\tmovups %xmm3, 96(%eax)\n"
	"\tmovups %xmm4, 112(%eax)\n"
	"\tmovups %xmm5, 128(%eax)\n"
	"\tmovups %xmm6, 144(%eax)\n"
	"\tmovups %xmm7, 160(%eax)\n"
	"\tfnsave 176(%eax)\n"
	"\tldmxcsr harness_control\n"
	"\tmovl harness_stack, %esp\n"
	"\tpopl %edi\n"
	"\tpopl %esi\n"
	"\tpopl %ebx\n"
	"\tpopl %ebp\n"
	"\tret\n");

static unsigned int processor_root(unsigned int word)
{
	float x = port_reciprocal_real(word), r;

	__asm__("rsqrtss %1, %0" : "=x"(r) : "m"(x));
	return port_reciprocal_bits(r);
}

static unsigned int processor_reciprocal(unsigned int word)
{
	float x = port_reciprocal_real(word), r;

	__asm__("rcpss %1, %0" : "=x"(r) : "m"(x));
	return port_reciprocal_bits(r);
}

static unsigned int seed = 0x2f6e2b1;
static unsigned int next(void) { seed = seed * 1664525 + 1013904223; return seed ^ seed >> 15; }

/* nought, the infinite, the tiny, what is not a number, and ordinary reals */
static const unsigned int special[] =
{
	0x00000000, 0x80000000, 0x7f800000, 0xff800000, 0x7fc00000, 0x7f800001, 0x00000001, 0x807fffff,
	0xbf800000, 0x3f800000, 0x7f7fffff, 0x00800000, 0x7e800000, 0x40800000, 0x3eaaaaab, 0x42c80000
};

/* the float unit's control, status and tag words and its eight registers;
   between them lies the place of its last instruction, which is no state */
static int same_unit(const unsigned char *a, const unsigned char *b)
{
	return !memcmp(a, b, 12) && !memcmp(a + 28, b + 28, 80);
}

#define CALLS 20000 /* of each routine, with the table and without */
#define UNUSED_STACK 0x5a5a5a5a /* what the harness writes below the caller's stack */

static const struct routine { const char *name; void (*code)(void); int from, reciprocal; } routines[] =
{
	{ "the root of four reals in a register", port_rsqrtps_xmm0, 0, 0 },
	{ "the root of a register's first real", port_rsqrtss_xmm0, 0, 0 },
	{ "the root of a real in memory", port_rsqrtss_xmm0_from, 1, 0 },
	{ "the reciprocal of a register's first real, into another register", port_rcpss_xmm1_xmm0, 0, 1 },
	{ "the reciprocal of a real in memory", port_rcpss_xmm0_from, 1, 1 }
};
#define ROUTINES ((int)(sizeof(routines) / sizeof(routines[0])))

/* over all calls: those that changed the result's register, and those whose
   word from the table is not this processor's */
static unsigned long long changed, table_words;

/* what a routine gives for one real */
static unsigned int word_for(const struct routine *routine, int table, unsigned int argument)
{
	if (!table)
		return routine->reciprocal ? processor_reciprocal(argument) : processor_root(argument);
	return port_reciprocal_bits(routine->reciprocal ? port_reciprocal(port_reciprocal_real(argument)) :
		port_reciprocal_root(port_reciprocal_real(argument)));
}

/* chance registers for one call, with its four reals in the first vector
   register, or the first of them in memory */
static void fill(struct registers *in, unsigned int arguments[4], const struct routine *routine, int call)
{
	static const unsigned int controls[4] = { 0x1f80, 0x9fc0, 0x3f80, 0x7f80 };
	for (unsigned int i = 0; i < sizeof(*in) / 4; i++)
		((unsigned int *)in)[i] = next();
	in->flags = 0x202 | (next() & 0x8d5) | (call % 7 == 3 ? 0x400 : 0);
	in->control = controls[call & 3];
	for (int lane = 0; lane < 4; lane++)
	{
		arguments[lane] = call < 64 ? special[(call + lane * 5) & 15] : call & 1 ? 0x3c000000 + next() % 0x08000000 : next();
		in->xmm[0][lane] = arguments[lane];
	}
	if (routine->from)
		in->pushed = arguments[0], in->xmm[0][0] = next();
}

/* whether a call left every register, flag and the stack as a call of an
   empty routine does */
static int leaves_the_rest(const struct registers *in, const struct registers *none, const struct registers *real)
{
	return none->mark == UNUSED_STACK && none->flags == in->flags && none->control == in->control &&
		!memcmp(none->general, real->general, sizeof(real->general)) && none->stack == real->stack &&
		none->flags == real->flags && none->control == real->control && same_unit(none->unit, real->unit);
}

/* whether all calls of one routine give the right words and nothing else */
static int test_routine(const struct routine *routine, int table)
{
	static struct registers in, none, real;
	int wrong = 0, wrong_result = 0, below = 0, good;
	for (int call = 0; call < CALLS; call++)
	{
		unsigned int arguments[4], expected[8][4];

		fill(&in, arguments, routine, call);
		port_reciprocal_by_table = 0;
		harness(&in, &none, routine->from ? nothing_from : nothing, routine->from);
		port_reciprocal_by_table = table;
		harness(&in, &real, routine->code, routine->from);
		port_reciprocal_by_table = 0;

		memcpy(expected, none.xmm, sizeof(expected));
		for (int lane = 0; lane < (routine->code == port_rsqrtps_xmm0 ? 4 : 1); lane++)
			expected[routine->code == port_rcpss_xmm1_xmm0][lane] = word_for(routine, table, arguments[lane]);
		changed += memcmp(expected, none.xmm, sizeof(expected)) != 0;
		table_words += table && word_for(routine, 1, arguments[0]) != word_for(routine, 0, arguments[0]);
		wrong_result += memcmp(expected, real.xmm, sizeof(expected)) != 0;
		wrong += !leaves_the_rest(&in, &none, &real);
		below += real.mark != UNUSED_STACK; /* only the way through the table uses stack */
	}
	good = !wrong && !wrong_result && below == table * CALLS;
	printf("%s: %s, %s: of %d calls %d give another result, %d leave another register, flag or stack, and %d went through the table\n",
		good ? "ok" : "FAIL", routine->name, table ? "the table's word" : "the processor's instruction", CALLS, wrong_result, wrong, below);
	return good;
}

int main(void)
{
	int failed = 0;
	for (int table = 0; table < 2; table++)
		for (int which = 0; which < ROUTINES; which++)
			failed += !test_routine(&routines[which], table);
	printf("%llu of %d calls changed the result's register; in %llu the table's word is not this processor's\n", changed,
		2 * ROUTINES * CALLS, table_words);
	if (changed < 9ull * CALLS)
	{
		printf("FAIL: the calls did not change their results\n");
		failed++;
	}
	return failed != 0;
}
