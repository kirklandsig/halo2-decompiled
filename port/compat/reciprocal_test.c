/* Tests the tables of approximate reciprocals and reciprocal square roots (reciprocal.h), and _mm_rsqrt_ss (xmmintrin.h),
   which takes the table or the processor's instruction. reciprocal_test.py builds and runs this.
   Start at main. The checks are the largest error, special inputs, the choice between table and instruction, and on an
   Intel processor a comparison with the instructions: of every 256th input, or of all with the argument "all". */

#include <cpuid.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "xmmintrin.h"

/* The switch that xmmintrin.h reads. The port's programs have it from msvc_runtime.c. */
int port_reciprocal_by_table;

static int failed;

static void check(int good, const char *what)
{
	printf("%s: %s\n", good ? "ok" : "FAIL", what);
	failed += !good;
}

/* Hands a float on in a way that the compiler cannot see through. It would work out an instruction with a known input by
   itself otherwise. */
static float unknown_to_compiler(float x)
{
	static float volatile hidden;
	hidden = x;
	return hidden;
}

/* What this processor's instructions give */
static float instruction_rsqrt(float x)
{
	return port_m128(__builtin_ia32_rsqrtss(_mm_set_ss(unknown_to_compiler(x)).v)).m128_f32[0];
}
static float instruction_reciprocal(float x)
{
	return port_m128(__builtin_ia32_rcpss(_mm_set_ss(unknown_to_compiler(x)).v)).m128_f32[0];
}

/* Check that the relative error stays below 1.5 in 4096, the bound that Intel promises for the instructions.
   The table of reciprocals divides the numbers of one exponent into 2048 intervals, and each interval has 4096 floats.
   Look at five of these, from the first to the last but three, for three exponents. The tables of roots have fewer
   intervals, one table for odd exponents and one for even ones, so this reaches all of theirs too. */
static void test_error_bound(void)
{
	enum { intervals = 2048, points = 5, between_points = 0x3ff };
	const double promised = 1.5 / 4096;
	double worst_root = 0, worst_reciprocal = 0;
	for (unsigned int exponent = 126; exponent <= 128; exponent++)
		for (unsigned int place = 0; place < intervals * points; place++)
		{
			float x = port_reciprocal_real(exponent << 23 | (place / points) << 12 | (place % points * between_points));
			double root = fabs(port_reciprocal_root(x) * sqrt((double)x) - 1.0);
			double reciprocal = fabs(port_reciprocal(x) * (double)x - 1.0);

			if (root > worst_root)
				worst_root = root;
			if (reciprocal > worst_reciprocal)
				worst_reciprocal = reciprocal;
		}
	printf("the largest error: reciprocal root %.3f in 4096, reciprocal %.3f in 4096\n",
		worst_root * 4096, worst_reciprocal * 4096);
	check(worst_root < promised && worst_reciprocal < promised,
		"the table's words keep the instructions' promise");
}

/* Check the exact result bits for seven pairs of inputs, in order.
   The pairs are signed zeros, signed infinities, quiet and signaling NaNs,
   the smallest positive and largest-magnitude negative subnormals, -1 and 1,
   the largest and smallest positive normal floats, and 2^126 and 4.
   The reciprocal function returns zero for 2^126 before it looks in the table. */
