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
   (port_program_check_counts). Round 365: random programs run in blocks
   of 1 to 16 vertices too, each vertex compared with the words'
   interpreter and with the same vertices run four at a time. Round 366:
   random programs (the position, temporary 12, and output 0 written more
   often) run in blocks of 1 to 16 by the rows (the default runner) and by
   round 365's runner (port_program_rows_choose), each vertex compared
   between the two bit for bit and both with the words' interpreter. Each
   check prints "PASS program <what>" or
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
/* round 368: threes of programs loaded in turn */
#define TEST_TURNS 500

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
	/* round 365: the blocks' phase */
	static float block_inputs[PORT_PROGRAM_BLOCK][PORT_VERTEX_REGISTERS][4];
	unsigned long checked3, different3, blocks0, blocks1, block_lanes = 0, block_different = 0;
	/* round 366: the rows' phase */
	unsigned long checked4, different4, rows0, groups0, plans0, rows1, groups1, plans1, row_lanes = 0, row_different = 0;
	/* round 367: the constants changed between blocks of one program */
	unsigned long constants_changed = 0;
	/* round 368: the rows by the program's own code */
	unsigned long code0[6], code1[6], code_different = 0, turns = 0, turns_different = 0;
	long p;
	int round, l, k;
	setenv("HALO2_PORT_VERTEX_PLAN", "check", 1);
	unsetenv("HALO2_PORT_VERTEX_FOUR");
	unsetenv("HALO2_PORT_VERTEX_WIDE");
	unsetenv("HALO2_PORT_VERTEX_CODE");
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
	/* round 365: the same kind of programs in blocks of 1 to 16 vertices
	   (port_program_run_block, groups of four), each vertex compared with
	   the words' interpreter by the stage's check and with the same
	   vertices run four at a time (port_program_run_four), bit for bit */
	test_state = 88172645463325252ull ^ 0x2545f491u;
	blocks0 = port_program_block_count();
	for (p = 0; p < TEST_PROGRAMS / 2; p++)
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
			continue;
		for (round = 0; round < TEST_ROUNDS; round++)
		{
			static struct port_vertex_out block_outs[PORT_PROGRAM_BLOCK], four_outs[PORT_PROGRAM_BLOCK];
			float const (*in[PORT_PROGRAM_BLOCK])[4];
			struct port_vertex_out *out[PORT_PROGRAM_BLOCK];
			int n = 1 + (int)(test_next() % PORT_PROGRAM_BLOCK), lanes = (n + 3) & ~3, g;
			memset(block_outs, 0, sizeof(block_outs));
			memset(four_outs, 0, sizeof(four_outs));
			for (l = 0; l < PORT_PROGRAM_BLOCK; l++)
				for (k = 0; k < PORT_VERTEX_REGISTERS; k++)
				{
					block_inputs[l][k][0] = test_value();
					block_inputs[l][k][1] = test_value();
					block_inputs[l][k][2] = test_value();
					block_inputs[l][k][3] = test_value();
				}
			/* the lanes past n up to the next four: lane 0's inputs, places
			   whose results are not used (the last places of the block's
			   own) */
			for (l = 0; l < lanes; l++)
			{
				in[l] = (float const (*)[4])block_inputs[l < n ? l : 0];
				out[l] = &block_outs[l < n ? l : PORT_PROGRAM_BLOCK - 1];
			}
			port_program_run_block(in, out, n);
			block_lanes += (unsigned long)n;
			for (g = 0; 4 * g < n; g++)
			{
				int m = n - 4 * g < 4 ? n - 4 * g : 4;
				for (l = 0; l < 4; l++)
				{
					in[l] = (float const (*)[4])block_inputs[4 * g + (l < m ? l : 0)];
					out[l] = &four_outs[l < m ? 4 * g + l : PORT_PROGRAM_BLOCK - 1];
				}
				port_program_run_four(in, out, m);
			}
			for (l = 0; l < n; l++)
				if (memcmp(&block_outs[l], &four_outs[l], sizeof(block_outs[l])) != 0)
					block_different++;
		}
	}
	port_program_check_counts(&checked3, &different3);
	blocks1 = port_program_block_count();
	/* round 366: programs of up to 32 instructions, now and then a result
	   into the position (temporary 12) or an output into output 0, in
	   blocks of 1 to 16, each block run by the rows and by round 365's
	   runner on the same inputs; the stage's check compares each vertex of
	   both with the words' interpreter */
	test_state = 88172645463325252ull ^ 0x6a09e667u;
	port_program_row_counts(&rows0, &groups0, &plans0);
	port_program_code_counts(code0);
	for (p = 0; p < TEST_PROGRAMS / 2; p++)
	{
		DWORD count = 1 + test_next() % 32, i;
		words[0] = count << 16;
		for (i = 0; i < count; i++)
		{
			DWORD *w = &words[1 + 4 * i];
			DWORD vector_op = test_next() % 14;
			w[0] = 0;
			w[1] = (test_next() & 0x0fffffffu & ~(0xfu << 21)) | (vector_op << 21);
			w[2] = test_next();
			w[3] = (test_next() & ~1u) | (1u << 11);
			if (test_next() % 3 == 0)
				w[3] &= ~(0xfu << 12);
			if (test_next() % 5 == 0)
				w[3] = (w[3] & ~(0xfu << 20)) | (12u << 20);
			if (test_next() % 6 == 0)
				w[3] &= ~(0xffu << 3);
			if (i == count - 1)
				w[3] |= 1u;
		}
		port_program_load(words, 0);
		port_program_select(0);
		for (k = 0; k < PORT_VERTEX_CONSTANTS; k++)
			for (l = 0; l < 4; l++)
				port_graphics.vertex_constants[k][l] = test_value();
		if (!port_program_four_ready())
			continue;
		for (round = 0; round < TEST_ROUNDS; round++)
		{
			static struct port_vertex_out row_outs[PORT_PROGRAM_BLOCK], group_outs[PORT_PROGRAM_BLOCK],
				code_outs[PORT_PROGRAM_BLOCK];
			float const (*in[PORT_PROGRAM_BLOCK])[4];
			struct port_vertex_out *out[PORT_PROGRAM_BLOCK];
			int n = 1 + (int)(test_next() % PORT_PROGRAM_BLOCK), lanes = (n + 3) & ~3;
			memset(row_outs, 0, sizeof(row_outs));
			memset(group_outs, 0, sizeof(group_outs));
			memset(code_outs, 0, sizeof(code_outs));
			/* round 367: now and then a constant changed (or its zero's
			   sign alone) between blocks of the same plan, which the rows
			   must read as round 365's runner does (a test for any rows
			   that keep a constant from block to block) */
			if (round && test_next() % 3 == 0)
			{
				DWORD const which = test_next();
				float *cell = &port_graphics.vertex_constants[which % PORT_VERTEX_CONSTANTS][(which >> 16) & 3];
				if (which & 0x8000u)
					*cell = test_value();
				else
					*cell = *cell == 0.0f ? -*cell : 0.0f;
				constants_changed++;
			}
			for (l = 0; l < PORT_PROGRAM_BLOCK; l++)
				for (k = 0; k < PORT_VERTEX_REGISTERS; k++)
				{
					block_inputs[l][k][0] = test_value();
					block_inputs[l][k][1] = test_value();
					block_inputs[l][k][2] = test_value();
					block_inputs[l][k][3] = test_value();
				}
			for (l = 0; l < lanes; l++)
			{
				in[l] = (float const (*)[4])block_inputs[l < n ? l : 0];
				out[l] = &row_outs[l < n ? l : PORT_PROGRAM_BLOCK - 1];
			}
			/* round 368: the rows by the loops over the plan, then by the
			   program's own code */
			port_program_rows_choose(1);
			port_program_code_choose(0);
			port_program_run_block(in, out, n);
			for (l = 0; l < lanes; l++)
				out[l] = &code_outs[l < n ? l : PORT_PROGRAM_BLOCK - 1];
			port_program_code_choose(1);
			port_program_run_block(in, out, n);
			for (l = 0; l < lanes; l++)
				out[l] = &group_outs[l < n ? l : PORT_PROGRAM_BLOCK - 1];
			port_program_rows_choose(0);
			port_program_run_block(in, out, n);
			port_program_rows_choose(1);
			row_lanes += (unsigned long)n;
			for (l = 0; l < n; l++)
			{
				if (memcmp(&row_outs[l], &group_outs[l], sizeof(row_outs[l])) != 0)
					row_different++;
				if (memcmp(&code_outs[l], &row_outs[l], sizeof(code_outs[l])) != 0)
					code_different++;
			}
		}
	}
	port_program_check_counts(&checked4, &different4);
	port_program_row_counts(&rows1, &groups1, &plans1);
	port_program_code_counts(code1);
	/* round 368: programs loaded in turn, each found again by its words
	   after another has run: what each needs beside its code (the rows it
	   starts, the outputs it writes) must come back with it */
	for (p = 0; p < TEST_TURNS; p++)
	{
		static DWORD turn_words[3][1 + 4 * 32];
		static struct port_vertex_out turn_outs[3][PORT_PROGRAM_BLOCK], outs[PORT_PROGRAM_BLOCK];
		float const (*in[PORT_PROGRAM_BLOCK])[4];
		struct port_vertex_out *out[PORT_PROGRAM_BLOCK];
		int t, way;
		for (l = 0; l < PORT_PROGRAM_BLOCK; l++)
		{
			in[l] = (float const (*)[4])block_inputs[l];
			for (k = 0; k < PORT_VERTEX_REGISTERS; k++)
				block_inputs[l][k][test_next() & 3] = test_value();
		}
		for (t = 0; t < 3; t++)
		{
			DWORD count = 1 + test_next() % 8, i;
			turn_words[t][0] = count << 16;
			for (i = 0; i < count; i++)
			{
				DWORD *w = &turn_words[t][1 + 4 * i];
				w[0] = 0;
				w[1] = (test_next() & 0x0fffffffu & ~(0xfu << 21)) | ((test_next() % 14) << 21);
				w[2] = test_next();
				w[3] = (test_next() & ~1u) | (1u << 11);
				if (i == count - 1)
					w[3] |= 1u;
			}
		}
		/* the loops once, then the code three times round */
		for (way = 0; way < 4; way++)
		{
			port_program_code_choose(way ? 1 : 0);
			for (t = 0; t < 3; t++)
			{
				port_program_load(turn_words[t], 0);
				port_program_select(0);
				if (!port_program_four_ready())
					continue;
				for (l = 0; l < PORT_PROGRAM_BLOCK; l++)
					out[l] = way ? &outs[l] : &turn_outs[t][l];
				port_program_run_block(in, out, PORT_PROGRAM_BLOCK);
				if (way)
				{
					turns++;
					if (memcmp(outs, turn_outs[t], sizeof(outs)) != 0)
						turns_different++;
				}
			}
		}
	}
	test_check("random programs loaded in turn, each found again by its words after the others ran: each block the "
		"same as by the loops over its plan, bit for bit", turns == 9ul * TEST_TURNS && turns_different == 0);
	/* where the host takes no code (another processor, no memory to run) no
	   block runs so, and the test says it */
	test_check(code1[1] ? "random programs run in blocks of 1 to 16 vertices by their own code and by the loops over "
		"the plan: each vertex the same from both, bit for bit, no program refused, a program loaded again found" :
		"this host runs no code of the programs' own: every block by the loops over the plan",
		code_different == 0 && code1[3] == code0[3] &&
		(code1[1] ? code1[0] - code0[0] == groups1 - groups0 && code1[2] > code0[2] : code1[0] == 0));
	test_check("random programs run in blocks of 1 to 16 vertices by the rows and by round 365's runner (since round "
		"367 some constants changed between blocks of one program): each vertex the same from both, bit for bit, and "
		"the words' interpreter's",
		row_lanes > 0 && checked4 - checked3 == 3 * row_lanes && different4 == different3 && row_different == 0 &&
		rows1 - rows0 == 2 * (groups1 - groups0) && rows1 > rows0 && plans1 > plans0 && constants_changed > 0);
	test_check("random programs run in blocks of 1 to 16 vertices (groups of four): each vertex the words' "
		"interpreter's and the four-lane run's, bit for bit",
		block_lanes > 0 && checked3 - checked2 == 2 * block_lanes && different3 == different2 &&
		block_different == 0);
	test_check("random programs run four vertices at once (every vector and scalar operation, NaNs and infinities "
		"among the values): each vertex the words' interpreter's, bit for bit",
		lanes1 - lanes0 > 0 && checked1 - checked0 == lanes1 - lanes0 && different1 == different0);
	test_check("the four-lane runs did their reciprocals and square roots on all lanes at once and the other "
		"scalar operations lane by lane", wide > 0 && lane_steps > 0);
	test_check("random programs run one vertex at a time: each vertex the words' interpreter's, bit for bit",
		checked2 - checked1 == (unsigned long)(TEST_PROGRAMS / 4 * TEST_ROUNDS) && different2 == different1);
	printf("random programs %d (%lu refused), vertices four at once %lu in %lu runs, alone %lu, compared %lu, "
		"different %lu; scalar steps on all lanes %lu, lane by lane %lu; blocks (round 365) %lu vertices in %lu "
		"runs with their four-lane runs, compared with the words' interpreter %lu and with the four-lane run %lu, "
		"different %lu and %lu; rows (round 366) %lu vertices in %lu blocks, each block by round 365's runner too "
		"(%lu blocks), %lu plans, compared with it %lu and with the words' interpreter %lu, different %lu and %lu; "
		"constants changed between blocks %lu; the programs' own code (round 368) %lu blocks, %lu programs written, "
		"%lu found again, %lu refused, vertices different from the loops' %lu; "
		"programs loaded in turn %lu blocks, different %lu\n",
		TEST_PROGRAMS, refused, lanes1 - lanes0,
		runs1 - runs0, checked2 - checked1, checked2 - checked0, different2 - different0, wide, lane_steps,
		block_lanes, blocks1 - blocks0, checked3 - checked2, block_lanes, different3 - different2, block_different,
		row_lanes, rows1 - rows0, groups1 - groups0, plans1 - plans0, row_lanes, checked4 - checked3, row_different,
		different4 - different3, constants_changed, code1[0], code1[1], code1[2], code1[3], code_different,
		turns, turns_different);
	printf("done %d failures\n", test_failures);
	return test_failures ? 1 : 0;
}
