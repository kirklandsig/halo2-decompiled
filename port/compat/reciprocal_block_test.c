/* Tests the five routines that stand for reciprocal instructions in the game's assembly blocks
   (runtime/reciprocal_blocks.h). reciprocal_test.py builds and runs this.
   Start at test_routine. It calls each routine and an empty one from the assembly in harness, with the same state of the
   processor. After the calls, only the result and the x87 unit's pointers may differ. The result has to be the
   processor's or the table's, as port_reciprocal_by_table says. A mark below the stack shows whether a routine went
   through the table, also where both give the same. */

#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "reciprocal.h"

extern int port_reciprocal_by_table;
void port_rsqrtps_xmm0(void);
void port_rsqrtss_xmm0(void);
void port_rsqrtss_xmm0_from(void);
void port_rcpss_xmm1_xmm0(void);
void port_rcpss_xmm0_from(void);

/* The names of this file's own assembly are the same in every object format.
   (A Windows object would put an underscore before a C name.) */
#define NAMED(name) __asm__(#name)

/* The empty routines: one without an argument, and one that takes its argument off the stack, as the routines whose
   names end in _from do */
void nothing(void) NAMED(nothing);
void nothing_from(void) NAMED(nothing_from);

/* The state of the processor before and after a call */
struct registers
{
	unsigned int general[7]; /* eax ecx edx ebx esi edi ebp */
	unsigned int stack;
	unsigned int flags;
	unsigned int control;    /* the control word of the vector unit */
	unsigned int pushed;     /* the argument of a routine whose name ends in _from */
	unsigned int mark;       /* the word at STACK_MARK_OFFSET below the caller */
	unsigned int xmm[8][4];
	unsigned char unit[112]; /* the float unit as fnsave writes it, in 108 bytes */
};

/* Where the assembly finds these, in bytes. To a register's place it adds the register's number times 4, or times 16 for a
   vector register. */
#define AT_GENERAL 0
#define AT_STACK 28
#define AT_FLAGS 32
#define AT_CONTROL 36
#define AT_PUSHED 40
#define AT_MARK 44
#define AT_XMM 48
#define AT_UNIT 176
#define LIES_AT(field, place) _Static_assert(offsetof(struct registers, field) == (place), #field)
LIES_AT(general, AT_GENERAL);
LIES_AT(stack, AT_STACK);
LIES_AT(flags, AT_FLAGS);
LIES_AT(control, AT_CONTROL);
LIES_AT(pushed, AT_PUSHED);
LIES_AT(mark, AT_MARK);
LIES_AT(xmm, AT_XMM);
LIES_AT(unit, AT_UNIT);

/* Load the general registers, flags and SSE state from in. Set up the
   same x87 stack for every call. If push is set, push in->pushed.
   Call routine and save the resulting processor state in out.
   The caller's x87 state is lost. */
void harness(const struct registers *in, struct registers *out, void (*routine)(void), int push) NAMED(harness);
/* What harness keeps in memory across the call, when no register is free */
unsigned int harness_out NAMED(harness_out), harness_routine NAMED(harness_routine), harness_stack NAMED(harness_stack);
unsigned int harness_eax NAMED(harness_eax), harness_control NAMED(harness_control);

