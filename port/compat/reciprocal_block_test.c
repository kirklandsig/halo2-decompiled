/* reciprocal_test.py runs these checks on the runtime's replacements for reciprocal instructions in assembly.
   Start at test_routine. It uses the assembly in harness to compare each replacement with an empty call.
   Only the result of the selected instruction or table lookup and the x87 pointers may differ.
   A mark below the stack reveals use of the table path even when both paths give the same answer. */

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
	unsigned int mark;       /* 44: the word at STACK_MARK_OFFSET below the caller */
	unsigned int xmm[8][4];  /* 48 */
	unsigned char unit[112]; /* 176: the float unit as fnsave writes it, 108 bytes */
};

/* Load the general registers, flags and SSE state from in. Set up the
   same x87 stack for every call. If push is set, push in->pushed.
   Call routine and save the resulting processor state in out.
   The caller's x87 state is lost. */
void harness(const struct registers *in, struct registers *out, void (*routine)(void), int push) NAMED(harness);
unsigned int harness_out NAMED(harness_out), harness_routine NAMED(harness_routine), harness_stack NAMED(harness_stack);
unsigned int harness_eax NAMED(harness_eax), harness_control NAMED(harness_control);

/* Only the table path saves registers deep enough to overwrite this word. */
#define UNUSED_STACK 0x5a5a5a5a
#define STACK_MARK_OFFSET -400
#define TEXT_OF(x) #x
#define TEXT(x) TEXT_OF(x)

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
	"\tmovl $" TEXT(UNUSED_STACK) ", " TEXT(STACK_MARK_OFFSET) "(%esp)\n"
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
	"\tmovl " TEXT(STACK_MARK_OFFSET) "(%ecx), %ecx\n"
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

static unsigned int processor_rsqrt(unsigned int word)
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
static unsigned int next(void)
{
	seed = seed * 1664525 + 1013904223;
	return seed ^ seed >> 15;
}

/* Signed zeros, infinities, NaNs, subnormals and normal inputs. */
static const unsigned int special[] =
{
	0x00000000, 0x80000000, 0x7f800000, 0xff800000, 0x7fc00000, 0x7f800001, 0x00000001, 0x807fffff,
	0xbf800000, 0x3f800000, 0x7f7fffff, 0x00800000, 0x7e800000, 0x40800000, 0x3eaaaaab, 0x42c80000
};

/* Compare the x87 control, status and tag words and all eight registers.
   Skip bytes 12 through 27, which include the last instruction's address. */
static int same_unit(const unsigned char *a, const unsigned char *b)
{
	return !memcmp(a, b, 12) && !memcmp(a + 28, b + 28, 80);
}

#define CALLS 20000 /* of each routine, with the table and without */

static const struct routine
{
	const char *name;
	void (*code)(void);
	int destination, lanes; /* XMM register number and number of low lanes written */
	int from_memory;        /* harness pushes the operand on the stack */
	int reciprocal;         /* otherwise take the reciprocal square root */
} routines[] =
{
	{ "the reciprocal root of four reals in a register", port_rsqrtps_xmm0, 0, 4 },
	{ "the reciprocal root of a register's first real", port_rsqrtss_xmm0, 0, 1 },
	{ "the reciprocal root of a real in memory", port_rsqrtss_xmm0_from, 0, 1, .from_memory = 1 },
	{ "the reciprocal of a register's first real, into another register", port_rcpss_xmm1_xmm0, 1, 1, .reciprocal = 1 },
	{ "the reciprocal of a real in memory", port_rcpss_xmm0_from, 0, 1, .from_memory = 1, .reciprocal = 1 }
};
#define ROUTINES ((int)(sizeof(routines) / sizeof(routines[0])))

/* changed counts calls expected to change the destination register.
   table_words counts table calls where lane 0 differs from the CPU result. */
static unsigned long long changed, table_words;

/* what a routine gives for one real */
static unsigned int word_for(const struct routine *routine, int table, unsigned int argument)
{
	if (!table)
		return routine->reciprocal ? processor_reciprocal(argument) : processor_rsqrt(argument);
	return port_reciprocal_bits(routine->reciprocal ? port_reciprocal(port_reciprocal_real(argument)) :
		port_reciprocal_root(port_reciprocal_real(argument)));
}

/* MXCSR controls rounding and the treatment of very small inputs and results. */
enum
{
	mask_sse_exceptions = 0x1f80,
	round_nearest = 0, round_down = 0x2000, round_toward_zero = 0x6000,
	denormals_are_zero = 0x40, flush_to_zero = 0x8000
};

