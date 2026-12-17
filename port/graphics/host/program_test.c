/* port/graphics/host/program_test.c: the vertex stage (graphics_program.c)
   on random vertex programs, a host C test of test.py's (round 358; one
   folder down, so port/link.py, which links every C file one level under
   port/, never takes it into the game). Each program is random
   instruction words: every vector operation the stage knows (0 to 13),
   every scalar operation (0 to 7), random operands, swizzles, negations,
   temporaries, masks, outputs to output registers (never a constant, so
   it runs four at once) and constants indexed by the address register;
   the constants and the inputs are random, NaNs of both signs, infinities,
   zeros of both signs and tiny values among them. With the vertex plan's
   check on (HALO2_PORT_VERTEX_PLAN=check, set here), every vertex run four
   at once and every vertex run alone is run through the words'
   interpreter too and compared bit for bit by the stage itself
   (port_program_check_counts). Each check prints "PASS program <what>" or
   "FAIL program <what>"; the counts follow on a line of their own. */

#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../graphics.h"

/* the programs and their runs (fixed seeds: every run the same) */
#define TEST_PROGRAMS 4000
#define TEST_ROUNDS 4

static unsigned long long test_state = 88172645463325252ull;

static DWORD test_next(void)
{
	test_state ^= test_state << 13;
	test_state ^= test_state >> 7;
	test_state ^= test_state << 17;
	return (DWORD)(test_state >> 11);
}

static float test_value(void)
{
	static float const special[] = { 0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 2.0f, 1e-40f, -1e-40f, 1e30f, -1e30f,
		127.99f, -128.5f, 5.0e-20f, 2.0e19f };
	float f;
	DWORD w;
	switch (test_next() % 16)
	{
	case 0:
		/* any bits, NaNs of both signs among them */
		w = test_next();
		memcpy(&f, &w, sizeof(f));
		return f;
	case 1: return INFINITY;
	case 2: return -INFINITY;
	case 3: return NAN;
	case 4: case 5: return special[test_next() % (sizeof(special) / sizeof(special[0]))];
	default: return ((float)(int)(test_next() % 20001) - 10000.0f) / 1000.0f;
	}
}

static int test_failures;

static void test_check(char const *what, int good)
{
	printf("%s program %s\n", good ? "PASS" : "FAIL", what);
	if (!good)
		test_failures++;
}

int main(void)
{
	static DWORD words[1 + 4 * 32];
	static float inputs[4][PORT_VERTEX_REGISTERS][4];
	unsigned long checked0, different0, checked1, different1, checked2, different2, runs0, lanes0, runs1, lanes1;
	unsigned long wide = 0, lane_steps = 0, refused = 0;
	long p;
	int round, l, k;
	setenv("HALO2_PORT_VERTEX_PLAN", "check", 1);
	unsetenv("HALO2_PORT_VERTEX_FOUR");
	unsetenv("HALO2_PORT_VERTEX_WIDE");
	port_program_check_counts(&checked0, &different0);
	port_program_four_counts(&runs0, &lanes0);
	for (p = 0; p < TEST_PROGRAMS; p++)
	{
		DWORD count = 1 + test_next() % 24, i;
		words[0] = count << 16;
		for (i = 0; i < count; i++)
		{
			DWORD *w = &words[1 + 4 * i];
			DWORD vector_op = test_next() % 14;
			w[0] = 0;
			w[1] = (test_next() & 0x0fffffffu & ~(0xfu << 21)) | (vector_op << 21);
			w[2] = test_next();
			/* an output register, never a constant; now and then no output */
			w[3] = (test_next() & ~1u) | (1u << 11);
			if (test_next() % 3 == 0)
				w[3] &= ~(0xfu << 12);
			if (i == count - 1)
				w[3] |= 1u;
		}
		port_program_load(words, 0);
		port_program_select(0);
		for (k = 0; k < PORT_VERTEX_CONSTANTS; k++)
			for (l = 0; l < 4; l++)
				port_graphics.vertex_constants[k][l] = test_value();
		if (!port_program_four_ready())
		{
			refused++;
			continue;
		}
		for (round = 0; round < TEST_ROUNDS; round++)
		{
			float const (*in[4])[4];
			struct port_vertex_out outs[4], *out[4];
			for (l = 0; l < 4; l++)
			{
				for (k = 0; k < PORT_VERTEX_REGISTERS; k++)
				{
					inputs[l][k][0] = test_value();
					inputs[l][k][1] = test_value();
					inputs[l][k][2] = test_value();
					inputs[l][k][3] = test_value();
				}
				in[l] = (float const (*)[4])inputs[l];
				out[l] = &outs[l];
			}
			/* n from 1 to 4: the lanes past n repeat lane 0 */
			port_program_run_four(in, out, 1 + (int)(test_next() % 4));
		}
	}
	port_program_check_counts(&checked1, &different1);
	port_program_four_counts(&runs1, &lanes1);
	port_program_wide_counts(&wide, &lane_steps);
	/* the same programs' first vertices again, one vertex at a time */
	test_state = 88172645463325252ull ^ 0x5bd1e995u;
	for (p = 0; p < TEST_PROGRAMS / 4; p++)
	{
		DWORD count = 1 + test_next() % 24, i;
		struct port_vertex_out out;
		words[0] = count << 16;
		for (i = 0; i < count; i++)
		{
			DWORD *w = &words[1 + 4 * i];
			DWORD vector_op = test_next() % 14;
			w[0] = 0;
			w[1] = (test_next() & 0x0fffffffu & ~(0xfu << 21)) | (vector_op << 21);
			w[2] = test_next();
			w[3] = (test_next() & ~1u) | (1u << 11);
			if (i == count - 1)
				w[3] |= 1u;
		}
		port_program_load(words, 0);
		port_program_select(0);
		for (k = 0; k < PORT_VERTEX_CONSTANTS; k++)
			for (l = 0; l < 4; l++)
				port_graphics.vertex_constants[k][l] = test_value();
		for (round = 0; round < TEST_ROUNDS; round++)
		{
			for (k = 0; k < PORT_VERTEX_REGISTERS; k++)
				for (l = 0; l < 4; l++)
					inputs[0][k][l] = test_value();
			port_program_run((float const (*)[4])inputs[0], &out);
		}
	}
	port_program_check_counts(&checked2, &different2);
	test_check("random programs run four vertices at once (every vector and scalar operation, NaNs and infinities "
		"among the values): each vertex the words' interpreter's, bit for bit",
		lanes1 - lanes0 > 0 && checked1 - checked0 == lanes1 - lanes0 && different1 == different0);
	test_check("the four-lane runs did their reciprocals and square roots on all lanes at once and the other "
		"scalar operations lane by lane", wide > 0 && lane_steps > 0);
	test_check("random programs run one vertex at a time: each vertex the words' interpreter's, bit for bit",
		checked2 - checked1 == (unsigned long)(TEST_PROGRAMS / 4 * TEST_ROUNDS) && different2 == different1);
	printf("random programs %d (%lu refused), vertices four at once %lu in %lu runs, alone %lu, compared %lu, "
		"different %lu; scalar steps on all lanes %lu, lane by lane %lu\n", TEST_PROGRAMS, refused, lanes1 - lanes0,
		runs1 - runs0, checked2 - checked1, checked2 - checked0, different2 - different0, wide, lane_steps);
	printf("done %d failures\n", test_failures);
	return test_failures ? 1 : 0;
}
