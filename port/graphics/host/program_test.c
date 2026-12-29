/* port/graphics/host/program_test.c checks that the ways of running a whole vertex program in graphics_program.c
   give the same bits. Start at main for the test groups. In test_rows, the same inputs run through the
   plan loops, through generated code when available and one vertex at a time.

   A block of vertices runs in rows. A row holds one component of one register for every vertex of the
   block. The row plan says which rows each instruction reads and writes. The plan loops interpret this
   plan (graphics_program_rows.c). Generated code is compiled from it (graphics_program_code.c). The
   setting HALO2_PORT_VERTEX_PLAN means another plan, the decoded instructions (graphics_program.c).

   The test sets HALO2_PORT_VERTEX_PLAN=check so the stage compares each vertex with the interpreter
   that reads the instruction words. The random tests also compare groups of four with blocks of 1 to
   16 vertices. All these paths could share a mistake. For that reason, test_known checks programs
   written by hand against results from public descriptions of vertex programs. */

#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../graphics.h"

#define TEST_NAME "program"
#include "host_test.h"

/* One header word followed by four words per instruction. */
enum
{
	TEST_MAX_INSTRUCTIONS = 32,
	TEST_INSTRUCTION_WORDS = 4,
	TEST_PROGRAM_WORDS = 1 + TEST_INSTRUCTION_WORDS * TEST_MAX_INSTRUCTIONS
};

#define TEST_PROGRAM_SEED 88172645463325252ull
#define TEST_PROGRAMS 4000               /* random programs (the seeds are fixed: every run has the same) */
#define TEST_ROUNDS 4                    /* the runs of each, on other vertices */
#define TEST_TURNS 500                   /* threes of programs loaded in turn (test_turns) */

/* 1 while random_value gives everyday numbers alone, -10 to 10. With the others most results soon are NaN,
   which can hide an earlier difference if both results have the same bits. */
static int test_plain;

/* a random value: an everyday number ten times in sixteen, else any bits at all, an infinity, NaN, or one that a
   rule turns on (a zero of either sign, 1, a tiny or a large one) */