/* EFLAGS bit 1 is always set. Leave interrupts enabled while varying the arithmetic and direction flags. */
enum { fixed_flags = 0x202, arithmetic_flags = 0x8d5, direction_flag = 0x400 };

/* Randomize the registers and put the four inputs in xmm0.
   The first 64 calls cycle through the 16 special inputs four times.
   Each lane starts five entries after the preceding lane.
   Later calls alternate arbitrary bits with positive floats from 1/128 up to but excluding 512.
   For a memory operand, set aside the first input for harness to push and randomize lane 0 instead. */
static void fill(struct registers *in, unsigned int arguments[4], const struct routine *routine, int call)
{
	static const unsigned int controls[] =
	{
		mask_sse_exceptions | round_nearest,
		mask_sse_exceptions | round_nearest | denormals_are_zero | flush_to_zero,
		mask_sse_exceptions | round_down,
		mask_sse_exceptions | round_toward_zero
	};
	for (unsigned int i = 0; i < sizeof(*in) / 4; i++)
		((unsigned int *)in)[i] = next();
	in->flags = fixed_flags | (next() & arithmetic_flags) | (call % 7 == 3 ? direction_flag : 0);
	in->control = controls[call % (sizeof(controls) / sizeof(controls[0]))];
	for (int lane = 0; lane < 4; lane++)
	{
		arguments[lane] = call < 64 ? special[(call + lane * 5) & 15] :
			call & 1 ? 0x3c000000 + next() % 0x08000000 : next();
		in->xmm[0][lane] = arguments[lane];
	}
	if (routine->from_memory)
	{
		in->pushed = arguments[0];
		in->xmm[0][0] = next();
	}
}

/* Compare the general registers, stack pointer, flags, SSE control word
   and x87 state with the empty call. test_routine checks xmm and the mark. */
static int leaves_the_rest(const struct registers *in, const struct registers *none, const struct registers *real)
{
	return none->mark == UNUSED_STACK && none->flags == in->flags && none->control == in->control &&
		!memcmp(none->general, real->general, sizeof(real->general)) && none->stack == real->stack &&
		none->flags == real->flags && none->control == real->control && same_unit(none->unit, real->unit);
}

/* Return true if every call gives the expected result, preserves the
   rest of the processor state except the x87 pointers and takes the
   selected path. Only the table path must overwrite the stack mark. */
static int test_routine(const struct routine *routine, int table)
{
	static struct registers in, none, real;
	int wrong = 0, wrong_result = 0, below = 0, good;
	for (int call = 0; call < CALLS; call++)
	{
		unsigned int arguments[4], expected[8][4];

		fill(&in, arguments, routine, call);
		port_reciprocal_by_table = 0;
		harness(&in, &none, routine->from_memory ? nothing_from : nothing, routine->from_memory);
		port_reciprocal_by_table = table;
		harness(&in, &real, routine->code, routine->from_memory);
		port_reciprocal_by_table = 0;

		memcpy(expected, none.xmm, sizeof(expected));
		for (int lane = 0; lane < routine->lanes; lane++)
			expected[routine->destination][lane] = word_for(routine, table, arguments[lane]);
		changed += memcmp(expected, none.xmm, sizeof(expected)) != 0;
		table_words += table && word_for(routine, 1, arguments[0]) != word_for(routine, 0, arguments[0]);
		wrong_result += memcmp(expected, real.xmm, sizeof(expected)) != 0;
		wrong += !leaves_the_rest(&in, &none, &real);
		below += real.mark != UNUSED_STACK;
	}
	good = !wrong && !wrong_result && below == table * CALLS;
	printf("%s: %s, %s: of %d calls %d give another result, %d leave another register, flag or stack, and %d went through the table\n",
		good ? "ok" : "FAIL", routine->name,
		table ? "the table's word" : "the processor's instruction",
		CALLS, wrong_result, wrong, below);
	return good;
}

int main(void)
{
	const int total_calls = 2 * ROUTINES * CALLS;
	int failed = 0;
	for (int table = 0; table < 2; table++)
		for (int which = 0; which < ROUTINES; which++)
			failed += !test_routine(&routines[which], table);
	printf("%llu of %d calls changed the result's register; in %llu the table's word is not this processor's\n", changed,
		total_calls, table_words);
	if (changed < 9ull * total_calls / 10)
	{
		printf("FAIL: the calls did not change their results\n");
		failed++;
	}
	return failed != 0;
}
