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

int main(void)
{
	static const struct { const char *name; void (*routine)(void); int from; } routines[5] =
	{
		{ "the root of four reals in a register", port_rsqrtps_xmm0, 0 },
		{ "the root of a register's first real", port_rsqrtss_xmm0, 0 },
		{ "the root of a real in memory", port_rsqrtss_xmm0_from, 1 },
		{ "the reciprocal of a register's first real, into another register", port_rcpss_xmm1_xmm0, 0 },
		{ "the reciprocal of a real in memory", port_rcpss_xmm0_from, 1 }
	};
	static const unsigned int controls[4] = { 0x1f80, 0x9fc0, 0x3f80, 0x7f80 };
	static struct registers in, none, real, expected;
	int failed = 0, calls = 20000;
	unsigned long long changed = 0, table_words = 0;

	for (int table = 0; table < 2; table++)
		for (int which = 0; which < 5; which++)
		{
			int wrong = 0, wrong_result = 0, below = 0;

			for (int call = 0; call < calls; call++)
			{
				unsigned int arguments[4], results[4];

				for (unsigned int i = 0; i < sizeof(in) / 4; i++)
					((unsigned int *)&in)[i] = next();
				in.flags = 0x202 | (next() & 0x8d5) | (call % 7 == 3 ? 0x400 : 0);
				in.control = controls[call & 3];
				for (int lane = 0; lane < 4; lane++)
				{
					arguments[lane] = call < 64 ? special[(call + lane * 5) & 15] : call & 1 ? 0x3c000000 + next() % 0x08000000 : next();
					in.xmm[0][lane] = arguments[lane];
				}
				if (routines[which].from)
					in.pushed = arguments[0], in.xmm[0][0] = next();
				port_reciprocal_by_table = 0;
				harness(&in, &none, routines[which].from ? nothing_from : nothing, routines[which].from);
				port_reciprocal_by_table = table;
				harness(&in, &real, routines[which].routine, routines[which].from);
				port_reciprocal_by_table = 0;

				expected = none;
				for (int lane = 0; lane < 4; lane++)
					results[lane] = which >= 3 ? (table ? port_reciprocal_bits(port_reciprocal(port_reciprocal_real(arguments[lane]))) : processor_reciprocal(arguments[lane]))
						: (table ? port_reciprocal_bits(port_reciprocal_root(port_reciprocal_real(arguments[lane]))) : processor_root(arguments[lane]));
				if (which == 0)
					memcpy(expected.xmm[0], results, 16);
				else
					expected.xmm[which == 3][0] = results[0];
				changed += memcmp(expected.xmm, none.xmm, sizeof(none.xmm)) != 0;
				table_words += table && results[0] != (which >= 3 ? processor_reciprocal(arguments[0]) : processor_root(arguments[0]));
				wrong_result += memcmp(expected.xmm, real.xmm, sizeof(real.xmm)) != 0;
				below += real.mark != 0x5a5a5a5a;
				wrong += none.mark != 0x5a5a5a5a;
				wrong += memcmp(expected.general, real.general, sizeof(real.general)) || expected.stack != real.stack ||
					expected.flags != real.flags || expected.control != real.control || !same_unit(expected.unit, real.unit) ||
					none.flags != in.flags || none.control != in.control;
			}
			printf("%s: %s, %s: of %d calls %d give another result, %d leave another register, flag or stack, and %d went through the table\n",
				wrong || wrong_result || below != table * calls ? "FAIL" : "ok", routines[which].name,
				table ? "the table's word" : "the processor's instruction", calls, wrong_result, wrong, below);
			failed += wrong || wrong_result || below != table * calls;
		}
	printf("%llu of %d calls changed the result's register; in %llu the table's word is not this processor's\n", changed, 10 * calls, table_words);
	if (changed < 9ull * calls)
	{
		printf("FAIL: the calls did not change their results\n");
		failed++;
	}
	return failed != 0;
}