static float random_value(void)
{
	static float const special[] = { 0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 2.0f, 1e-40f, -1e-40f, 1e30f, -1e30f,
		127.99f, -128.5f, 5.0e-20f, 2.0e19f };
	float f;
	DWORD w;
	switch (test_plain ? 15 : test_next() % 16)
	{
	case 0:
		/* any bits, NaNs of either sign among them */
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

/* ---- programs written by hand ---- */

/* the operations they use, by the numbers an instruction has for them: one of the vector ones and one of the scalar */
enum { MOVE = 1, MULTIPLY = 2, MULTIPLY_ADD = 4, DOT_3 = 5, DOT_3_ADD = 6, DOT_4 = 7, LARGER = 10 };
enum { SCALAR_MOVE = 1, RECIPROCAL = 2, INVERSE_ROOT = 4, POWER_OF_TWO = 5, LOGARITHM = 6, LIGHTING = 7 };

enum
{
	INSTRUCTION_COUNT_SHIFT = 16,  /* program header */
	VECTOR_OP_SHIFT = 21,          /* second instruction word */
	RESULT_SHIFT = 20,             /* fourth instruction word, as are the rest below */
	OUTPUT_MASK_SHIFT = 12,
	OUTPUT_TO_REGISTER = 1u << 11, /* Clear for a write to a constant. */
	OUTPUT_SHIFT = 3,
	LAST_INSTRUCTION = 1u
};

/* An operand names a temporary register, an input or a constant. The instruction gives the constant
   number separately. The swizzle selects a source component for each result component. Read its four
   pairs of bits from high to low for x, y, z and w. Each pair selects x, y, z or w with 0, 1, 2 or 3. */
enum { TEMPORARY = 1, INPUT = 2, CONSTANT = 3 };
enum { AS_IT_IS = 0x1b, ALL_X = 0x00, ALL_Y = 0x55, ALL_W = 0xff, XZXZ = 0x22 };
struct test_operand
{
	DWORD kind, number, swizzle;
};

static struct test_operand const none = { 0, 0, AS_IT_IS };
static struct test_operand const v0 = { INPUT, 0, AS_IT_IS }, v0x = { INPUT, 0, ALL_X };
static struct test_operand const r2 = { TEMPORARY, 2, AS_IT_IS }, r2x = { TEMPORARY, 2, ALL_X };
static struct test_operand const constant_operand = { CONSTANT, 0, AS_IT_IS };

struct test_instruction
{
	DWORD vector_op, scalar_op, constant;
	struct test_operand a, b, c;
	DWORD result, vector_mask, scalar_mask;
	DWORD output, output_mask, from_scalar, flags;
};

/* Return a pointer to the four words of instruction index, counting from zero after the header. */
static DWORD *get_instruction_words(DWORD *words, DWORD index)
{
	return &words[1 + TEST_INSTRUCTION_WORDS * index];
}

/* Pack one instruction into the four words that graphics_program.c decodes.
   The vector operation takes A, B and C. The scalar operation takes C.
   All input operands must name the same register because the instruction has one input number.
   The vector result goes to temporary RESULT. The scalar result goes there too unless a vector
   operation runs with it, in which case the scalar result goes to temporary 1.
   FROM_SCALAR selects which result goes to the output: 1 the scalar one, 0 the vector one.
   In a mask, 8 selects x and 1 selects w.
   FLAGS fills the two lowest bits of the last word. 1 marks the last instruction. 2 adds the address
   register to the constant number. test_known marks the last instruction itself. */
static void pack_instruction(DWORD *words, DWORD index, struct test_instruction op)
{
	DWORD *w = get_instruction_words(words, index);
	/* An unused operand still carries the identity swizzle. */
	struct test_operand const a = op.a.kind ? op.a : none;
	struct test_operand const b = op.b.kind ? op.b : none;
	struct test_operand const c = op.c.kind ? op.c : none;
	DWORD const input = a.kind == INPUT ? a.number : b.kind == INPUT ? b.number : c.kind == INPUT ? c.number : 0;
	w[0] = 0;
	w[1] = (op.scalar_op << 25) | (op.vector_op << VECTOR_OP_SHIFT) | (op.constant << 13) | (input << 9) | a.swizzle;
	w[2] = ((a.kind == TEMPORARY ? a.number : 0) << 28) | (a.kind << 26) | (b.swizzle << 17) |
		((b.kind == TEMPORARY ? b.number : 0) << 13) | (b.kind << 11) | (c.swizzle << 2) |
		((c.kind == TEMPORARY ? c.number : 0) >> 2);
	w[3] = ((c.kind == TEMPORARY ? c.number & 3 : 0) << 30) | (c.kind << 28) |
		(op.vector_mask << 24) | (op.result << RESULT_SHIFT) | (op.scalar_mask << 16) |
		(op.output_mask << OUTPUT_MASK_SHIFT) | OUTPUT_TO_REGISTER | (op.output << OUTPUT_SHIFT) |
		(op.from_scalar << 2) | op.flags;
}

/* Tests the program on one vertex, four vertices and full blocks with generated code disabled and then enabled
   for the blocks. Returns 1 if block execution is available and every vertex has the expected position.
   STEPS starts with a spare header word followed by COUNT instructions. Each vertex gets the same inputs. */
static int test_known(DWORD const *steps, DWORD count, float const input[2][4], float const expected[4])
{
	static DWORD words[TEST_PROGRAM_WORDS];
	static float inputs[PORT_PROGRAM_BLOCK][PORT_VERTEX_REGISTERS][4];
	static struct port_vertex_out outs[PORT_PROGRAM_BLOCK];
	float const (*in[PORT_PROGRAM_BLOCK])[4];
	struct port_vertex_out *out[PORT_PROGRAM_BLOCK];
	int way, l, good = 1;
	memcpy(words, steps, (1 + TEST_INSTRUCTION_WORDS * count) * sizeof(words[0]));
	words[0] = count << INSTRUCTION_COUNT_SHIFT;
	words[TEST_INSTRUCTION_WORDS * count] |= LAST_INSTRUCTION;
	port_program_load(words, 0);
	port_program_select(0);
	for (l = 0; l < PORT_PROGRAM_BLOCK; l++)
	{
		memset(inputs[l], 0, sizeof(inputs[l]));
		memcpy(inputs[l], input, 2 * sizeof(input[0]));
		in[l] = (float const (*)[4])inputs[l];
		out[l] = &outs[l];
	}
	for (way = 0; way < 4; way++)
	{
		int const n = way == 0 ? 1 : way == 1 ? 4 : PORT_PROGRAM_BLOCK;
		memset(outs, 0, sizeof(outs));
		port_program_code_choose(way == 3);
		if (way && !port_program_four_ready())
			return 0;
		if (way == 0)
			port_program_run(in[0], out[0]);
		else if (way == 1)
			port_program_run_four(in, out, n);
		else
			port_program_run_block(in, out, n);
		for (l = 0; l < n; l++)
			if (memcmp(&outs[l].x, expected, 4 * sizeof(float)) != 0)
			{
				printf("known way %d vertex %d: %g %g %g %g\n", way, l, outs[l].x, outs[l].y, outs[l].z, outs[l].w);
				good = 0;
				break;
			}
	}
	port_program_code_choose(1);
	return good;
}

/* Checks writes to the position through output 0, through temporary 12 and through both.
   The two are one register. */
static void test_known_positions(void)
{
	static DWORD words[TEST_PROGRAM_WORDS];
	static float const input[2][4] = { { 3.0f, 5.0f, 7.0f, 4.0f }, { 11.0f, 13.0f, 17.0f, 19.0f } };
	struct test_operand const v1 = { INPUT, 1, AS_IT_IS };
	struct test_operand const v0w = { INPUT, 0, ALL_W };
	struct test_operand const r1w = { TEMPORARY, 1, ALL_W };
	struct test_operand const position = { TEMPORARY, 12, AS_IT_IS };
	/* a vector operation that writes output 0 alone, paired with a
	   reciprocal (which goes to temporary 1 whatever temporary the
	   instruction names, here 12): the position stands */
	pack_instruction(words, 0, (struct test_instruction){
		.vector_op = MOVE, .a = v1, .result = 2, .vector_mask = 0xf
	});
	pack_instruction(words, 1, (struct test_instruction){
		.vector_op = MOVE, .scalar_op = RECIPROCAL, .a = v0, .c = v0w, .result = 12, .scalar_mask = 0x1,
		.output_mask = 0xf
	});
	{
		static float const expected[4] = { 3.0f, 5.0f, 7.0f, 4.0f };
		test_check("an output 0 written by a vector operation stands where the reciprocal paired with it names "
			"temporary 12 (it goes to temporary 1), in every way a vertex runs", test_known(words, 2, input, expected));
	}
	/* and the reciprocal is in temporary 1: the position times it */
	pack_instruction(words, 2, (struct test_instruction){
		.vector_op = MULTIPLY, .a = position, .b = r1w, .output_mask = 0xf
	});
	{
		static float const expected[4] = { 0.75f, 1.25f, 1.75f, 1.0f };
		test_check("the paired reciprocal is in temporary 1, and temporary 12 reads the position written to output 0",
			test_known(words, 3, input, expected));
	}
	/* one instruction writing the first three parts through temporary 12
	   and the last through output 0 */
	pack_instruction(words, 1, (struct test_instruction){
		.vector_op = MOVE, .a = r2, .result = 12, .vector_mask = 0xe, .output_mask = 0x1
	});
	{
		static float const expected[4] = { 11.0f, 13.0f, 17.0f, 19.0f };
		test_check("an instruction that writes three parts of the position through temporary 12 and the fourth "
			"through output 0 writes all four", test_known(words, 2, input, expected));
	}
	/* parts of it alone: the others keep what an earlier one wrote */
	pack_instruction(words, 1, (struct test_instruction){
		.vector_op = MOVE, .a = v0, .output_mask = 0xf
	});
	pack_instruction(words, 2, (struct test_instruction){
		.vector_op = MOVE, .a = r2, .result = 12, .vector_mask = 0x8
	});
	{
		static float const expected[4] = { 11.0f, 5.0f, 7.0f, 4.0f };
		test_check("a write to one part of temporary 12 keeps the others of the position",
			test_known(words, 3, input, expected));
	}
	/* the scalar result to output 0's x, the vector one to temporary 12's x and y */
	pack_instruction(words, 1, (struct test_instruction){
		.vector_op = MOVE, .scalar_op = SCALAR_MOVE, .a = r2, .c = v0, .result = 12, .vector_mask = 0xc,
		.output_mask = 0x8, .from_scalar = 1
	});
	{
		static float const expected[4] = { 3.0f, 13.0f, 0.0f, 1.0f };
		test_check("a scalar result written to output 0 stands beside a vector one written to temporary 12",
			test_known(words, 2, input, expected));
	}
}

/* The zero x and z components must give zero products even with infinity or NaN in constant 20. */
static float const product_input[2][4] = { { 0.0f, 2.0f, 0.0f, 3.0f }, { 5.0f, -7.0f, 11.0f, 13.0f } };

/* Check multiplication, multiply-add and all three dot products against the console's zero rule. */
static void test_products_and_dots(DWORD *words, int use_nan)
{
	/* The first three products sum to 1. DOT_3_ADD adds the constant's w (2),
	   while DOT_4 adds the fourth product (3 times 2). */
	static struct { DWORD operation; float result; } const dots[] = {
		{ DOT_3, 1.0f }, { DOT_3_ADD, 3.0f }, { DOT_4, 7.0f }
	};
	unsigned i;
	int good;
	/* the product: (0 x ?, 2 x 0.5, 0 x infinity, 3 x 2) */
	pack_instruction(words, 0, (struct test_instruction){
		.vector_op = MULTIPLY, .constant = 20, .a = v0, .b = constant_operand, .output_mask = 0xf
	});
	{
		static float const expected[4] = { 0.0f, 1.0f, 0.0f, 6.0f };
		good = test_known(words, 1, product_input, expected);
	}
	/* with v0 added (an instruction reads one input register) */
	pack_instruction(words, 0, (struct test_instruction){
		.vector_op = MULTIPLY_ADD, .constant = 20, .a = v0, .b = constant_operand, .c = v0,
		.output_mask = 0xf
	});
	{
		static float const expected[4] = { 0.0f, 3.0f, 0.0f, 9.0f };
		good = test_known(words, 1, product_input, expected) && good;
	}
	/* Each dot product writes the same value to all four components. */
	for (i = 0; i < sizeof(dots) / sizeof(dots[0]); i++)
	{
		float const value = dots[i].result;
		float const expected[4] = { value, value, value, value };
		pack_instruction(words, 0, (struct test_instruction){
			.vector_op = dots[i].operation, .constant = 20, .a = v0, .b = constant_operand, .output_mask = 0xf
		});
		good = test_known(words, 1, product_input, expected) && good;
	}
	test_check(use_nan ? "0 times a NaN is 0, in the product, the product with a sum and the three dot products" :
		"0 times an infinity is 0, in the product, the product with a sum and the three dot products", good);
}

/* Check the product through three operations that could hide a NaN. */
static void test_hidden_products(DWORD *words, int use_nan)
{
	struct test_operand const v0y = { INPUT, 0, ALL_Y };
	int good;
	/* The maximum of a zero product and -3 is 0. A NaN gives -3 instead.
	   The power operation reads the product's x component. It is zero,
	   so 2 raised to that power is 1. */
	pack_instruction(words, 0, (struct test_instruction){
		.vector_op = MULTIPLY, .constant = 20, .a = v0, .b = constant_operand,
		.result = 2, .vector_mask = 0xf
	});
	pack_instruction(words, 1, (struct test_instruction){
		.vector_op = LARGER, .constant = 21, .a = r2, .b = constant_operand, .output_mask = 0xf
	});
	{
		static float const expected[4] = { 0.0f, 1.0f, 0.0f, 6.0f };
		good = test_known(words, 2, product_input, expected);
	}
	pack_instruction(words, 1, (struct test_instruction){
		.scalar_op = POWER_OF_TWO, .c = r2x, .output_mask = 0xf, .from_scalar = 1
	});
	{
		static float const expected[4] = { 1.0f, 0.0f, 1.0f, 1.0f };
		good = test_known(words, 2, product_input, expected) && good;
	}
	test_check(use_nan ? "and it is 0 to a maximum and to a power of two after it, which hide a NaN" :
		"an infinity's product is 0 to a maximum and to a power of two after it, which hide a NaN", good);
	/* the product with 2 added, (2, 3, 2, 8), to the lighting
	   operation, which answers a NaN with 0: (1, 2, 3 to the power
	   8, 1). Constant 20's z first takes the value of its x. When that
	   is a NaN, no zero meets an infinity, so the product does not set
	   the processor's invalid flag. Generated code must then find the
	   NaN by its own check (port_row_code_run). */
	pack_instruction(words, 0, (struct test_instruction){
		.vector_op = MULTIPLY_ADD, .constant = 20, .a = v0, .b = constant_operand, .c = v0y,
		.result = 2, .vector_mask = 0xf
	});
	pack_instruction(words, 1, (struct test_instruction){
		.scalar_op = LIGHTING, .c = r2, .output_mask = 0xf, .from_scalar = 1
	});
	port_graphics.vertex_constants[20][2] = port_graphics.vertex_constants[20][0];
	{
		static float const expected[4] = { 1.0f, 2.0f, 6561.0f, 1.0f };
		test_check(use_nan ? "what is added to 0 times a NaN goes on to the lighting operation, which hides a NaN" :
			"what is added to 0 times an infinity goes on to the lighting operation", test_known(words, 2, product_input,
			expected));
	}
}

/* Normalizing a zero vector multiplies each zero by the infinite reciprocal of its length. */
static void test_normalize_zero(DWORD *words)
{
	struct test_operand const v0xzxz = { INPUT, 0, XZXZ };
	struct test_operand const r1 = { TEMPORARY, 1, AS_IT_IS };
	pack_instruction(words, 0, (struct test_instruction){
		.vector_op = DOT_3, .a = v0xzxz, .b = v0xzxz, .result = 2, .vector_mask = 0xf
	});
	pack_instruction(words, 1, (struct test_instruction){
		.scalar_op = INVERSE_ROOT, .c = r2x, .result = 1, .scalar_mask = 0xf
	});
	pack_instruction(words, 2, (struct test_instruction){
		.vector_op = MULTIPLY, .a = v0xzxz, .b = r1, .output_mask = 0xf
	});
	{
		static float const expected[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
		test_check("a vector of no length made a unit vector is no length, not a NaN",
			test_known(words, 3, product_input, expected));
	}
}

/* Run each product check first with negative infinity and then with NaN in constant 20's x component. */
static void test_known_products(void)
{
	static DWORD words[TEST_PROGRAM_WORDS];
	static float const twenty[4] = { 0.0f, 0.5f, INFINITY, 2.0f }, below[4] = { -3.0f, -3.0f, -3.0f, -3.0f };
	int use_nan;
	for (use_nan = 0; use_nan <= 1; use_nan++)
	{
		memcpy(port_graphics.vertex_constants[20], twenty, sizeof(twenty));
		memcpy(port_graphics.vertex_constants[21], below, sizeof(below));
		port_graphics.vertex_constants[20][0] = use_nan ? NAN : -INFINITY;
		test_products_and_dots(words, use_nan);
		test_hidden_products(words, use_nan);
	}
	test_normalize_zero(words);
}

/* ---- random programs ---- */

/* a value for every constant */
static void fill_random_constants(void)
{
	int k, l;
	for (k = 0; k < PORT_VERTEX_CONSTANTS; k++)
		for (l = 0; l < 4; l++)
			port_graphics.vertex_constants[k][l] = random_value();
}

/* a value for every input register of so many vertices */
static void fill_random_inputs(float inputs[][PORT_VERTEX_REGISTERS][4], int vertices)
{
	int v, k, l;
	for (v = 0; v < vertices; v++)
		for (k = 0; k < PORT_VERTEX_REGISTERS; k++)
			for (l = 0; l < 4; l++)
				inputs[v][k][l] = random_value();
}

/* a program of 1 to MOST random instructions: every vector operation the stage knows (0 to 13), every scalar one (0 to
   7), and random operands, swizzles, negations, temporaries, masks and constants, some of them by the address register.
   An output goes to a register, never a constant. CLEAR_SOME_OUTPUT_MASKS clears one mask in three.
   TARGET_POSITION_SOMETIMES directs some writes to the position (temporary 12 or output 0). */
enum { CLEAR_SOME_OUTPUT_MASKS = 1, TARGET_POSITION_SOMETIMES = 2 };
static void make_random_words(DWORD *words, DWORD most, int options)
{
	DWORD const count = 1 + test_next() % most;
	DWORD i;
	words[0] = count << INSTRUCTION_COUNT_SHIFT;
	for (i = 0; i < count; i++)
	{
		DWORD *w = get_instruction_words(words, i);
		DWORD const vector_op = test_next() % 14;
		w[0] = 0;
		w[1] = (test_next() & 0x0fffffffu & ~(0xfu << VECTOR_OP_SHIFT)) | (vector_op << VECTOR_OP_SHIFT);
		w[2] = test_next();
		w[3] = (test_next() & ~(DWORD)LAST_INSTRUCTION) | OUTPUT_TO_REGISTER;
		if ((options & CLEAR_SOME_OUTPUT_MASKS) && test_next() % 3 == 0)
			w[3] &= ~(0xfu << OUTPUT_MASK_SHIFT);
		if ((options & TARGET_POSITION_SOMETIMES) && test_next() % 5 == 0)
			w[3] = (w[3] & ~(0xfu << RESULT_SHIFT)) | (12u << RESULT_SHIFT);
		if ((options & TARGET_POSITION_SOMETIMES) && test_next() % 6 == 0)
			w[3] &= ~(0xffu << OUTPUT_SHIFT);
		if (i == count - 1)
			w[3] |= LAST_INSTRUCTION;
	}
}

/* Generates a random program of up to MOST instructions with the requested options.
   Loads it at address 0 and selects it for execution. */
static void load_random_program(DWORD most, int options)
{
	static DWORD words[TEST_PROGRAM_WORDS];
	make_random_words(words, most, options);
	port_program_load(words, 0);
	port_program_select(0);
}

/* The inputs and output of each vertex in a block. */
struct test_block
{
	float const (*in[PORT_PROGRAM_BLOCK])[4];
	struct port_vertex_out *out[PORT_PROGRAM_BLOCK];
};

/* Pad the last group to four vertices using lane 0 for input and spare for output. */
static void set_block_vertices(struct test_block *b, float inputs[][PORT_VERTEX_REGISTERS][4], struct port_vertex_out *outs,
	struct port_vertex_out *spare, int n)
{
	int const lanes = (n + 3) & ~3;
	int l;
	for (l = 0; l < lanes; l++)
	{
		b->in[l] = (float const (*)[4])inputs[l < n ? l : 0];
		b->out[l] = l < n ? &outs[l] : spare;
	}
}

/* the vertices the stage's own check (HALO2_PORT_VERTEX_PLAN=check) held
   against the words' interpreter since the call before, and those that differed */
static void read_check_counts(unsigned long *checked, unsigned long *different)
{
	static unsigned long checked_before, different_before;
	unsigned long checked_now, different_now;
	port_program_check_counts(&checked_now, &different_now);
	*checked = checked_now - checked_before;
	*different = different_now - different_before;
	checked_before = checked_now;
	different_before = different_now;
}

/* Check that each vertex in a four-lane run matches the interpreter
   bit for bit. Check that the plans include both scalar steps that run
   on all four lanes at once and steps that run one lane at a time.
   The counts do not identify the operations. Some powers and logarithms
   count as wide steps when the program skips the full result in z. */
static void test_fours(void)
{
	static float inputs[4][PORT_VERTEX_REGISTERS][4];
	unsigned long checked, different, runs0, lanes0, runs, lanes, wide, lane_steps, refused = 0;
	int p, round;
	test_state = TEST_PROGRAM_SEED;
	port_program_four_counts(&runs0, &lanes0);
	read_check_counts(&checked, &different);
	for (p = 0; p < TEST_PROGRAMS; p++)
	{
		load_random_program(24, CLEAR_SOME_OUTPUT_MASKS);
		fill_random_constants();
		if (!port_program_four_ready())
		{
			refused++;
			continue;
		}
		for (round = 0; round < TEST_ROUNDS; round++)
		{
			struct port_vertex_out outs[4], spare;
			struct test_block b;
			int n;
			fill_random_inputs(inputs, 4);
			n = 1 + (int)(test_next() % 4);
			set_block_vertices(&b, inputs, outs, &spare, n);
			port_program_run_four(b.in, b.out, n);
		}
	}
	read_check_counts(&checked, &different);
	port_program_four_counts(&runs, &lanes);
	port_program_wide_counts(&wide, &lane_steps);
	runs -= runs0;
	lanes -= lanes0;
	test_check("random programs run four vertices at once (every vector and scalar operation, NaNs and infinities "
		"among the values): each vertex the words' interpreter's, bit for bit",
		lanes > 0 && checked == lanes && different == 0);
	test_check("the four-lane runs did some of their scalar operations on all lanes at once and some lane by lane",
		wide > 0 && lane_steps > 0);
	printf("random programs %d (%lu refused), four vertices at once: %lu in %lu runs, different %lu; scalar steps on "
		"all lanes %lu, lane by lane %lu\n", TEST_PROGRAMS, refused, lanes, runs, different, wide, lane_steps);
}

/* Check that the interpreter compares every vertex run individually
   and that all results match bit for bit. */
static void test_alone(void)
{
	static float inputs[1][PORT_VERTEX_REGISTERS][4];
	unsigned long checked, different;
	int p, round;
	test_state = TEST_PROGRAM_SEED ^ 0x5bd1e995u;
	for (p = 0; p < TEST_PROGRAMS / 4; p++)
	{
		load_random_program(24, 0);
		fill_random_constants();
		for (round = 0; round < TEST_ROUNDS; round++)
		{
			struct port_vertex_out out;
			fill_random_inputs(inputs, 1);
			port_program_run((float const (*)[4])inputs[0], &out);
		}
	}
	read_check_counts(&checked, &different);
	test_check("random programs run one vertex at a time: each vertex the words' interpreter's, bit for bit",
		checked == (unsigned long)(TEST_PROGRAMS / 4 * TEST_ROUNDS) && different == 0);
	printf("random programs %d, a vertex at a time: %lu, different %lu\n", TEST_PROGRAMS / 4, checked, different);
}

/* blocks of 1 to 16 vertices, in groups of four: each vertex the words'
   interpreter's (the stage's check) and the same as four at a time */
static void test_blocks(void)
{
	static float inputs[PORT_PROGRAM_BLOCK][PORT_VERTEX_REGISTERS][4];
	static struct port_vertex_out block_outs[PORT_PROGRAM_BLOCK], four_outs[PORT_PROGRAM_BLOCK], spare;
	unsigned long checked, different, vertices = 0, fours_different = 0, blocks = port_program_block_count();
	int p, round, l, g;
	test_state = TEST_PROGRAM_SEED ^ 0x2545f491u;
	for (p = 0; p < TEST_PROGRAMS / 2; p++)
	{
		load_random_program(24, CLEAR_SOME_OUTPUT_MASKS);
		fill_random_constants();
		for (round = 0; round < TEST_ROUNDS && port_program_four_ready(); round++)
		{
			int const n = 1 + (int)(test_next() % PORT_PROGRAM_BLOCK);
			struct test_block b;
			memset(block_outs, 0, sizeof(block_outs));
			memset(four_outs, 0, sizeof(four_outs));
			fill_random_inputs(inputs, PORT_PROGRAM_BLOCK);
			set_block_vertices(&b, inputs, block_outs, &spare, n);
			port_program_run_block(b.in, b.out, n);
			vertices += (unsigned long)n;
			for (g = 0; g < n; g += 4)
			{
				int const m = n - g < 4 ? n - g : 4;
				set_block_vertices(&b, inputs + g, four_outs + g, &spare, m);
				port_program_run_four(b.in, b.out, m);
			}
			for (l = 0; l < n; l++)
				fours_different += memcmp(&block_outs[l], &four_outs[l], sizeof(block_outs[l])) != 0;
		}
	}
	read_check_counts(&checked, &different);
	test_check("random programs run in blocks of 1 to 16 vertices (groups of four): each vertex the words' "
		"interpreter's and the four-lane run's, bit for bit",
		vertices > 0 && checked == 2 * vertices && different == 0 && fours_different == 0);
	printf("random programs %d, in blocks: %lu vertices in %lu runs with their four-lane runs, different from the "
		"words' interpreter %lu, from the four-lane run %lu\n", TEST_PROGRAMS / 2, vertices,
		port_program_block_count() - blocks, different, fours_different);
}

/* Assigns a value to one component of a random constant. Half the time it draws a random
   value, which can equal the old one. Otherwise it reverses the sign of a zero or sets
   any other value to zero.
   test_rows calls this between two blocks of the same program. If the program uses the
   new value, the comparison can catch a row that still holds the old one. */
static void assign_random_constant(void)
{
	DWORD const which = test_next();
	float *cell = &port_graphics.vertex_constants[which % PORT_VERTEX_CONSTANTS][(which >> 16) & 3];
	if (which & 0x8000u)
		*cell = random_value();
	else
		*cell = *cell == 0.0f ? -*cell : 0.0f;
}

/* what port_program_code_counts counts: blocks run by the programs' own code; programs written, found again in the
   cache, and refused; blocks compared with the loops, and those that differed */
enum { CODE_RUN, CODE_WRITTEN, CODE_FOUND, CODE_REFUSED, CODE_COMPARED, CODE_DIFFERENT, CODE_COUNTS };

struct row_outputs
{
	struct port_vertex_out rows[PORT_PROGRAM_BLOCK], code[PORT_PROGRAM_BLOCK], alone[PORT_PROGRAM_BLOCK];
};

struct row_totals
{
	unsigned long vertices, blocks, row_different, code_different, constant_assignments;
};

/* The stage's counts since the start: blocks run, row plans made, blocks that generated code
   gave back to the loops (again), and what port_program_code_counts counts (code). */
struct row_counts
{
	unsigned long blocks, plans, again, code[CODE_COUNTS];
};

/* Run the same inputs through the plan loops, the generated code when available and one vertex at a time. */
static void run_row_block(struct row_outputs *out, int n)
{
	static float inputs[PORT_PROGRAM_BLOCK][PORT_VERTEX_REGISTERS][4];
	static struct port_vertex_out spare;
	struct test_block b;
	int l;
	memset(out, 0, sizeof(*out));
	fill_random_inputs(inputs, PORT_PROGRAM_BLOCK);
	set_block_vertices(&b, inputs, out->rows, &spare, n);
	port_program_code_choose(0);
	port_program_run_block(b.in, b.out, n);
	set_block_vertices(&b, inputs, out->code, &spare, n);
	port_program_code_choose(1);
	port_program_run_block(b.in, b.out, n);
	for (l = 0; l < n; l++)
		port_program_run(b.in[l], &out->alone[l]);
}

/* Compare each real vertex with the loop result, ignoring padding lanes. */
static void compare_row_outputs(struct row_outputs const *out, int n, struct row_totals *totals)
{
	int l;
	totals->blocks++;
	totals->vertices += (unsigned long)n;
	for (l = 0; l < n; l++)
	{
		totals->row_different += memcmp(&out->rows[l], &out->alone[l], sizeof(out->rows[l])) != 0;
		totals->code_different += memcmp(&out->code[l], &out->rows[l], sizeof(out->code[l])) != 0;
	}
}

/* Take a snapshot of the vertex stage's cumulative block and generated code counts. */
static struct row_counts read_row_counts(void)
{
	struct row_counts counts;
	counts.blocks = port_program_block_count();
	counts.plans = port_program_row_plan_count();
	counts.again = port_program_code_again_count();
	port_program_code_counts(counts.code);
	return counts;
}

/* Check which paths ran and how often, including retries through the loops. */
static void check_row_counts(struct row_counts const *before, struct row_totals const *totals)
{
	struct row_counts const after = read_row_counts();
	unsigned long const *code = after.code;
	unsigned long const code_runs = code[CODE_RUN] - before->code[CODE_RUN];
	unsigned long const again = after.again - before->again;
	unsigned long const blocks_run = after.blocks - before->blocks;
	unsigned long const plans = after.plans - before->plans;
	int const same_without_refusals = totals->code_different == 0 && code[CODE_REFUSED] == before->code[CODE_REFUSED];
	unsigned long checked, different;
	read_check_counts(&checked, &different);
#if defined(__aarch64__)
	/* a silent fallback to the loops would pass the comparisons */
	test_check("ARM64 checked every initial block and used generated code for the random plans",
		before->code[CODE_COMPARED] == before->blocks && before->blocks && !code[CODE_DIFFERENT] &&
		code[CODE_WRITTEN] > before->code[CODE_WRITTEN] && again > 0);
#endif
	/* where the host takes no code (another processor, no memory to run) no
	   block runs so, and the test says it */
	if (code[CODE_WRITTEN])
		test_check("random programs run in blocks of 1 to 16 vertices by their own code and by the loops over "
			"the plan: each vertex the same from both, bit for bit, no program refused, a program loaded again found, and "
			"of many blocks the code's own result taken",
			same_without_refusals && code_runs == totals->blocks && code[CODE_FOUND] > before->code[CODE_FOUND] &&
			code_runs - again > totals->blocks / 4);
	else
		test_check("this host runs no code of the programs' own: every block by the loops over the plan",
			same_without_refusals && code[CODE_RUN] == 0);
	test_check("random programs run in blocks of 1 to 16 vertices by the rows and one at a time "
		"(some constants changed between blocks of one program): each vertex the same both ways, bit for bit, and "
		"the words' interpreter's",
		totals->vertices > 0 && checked == 3 * totals->vertices && different == 0 && totals->row_different == 0 &&
		blocks_run == 2 * totals->blocks && blocks_run > 0 && plans > 0 && totals->constant_assignments > 0);
	printf("random programs %d, by rows: %lu vertices in %lu blocks, %lu plans, different from each vertex alone %lu, "
		"from the words' interpreter %lu; constants changed between blocks %lu; the programs' own code: %lu blocks, "
		"%lu programs written, %lu found again, %lu refused, vertices different %lu, blocks the loops ran again %lu\n",
		TEST_PROGRAMS / 2, totals->vertices, blocks_run, plans, totals->row_different, different, totals->constant_assignments,
		code_runs, code[CODE_WRITTEN] - before->code[CODE_WRITTEN], code[CODE_FOUND] - before->code[CODE_FOUND],
		code[CODE_REFUSED] - before->code[CODE_REFUSED], totals->code_different, again);
}

/* Exercise blocks of 1 to 16 vertices, assigning a constant between some runs of the same program. */
static void test_rows(void)
{
	static struct row_outputs out;
	struct row_totals totals = { 0 };
	struct row_counts const before = read_row_counts();
	int p, round;
	test_state = TEST_PROGRAM_SEED ^ 0x6a09e667u;
	for (p = 0; p < TEST_PROGRAMS / 2; p++)
	{
		load_random_program(TEST_MAX_INSTRUCTIONS, CLEAR_SOME_OUTPUT_MASKS | TARGET_POSITION_SOMETIMES);
		test_plain = p & 1;
		fill_random_constants();
		for (round = 0; round < TEST_ROUNDS && port_program_four_ready(); round++)
		{
			int const n = 1 + (int)(test_next() % PORT_PROGRAM_BLOCK);
			if (round && test_next() % 3 == 0)
			{
				assign_random_constant();
				totals.constant_assignments++;
			}
			run_row_block(&out, n);
			compare_row_outputs(&out, n, &totals);
		}
	}
	test_plain = 0;
	check_row_counts(&before, &totals);
}

/* Check that three programs loaded in turn give the same results as their plan loops.
   When the cache finds a program again by its instruction words, it must also restore
   which rows the program initializes and which outputs it writes.
   Only the block results are checked here. All rounds can use the loops.
   check_row_counts checks cache hits separately when code is generated. */
static void test_turns(void)
{
	static float inputs[PORT_PROGRAM_BLOCK][PORT_VERTEX_REGISTERS][4];
	static DWORD words[3][TEST_PROGRAM_WORDS];
	static struct port_vertex_out first_outs[3][PORT_PROGRAM_BLOCK], outs[PORT_PROGRAM_BLOCK];
	unsigned long blocks = 0, different = 0;
	int p, t, way;
	for (p = 0; p < TEST_TURNS; p++)
	{
		fill_random_inputs(inputs, PORT_PROGRAM_BLOCK);
		for (t = 0; t < 3; t++)
			make_random_words(words[t], 8, 0);
		/* Run all three programs once through the loops. Repeat three
		   times with generated code enabled where available. */
		for (way = 0; way < 4; way++)
		{
			port_program_code_choose(way ? 1 : 0);
			for (t = 0; t < 3; t++)
			{
				struct test_block b;
				port_program_load(words[t], 0);
				port_program_select(0);
				if (!port_program_four_ready())
					continue;
				set_block_vertices(&b, inputs, way ? outs : first_outs[t], NULL, PORT_PROGRAM_BLOCK);
				port_program_run_block(b.in, b.out, PORT_PROGRAM_BLOCK);
				if (way)
				{
					blocks++;
					different += memcmp(outs, first_outs[t], sizeof(outs)) != 0;
				}
			}
		}
	}
	test_check("random programs loaded in turn, each again after the others ran: each block the same as by the loops "
		"over its plan, bit for bit", blocks == 9ul * TEST_TURNS && different == 0);
	printf("random programs %d, loaded in turn: %lu blocks, different %lu\n", 3 * TEST_TURNS, blocks, different);
}

/* Return true if all 16 vertices match their individual results bit for bit
   with generated code disabled and then enabled. Each number supplies the
   x component of the corresponding vertex's first input register. */
static int test_block_alone(float const numbers[PORT_PROGRAM_BLOCK])
{
	static float inputs[PORT_PROGRAM_BLOCK][PORT_VERTEX_REGISTERS][4];
	static struct port_vertex_out outs[PORT_PROGRAM_BLOCK], alone;
	struct test_block b;
	int l, way, same = 1;
	for (l = 0; l < PORT_PROGRAM_BLOCK; l++)
		inputs[l][0][0] = numbers[l];
	for (way = 0; way < 2; way++)
	{
		port_program_code_choose(way);
		set_block_vertices(&b, inputs, outs, NULL, PORT_PROGRAM_BLOCK);
		port_program_run_block(b.in, b.out, PORT_PROGRAM_BLOCK);
		for (l = 0; l < PORT_PROGRAM_BLOCK; l++)
		{
			port_program_run((float const (*)[4])inputs[l], &alone);
			same &= !memcmp(&alone, &outs[l], sizeof(alone));
		}
	}
	return same;
}

/* Tests the shortcut for powers of two and logarithms when the program skips the z component
   (port_row_exponent). The two masks select x, y and w or just x and w. The game uses these
   operations at each vertex of an invisible figure. A block avoids C library calls where it can
   and must match the library result for each vertex run alone. The inputs include random numbers
   and numbers near powers of two, where the library's logarithm can round up to an integer.

   The first NEAR_ALL inputs cover all 256 values of the float's exponent field, which starts
   at bit 23. With the sign and fraction bits clear, values 1 through 254 give powers of two.
   The endpoints give zero and positive infinity. For each starting pattern the test takes
   TEST_NEAR patterns before it and TEST_NEAR starting with it. Below zero the unsigned bits
   wrap around to NaN patterns. Then come 200000 random bit patterns. For the power operation
   the test replaces every second input in both groups with a random number from -150 to 150. */
#define TEST_NEAR 300
static void test_exponents(void)
{
	static struct { DWORD operation, mask; } const kinds[] = {
		{ POWER_OF_TWO, 0xd }, { POWER_OF_TWO, 0x9 }, { LOGARITHM, 0xd }, { LOGARITHM, 0x9 }
	};
	static DWORD words[TEST_PROGRAM_WORDS];
	DWORD const near_all = 256 * 2 * TEST_NEAR, all = near_all + 200000;
	unsigned long wide0, lane_steps0, wide, lane_steps, blocks = 0, different = 0;
	int k, l;
	DWORD from;
	test_state = TEST_PROGRAM_SEED;
	port_program_wide_counts(&wide0, &lane_steps0);
	for (k = 0; k < 4; k++)
	{
		words[0] = 1u << INSTRUCTION_COUNT_SHIFT;
		pack_instruction(words, 0, (struct test_instruction){
			.vector_op = MOVE, .scalar_op = kinds[k].operation, .a = v0, .c = v0x, .result = 2,
			.output_mask = kinds[k].mask, .from_scalar = 1, .flags = LAST_INSTRUCTION
		});
		port_program_load(words, 0);
		port_program_select(0);
		for (from = 0; from < all && port_program_four_ready(); from += PORT_PROGRAM_BLOCK, blocks++)
		{
			float numbers[PORT_PROGRAM_BLOCK];
			for (l = 0; l < PORT_PROGRAM_BLOCK; l++)
			{
				DWORD const n = from + (DWORD)l;
				DWORD const bits = n < near_all ? ((n / (2 * TEST_NEAR)) << 23) + n % (2 * TEST_NEAR) - TEST_NEAR : test_next();
				memcpy(&numbers[l], &bits, sizeof(bits));
				/* (an exponential of everyday size) */
				if (kinds[k].operation == POWER_OF_TWO && (n & 1))
					numbers[l] = (float)(int)(test_next() % 60001 - 30000) / 200.0f;
			}
			different += !test_block_alone(numbers);
		}
	}
	port_program_wide_counts(&wide, &lane_steps);
	test_check("the exponents alone of an exponential and a logarithm: four at once and not lane by lane, each what the C "
		"library's way gives, bit for bit", blocks > 4ul * near_all / PORT_PROGRAM_BLOCK && different == 0 &&
		lane_steps == lane_steps0 && wide > wide0);
	printf("exponents alone: %lu blocks, different %lu\n", blocks, different);
}

/* Checks that a block matches the individual vertices without a retry through the loops.
   The distance calculation for an invisible figure raises 2 to the exponent of a number
   that is often zero. The logarithm of zero is minus infinity. Raising 2 to that power gives zero. */
static void test_power_of_two_after_log_of_zero(void)
{
	static DWORD words[TEST_PROGRAM_WORDS];
	struct test_operand const r1x = { TEMPORARY, 1, ALL_X };
	static float const numbers[PORT_PROGRAM_BLOCK] = { 0.0f, 0.7f, -0.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, -5.0f, 0.25f,
		0.0f, 1e-20f, 1e20f, 0.0f, 9.0f };
	unsigned long const again = port_program_code_again_count();
	int same;
	words[0] = 2u << INSTRUCTION_COUNT_SHIFT;
	pack_instruction(words, 0, (struct test_instruction){
		.scalar_op = LOGARITHM, .c = v0x, .result = 1, .scalar_mask = 0x8
	});
	pack_instruction(words, 1, (struct test_instruction){
		.vector_op = MOVE, .scalar_op = POWER_OF_TWO, .a = v0, .c = r1x, .result = 2, .output_mask = 0x9,
		.from_scalar = 1, .flags = LAST_INSTRUCTION
	});
	port_program_load(words, 0);
	port_program_select(0);
	same = port_program_four_ready() && test_block_alone(numbers);
	test_check("the exponent of 0, and two to that power: 0, and the block is run once", same &&
		port_program_code_again_count() == again);
}

/* Check how HALO2_PORT_VERTEX_CODE selects the execution mode.
   Mode 0 runs the plan loops. Mode 1 runs generated code where available.
   Mode 2 runs both and compares them when generated code is available. Otherwise it runs only the loops.
   If generated code rejects a block, the comparison uses the loop results for both sides.
   port_program_code_choose returns the previous mode. Passing -1 makes
   the next mode lookup read the setting again. The first call clears
   the saved mode so each call in the loop reads the value just set. */
static void test_code_setting(void)
{
	char const *values[] = { NULL, "", "1", "other", "check", "0" };
	int const modes[] = { 1, 1, 1, 1, 2, 0 };
	int same = 1;
	port_program_code_choose(-1);
	for (unsigned i = 0; i < sizeof(values) / sizeof(values[0]); i++)
	{
		if (values[i])
			setenv("HALO2_PORT_VERTEX_CODE", values[i], 1);
		else
			unsetenv("HALO2_PORT_VERTEX_CODE");
		same &= port_program_code_choose(-1) == modes[i];
	}
	test_check("only check and 0 change the vertex code default", same);
}

int main(void)
{
	test_code_setting();
	setenv("HALO2_PORT_VERTEX_PLAN", "check", 1);
	unsetenv("HALO2_PORT_VERTEX_FOUR");
#if defined(__aarch64__)
	/* Check the rows before the colour clamp can hide a difference. */
	setenv("HALO2_PORT_VERTEX_CODE", "check", 1);
#else
	unsetenv("HALO2_PORT_VERTEX_CODE");
#endif
	test_fours();
	test_alone();
	test_blocks();
	test_rows();
	test_turns();
	test_known_positions();
	test_known_products();
	test_exponents();
	test_power_of_two_after_log_of_zero();
	return test_done();
}