static void test_special_arguments(void)
{
	static const struct { unsigned int argument, root, reciprocal; } special[] =
	{
		{ 0x00000000, 0x7f800000, 0x7f800000 }, { 0x80000000, 0xff800000, 0xff800000 },
		{ 0x7f800000, 0x00000000, 0x00000000 }, { 0xff800000, 0xffc00000, 0x80000000 },
		{ 0x7fc00000, 0x7fc00000, 0x7fc00000 }, { 0x7f800001, 0x7fc00001, 0x7fc00001 },
		{ 0x00000001, 0x7f800000, 0x7f800000 }, { 0x807fffff, 0xff800000, 0xff800000 },
		{ 0xbf800000, 0xffc00000, 0xbf7ff000 }, { 0x3f800000, 0x3f7ff000, 0x3f7ff000 },
		{ 0x7f7fffff, 0x1f800800, 0x00000000 }, { 0x00800000, 0x5efff000, 0x7e7ff000 },
		{ 0x7e800000, 0x1ffff000, 0x00000000 }, { 0x40800000, 0x3efff000, 0x3e7ff000 }
	};
	const int count = (int)(sizeof(special) / sizeof(special[0]));
	int wrong = 0;
	for (int i = 0; i < count; i++)
	{
		const float argument = port_reciprocal_real(special[i].argument);
		wrong += port_reciprocal_bits(port_reciprocal_root(argument)) != special[i].root ||
			port_reciprocal_bits(port_reciprocal(argument)) != special[i].reciprocal;
	}
	printf("%d of %d special arguments otherwise than the instruction's rules\n", wrong, count);
	check(!wrong, "nought, the infinite, the tiny and what is not a number");
}

/* Check that _mm_rsqrt_ss gives the table's result with the switch on and the instruction's result with it off.
   When the results agree, the test cannot tell which path runs. The other lanes must stay
   as they are. The table path is the port's own code, so lanes 1 to 3 are all checked after it. After the instruction
   only lane 1 is checked. */
static void test_flag(void)
{
	int wrong = 0;
	for (unsigned int i = 0; i < 4096; i++)
	{
		/* (from 1/8 up, in uneven steps) */
		__m128 x = _mm_set_ps(3.0f, 2.0f, 1.0f, unknown_to_compiler(port_reciprocal_real(0x3e000000 + i * 0x12345))), r;

		port_reciprocal_by_table = 1;
		r = _mm_rsqrt_ss(x);
		wrong += port_reciprocal_bits(r.m128_f32[0]) != port_reciprocal_bits(port_reciprocal_root(x.m128_f32[0])) ||
			r.m128_f32[1] != 1.0f ||
			r.m128_f32[2] != 2.0f || r.m128_f32[3] != 3.0f;
		port_reciprocal_by_table = 0;
		r = _mm_rsqrt_ss(x);
		wrong += port_reciprocal_bits(r.m128_f32[0]) != port_reciprocal_bits(instruction_rsqrt(x.m128_f32[0])) ||
			r.m128_f32[1] != 1.0f;
	}
	check(!wrong, "the game's reciprocal root takes the table's word with the flag and the instruction's without");
}

/* On an Intel processor, compare both tables bit for bit with its instructions, for every input whose bits are a multiple
   of step. Another maker's instructions give other approximations, so nothing is checked there. */
static void test_instruction(unsigned int step)
{
	unsigned long long roots = 0, reciprocals = 0, tried = 0;
	unsigned int a, b, c, d;
	__get_cpuid(0, &a, &b, &c, &d);
	if (b != 0x756e6547 || d != 0x49656e69 || c != 0x6c65746e) /* "GenuineIntel" in EBX, EDX, ECX */
	{
		printf("another maker's processor: the table is not held against its instruction\n");
		return;
	}
	for (unsigned long long word = 0; word < 0x100000000ull; word += step, tried++)
	{
		float x = port_reciprocal_real((unsigned int)word);

		roots += port_reciprocal_bits(port_reciprocal_root(x)) != port_reciprocal_bits(instruction_rsqrt(x));
		reciprocals += port_reciprocal_bits(port_reciprocal(x)) != port_reciprocal_bits(instruction_reciprocal(x));
	}
	printf("of %llu arguments the table differs from this processor's instruction in %llu roots and %llu reciprocals\n",
		tried, roots, reciprocals);
	check(!roots && !reciprocals, "the table's word is this processor's");
}

int main(int argc, char **argv)
{
	test_error_bound();
	test_special_arguments();
	test_flag();
	test_instruction(argc > 1 && !strcmp(argv[1], "all") ? 1 : 256);
	return failed != 0;
}
