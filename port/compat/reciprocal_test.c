/* reciprocal_test.py runs these checks on the reciprocal and reciprocal square root tables and _mm_rsqrt_ss.
   They cover the error bound, special inputs, the choice of implementation and preservation of other lanes.
   On Intel processors the test compares sampled inputs with the instructions, or every input with "all". */

#include <cpuid.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "xmmintrin.h"

/* the flag the header reads; the port's programs have it from msvc_runtime.c */
int port_reciprocal_by_table;

static int failed;

static void check(int good, const char *what)
{
	printf("%s: %s\n", good ? "ok" : "FAIL", what);
	failed += !good;
}

static unsigned int bits(float x)
{
	unsigned int u;
	memcpy(&u, &x, 4);
	return u;
}
static float real_of(unsigned int u)
{
	float x;
	memcpy(&x, &u, 4);
	return x;
}

/* Read the input through volatile so the compiler must run the instruction. */
static float volatile hidden;

static float instruction_rsqrt(float x)
{
	__m128 a = _mm_set_ss(x);
	hidden = x;
	a.m128_f32[0] = hidden;
	return port_m128(__builtin_ia32_rsqrtss(a.v)).m128_f32[0];
}
static float instruction_reciprocal(float x)
{
	__m128 a = _mm_set_ss(x);
	hidden = x;
	a.m128_f32[0] = hidden;
	return port_m128(__builtin_ia32_rcpss(a.v)).m128_f32[0];
}

/* Check the relative error at five points in each reciprocal table
   interval for three exponents. This also covers both root tables. */
static void test_error_bound(void)
{
	double worst_root = 0, worst_reciprocal = 0;
	for (unsigned int exponent = 126; exponent <= 128; exponent++)
		for (unsigned int place = 0; place < 2048 * 5; place++)
		{
			float x = real_of(exponent << 23 | (place / 5) << 12 | (place % 5 * 0x3ff));
			double root = fabs(port_reciprocal_root(x) * sqrt((double)x) - 1.0);
			double reciprocal = fabs(port_reciprocal(x) * (double)x - 1.0);

			if (root > worst_root)
				worst_root = root;
			if (reciprocal > worst_reciprocal)
				worst_reciprocal = reciprocal;
		}
	printf("the largest error: reciprocal root %.3f in 4096, reciprocal %.3f in 4096\n",
		worst_root * 4096, worst_reciprocal * 4096);
	check(worst_root < 1.5 / 4096 && worst_reciprocal < 1.5 / 4096,
		"the table's words keep the instructions' promise");
}

/* Check the exact result bits for seven pairs of inputs, in order.
   The pairs are signed zeros, signed infinities, quiet and signaling NaNs,
   the smallest positive and largest-magnitude negative subnormals, -1 and 1,
   the largest and smallest positive normal floats, and 2^126 and 4.
   The reciprocal of 2^126 rounds down to zero in the table. */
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
		wrong += bits(port_reciprocal_root(real_of(special[i].argument))) != special[i].root ||
			bits(port_reciprocal(real_of(special[i].argument))) != special[i].reciprocal;
	printf("%d of %d special arguments otherwise than the instruction's rules\n", wrong, count);
	check(!wrong, "nought, the infinite, the tiny and what is not a number");
}

/* Check that _mm_rsqrt_ss (xmmintrin.h) uses the table with the flag set
   and the instruction with it clear. The other lanes must stay unchanged.
   Check lanes 1 through 3 on the table path and lane 1 on the instruction path. */
static void test_flag(void)
{
	int wrong = 0;
	for (unsigned int i = 0; i < 4096; i++)
	{
		__m128 x = _mm_set_ps(3.0f, 2.0f, 1.0f, real_of(0x3e000000 + i * 0x12345)), r;

		hidden = x.m128_f32[0];
		x.m128_f32[0] = hidden;
		port_reciprocal_by_table = 1;
		r = _mm_rsqrt_ss(x);
		wrong += bits(r.m128_f32[0]) != bits(port_reciprocal_root(x.m128_f32[0])) || r.m128_f32[1] != 1.0f ||
			r.m128_f32[2] != 2.0f || r.m128_f32[3] != 3.0f;
		port_reciprocal_by_table = 0;
		r = _mm_rsqrt_ss(x);
		wrong += bits(r.m128_f32[0]) != bits(instruction_rsqrt(x.m128_f32[0])) || r.m128_f32[1] != 1.0f;
	}
	check(!wrong, "the game's reciprocal root takes the table's word with the flag and the instruction's without");
}

/* On Intel CPUs, compare both tables bit for bit with the instructions.
   Advance by step through the 32-bit input patterns. */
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
		float x = real_of((unsigned int)word);

		roots += bits(port_reciprocal_root(x)) != bits(instruction_rsqrt(x));
		reciprocals += bits(port_reciprocal(x)) != bits(instruction_reciprocal(x));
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