/* Only the table path saves registers deep enough to overwrite this word. */
#define UNUSED_STACK 0x5a5a5a5a
#define STACK_MARK_OFFSET -400
#define TEXT_OF(x) #x
#define TEXT(x) TEXT_OF(x)
/* An operand in the struct registers that eax points to: a general register, a vector register, or another field */
#define GENERAL(number) TEXT(AT_GENERAL) "+4*" #number "(%eax)"
#define XMM(number) TEXT(AT_XMM) "+16*" #number "(%eax)"
#define FIELD(place) TEXT(place) "(%eax)"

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
	/* The first argument is at 20(%esp), after four saved registers and the return address. eax has in until the
	   registers of the test are loaded, its own last. */
	"\tmovl 20(%esp), %eax\n"
	"\tmovl 24(%esp), %ecx\n"
	"\tmovl %ecx, harness_out\n"
	"\tmovl 28(%esp), %ecx\n"
	"\tmovl %ecx, harness_routine\n"
	"\tmovl %esp, harness_stack\n"
	"\tstmxcsr harness_control\n"
	/* the float unit with three numbers on its stack, and the vector unit */
	"\tfninit\n"
	"\tfldpi\n"
	"\tfldl2e\n"
	"\tfld1\n"
	"\tldmxcsr " FIELD(AT_CONTROL) "\n"
	"\tmovups " XMM(0) ", %xmm0\n"
	"\tmovups " XMM(1) ", %xmm1\n"
	"\tmovups " XMM(2) ", %xmm2\n"
	"\tmovups " XMM(3) ", %xmm3\n"
	"\tmovups " XMM(4) ", %xmm4\n"
	"\tmovups " XMM(5) ", %xmm5\n"
	"\tmovups " XMM(6) ", %xmm6\n"
	"\tmovups " XMM(7) ", %xmm7\n"
	/* the mark, the argument if the routine takes one, and the flags */
	"\tmovl $" TEXT(UNUSED_STACK) ", " TEXT(STACK_MARK_OFFSET) "(%esp)\n"
	"\tcmpl $0, 32(%esp)\n"
	"\tje 1f\n"
	"\tpushl " FIELD(AT_PUSHED) "\n"
	"1:\tpushl " FIELD(AT_FLAGS) "\n"
	"\tpopfl\n"
	/* the general registers, eax last */
	"\tmovl " GENERAL(1) ", %ecx\n"
	"\tmovl " GENERAL(2) ", %edx\n"
	"\tmovl " GENERAL(3) ", %ebx\n"
	"\tmovl " GENERAL(4) ", %esi\n"
	"\tmovl " GENERAL(5) ", %edi\n"
	"\tmovl " GENERAL(6) ", %ebp\n"
	"\tmovl " GENERAL(0) ", %eax\n"
	"\tcall *harness_routine\n"
	/* Everything back into out. None of these moves changes the flags. */
	"\tmovl %eax, harness_eax\n"
	"\tmovl harness_out, %eax\n"
	"\tmovl %ecx, " GENERAL(1) "\n"
	"\tmovl %edx, " GENERAL(2) "\n"
	"\tmovl %ebx, " GENERAL(3) "\n"
	"\tmovl %esi, " GENERAL(4) "\n"
	"\tmovl %edi, " GENERAL(5) "\n"
	"\tmovl %ebp, " GENERAL(6) "\n"
	"\tmovl %esp, " FIELD(AT_STACK) "\n"
	"\tmovl harness_eax, %ecx\n"
	"\tmovl %ecx, " GENERAL(0) "\n"
	"\tmovl harness_stack, %ecx\n"
	"\tmovl " TEXT(STACK_MARK_OFFSET) "(%ecx), %ecx\n"
	"\tmovl %ecx, " FIELD(AT_MARK) "\n"
	"\tpushfl\n"
	"\tpopl %ecx\n"
	"\tmovl %ecx, " FIELD(AT_FLAGS) "\n"
	"\tcld\n"
	"\tstmxcsr " FIELD(AT_CONTROL) "\n"
	"\tmovups %xmm0, " XMM(0) "\n"
	"\tmovups %xmm1, " XMM(1) "\n"
	"\tmovups %xmm2, " XMM(2) "\n"
	"\tmovups %xmm3, " XMM(3) "\n"
	"\tmovups %xmm4, " XMM(4) "\n"
	"\tmovups %xmm5, " XMM(5) "\n"
	"\tmovups %xmm6, " XMM(6) "\n"
	"\tmovups %xmm7, " XMM(7) "\n"
	"\tfnsave " FIELD(AT_UNIT) "\n"
	/* the caller's own state */
	"\tldmxcsr harness_control\n"
	"\tmovl harness_stack, %esp\n"
	"\tpopl %edi\n"
	"\tpopl %esi\n"
	"\tpopl %ebx\n"
	"\tpopl %ebp\n"
	"\tret\n");

/* What this processor's instructions give for the bits of one float, as bits */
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

/* Random bits, the same in every run */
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

/* Compare two states of the float unit: its control, status and tag words, and its eight registers. Between these
   fnsave writes the addresses of the last instruction and of its operand, which may differ. */
static int same_unit(const unsigned char *a, const unsigned char *b)
{
	enum { three_words = 12, at_registers = 28, register_bytes = 8 * 10 };
	return !memcmp(a, b, three_words) && !memcmp(a + at_registers, b + at_registers, register_bytes);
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

/* Count expected changes even when the routine gives a wrong result.
   For table calls, compare only lane 0 with the processor's instruction. */
static unsigned long long expected_changes, table_lane_differences;

/* Return the expected result bits for one float without calling the routine.
   Use the table when table is set and the processor instruction otherwise. */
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

/* Return true if the general registers, stack pointer, flags, SSE control word
   and x87 state except its pointers match the empty call.
   The empty call must also preserve the stack mark, input flags and SSE control word.
   test_routine checks the XMM registers and the real call's stack mark. */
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
	int wrong = 0, wrong_result = 0, calls_overwriting_mark = 0, good;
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
		expected_changes += memcmp(expected, none.xmm, sizeof(expected)) != 0;
		table_lane_differences += table && expected[routine->destination][0] != word_for(routine, 0, arguments[0]);
		wrong_result += memcmp(expected, real.xmm, sizeof(expected)) != 0;
		wrong += !leaves_the_rest(&in, &none, &real);
		calls_overwriting_mark += real.mark != UNUSED_STACK;
	}
	good = !wrong && !wrong_result && calls_overwriting_mark == table * CALLS;
	printf("%s: %s, %s: of %d calls %d give another result, %d leave another register, flag or stack, and %d went through the table\n",
		good ? "ok" : "FAIL", routine->name,
		table ? "the table's word" : "the processor's instruction",
		CALLS, wrong_result, wrong, calls_overwriting_mark);
	return good;
}

int main(void)
{
	const int total_calls = 2 * ROUTINES * CALLS;
	int failed = 0;
	for (int table = 0; table < 2; table++)
		for (int which = 0; which < ROUTINES; which++)
			failed += !test_routine(&routines[which], table);
	printf("%llu of %d calls should change the destination register. In %llu table calls lane 0 differs from the processor's result\n",
		expected_changes, total_calls, table_lane_differences);
	if (expected_changes < 9ull * total_calls / 10)
	{
		printf("FAIL: fewer than 90%% of calls were expected to change the destination register\n");
		failed++;
	}
	return failed != 0;
}
