/* port/graphics/graphics_program_internal.h defines what the three files of the vertex stage share.
   Start with port_program_step, one instruction decoded by graphics_program.c.
   Follow it to port_row_step and port_row_shape, which describe how graphics_program_rows.c
   runs a block of vertices. graphics_program_code.c compiles that plan to machine code. */
#ifndef PORT_GRAPHICS_PROGRAM_INTERNAL_H
#define PORT_GRAPHICS_PROGRAM_INTERNAL_H

/* A vertex reads outputs 0 and 3 to 12, taking 7 and 8 only for two-sided lighting.
   Fog and point size use one component each. */
#define PORT_OUTPUT_FOG 5
#define PORT_OUTPUT_POINT_SIZE 6
#define PORT_OUTPUT_BACK_COLOR 7
#define PORT_OUTPUT_BACK_SPECULAR 8

/* The C++ drawing test needs only the register numbers. It has its own SIMD types. */
#ifndef __cplusplus
#include <emmintrin.h>
#include <math.h>

#include "graphics_pixel.h"

/* ---- the program (graphics_program.c) ---- */

/* the program memory: 136 instructions of four words (the public descriptions' size; the game's programs are loaded at
   address 0, vertex_shader_load), how many are loaded (the highest end), and where the selected program starts */
#define PORT_PROGRAM_SLOTS 136
extern DWORD port_program_memory[PORT_PROGRAM_SLOTS][4];
extern DWORD port_program_loaded;
extern DWORD port_program_start;

/* an instruction's two operations, by the numbers its fields give them, on its operands A, B and C; each part of the
   result from the same part of the operands where nothing else is said. Any other number is an operation the vertex
   stage does not know */
enum port_vector_operation
{
	PORT_VECTOR_NONE,
	PORT_VECTOR_MOVE,                /* A */
	PORT_VECTOR_MULTIPLY,            /* A * B */
	PORT_VECTOR_ADD,                 /* A + C */
	PORT_VECTOR_MULTIPLY_ADD,        /* A * B + C */
	PORT_VECTOR_DOT3,                /* the dot product of the first three parts, in every part; */
	PORT_VECTOR_DOT_POINT,           /* the same with A's fourth part taken as 1; */
	PORT_VECTOR_DOT4,                /* and of all four */
	PORT_VECTOR_DISTANCE,            /* 1, A's y * B's y, A's z, B's w */
	PORT_VECTOR_LEAST,               /* the smaller of A and B */
	PORT_VECTOR_MOST,                /* the larger */
	PORT_VECTOR_BELOW,               /* 1 where A < B, else 0 */
	PORT_VECTOR_NOT_BELOW,           /* 1 where A >= B, else 0 */
	PORT_VECTOR_ADDRESS              /* A's x, to the address register alone */
};
/* The scalar operation, by the number its field gives it. It reads operand C alone. In a block, the operations up to
   PORT_SCALAR_OVER_ROOT run on four vertices at once. So does a power or logarithm whose z no write takes, where
   port_row_exponent succeeds. The others run one vertex at a time. */
enum port_scalar_operation
{
	PORT_SCALAR_NONE,
	PORT_SCALAR_MOVE,                /* C */
	PORT_SCALAR_OVER,                /* one over C's x, in every part; */
	PORT_SCALAR_OVER_HELD,           /* the same held within the console's range (port_rcc) */
	PORT_SCALAR_OVER_ROOT,           /* one over the square root of C's x without its sign, in every part */
	PORT_SCALAR_POWER,               /* for X = C's x, the parts are 2^floor(X), X - floor(X), 2^X and 1 */
	PORT_SCALAR_LOGARITHM,           /* C's x without its sign to the base 2: the exponent, the mantissa, the logarithm, 1 */
	PORT_SCALAR_LIGHT                /* 1, the diffuse and the specular light by C's x, y and w, 1 */
};

/* where an operand comes from, as the instruction's field gives it (0: nowhere, zeros) */
enum port_operand_kind { PORT_OPERAND_NONE, PORT_OPERAND_TEMPORARY, PORT_OPERAND_INPUT, PORT_OPERAND_CONSTANT };
struct port_program_operand
{
	unsigned char kind;              /* an enum port_operand_kind */
	unsigned char temporary;
	unsigned char negate;
	unsigned char swizzle[4];        /* the part each of x, y, z and w reads */
};

/* the temporary that is the position output too */
#define PORT_POSITION_TEMPORARY 12

/* an instruction with its fields taken out */
struct port_program_step
{
	struct port_program_operand operand[3];     /* A, B, C */
	unsigned char scalar_op, vector_op;         /* an enum port_scalar_operation and port_vector_operation */
	unsigned char input;
	/* A mask's bits are x 8, y 4, z 2 and w 1. The vector result goes to result_temporary. The scalar result goes there
	   too, but to temporary 1 if the step has a vector operation. */
	unsigned char vector_mask, result_temporary, scalar_mask, output_mask;
	/* The output is a register or a constant. The low four bits of output_address select a register.
	   All eight bits select a constant. The output takes the scalar or the vector result.
	   indexed adds the address register to constant_index. last marks the program's last step. */
	unsigned char output_is_register, output_from_scalar, indexed, last;
	unsigned char reads;             /* the operands its operations read: A 1, B 2, C 4 */
	unsigned char position;          /* whether it reads PORT_POSITION_TEMPORARY or names it as its result temporary */
	DWORD output_address;
	long constant_index;
};

/* the instruction in a slot of the program memory */
struct port_program_step const *port_program_step_at(DWORD slot);
/* whether the step's operations read operand k (0 A, 1 B, 2 C), and it is of that kind */
static inline int port_program_step_reads(struct port_program_step const *step, int k, enum port_operand_kind kind)
{
	return (step->reads >> k & 1) && step->operand[k].kind == kind;
}
/* Returns 1 if the step requests a write to an output register or a constant. Its output mask must name a part,
   and the step must have the operation whose result goes there. This test does not check the constant address. */
static inline int port_program_step_outputs(struct port_program_step const *step)
{
	return step->output_mask && (step->output_from_scalar ? step->scalar_op : step->vector_op) != 0;
}

/* what a block takes from the selected program, once port_program_four_ready has said that it can run in blocks: its
   steps, and the input registers it reads (a bit each) */
struct port_program_blocks
{
	int ready;                       /* -1: not worked out yet; else whether the program at start can run in blocks */
	DWORD start, steps, inputs;
};
extern struct port_program_blocks port_program_blocks;

/* the scalar operation on one vertex: the four parts of its result from C's */
void port_program_scalar(DWORD scalar_op, float const c[4], float scalar[4]);

/* Returns the offset to add to a constant's index, rounded down to a whole number.
   The instruction supplies an eight-bit index. An offset of -256 puts even index 255
   below the first constant. Use that offset for NaN, infinity and any address
   outside the open interval (-256, 256), before converting to long. */
static inline long port_address_step(float address)
{
	return address > -256.0f && address < 256.0f ? (long)port_floorf(address) : -256;
}

/* a constant's four floats; zeros for a number that is no constant's */
static inline float const *port_program_constant(long index)
{
	static float const none[4];
	return index >= 0 && index < PORT_VERTEX_CONSTANTS ? port_graphics.vertex_constants[index] : none;
}

/* ---- a block in rows (graphics_program_rows.c) ---- */

/* a row: one part (x, y, z or w) of one register for every vertex of the block, a host register for each group of four
   vertices. The rows are the temporaries' 64 (temporary t's part p at 4t + p), the outputs' 64, the input registers' 64,
   the step's constant's four, four of zeros (an operand from nowhere), the address register, and the machine code's
   own: four to work in and the address register's whole numbers beside its floats */
#define PORT_PROGRAM_GROUPS (PORT_PROGRAM_BLOCK / 4)
typedef __m128 port_row[PORT_PROGRAM_GROUPS];
#define PORT_ROW_POSITION (4 * PORT_POSITION_TEMPORARY)
#define PORT_ROW_OUTPUT 64
#define PORT_ROW_INPUT 128
#define PORT_ROW_CONSTANT 192
#define PORT_ROW_ZERO 196
#define PORT_ROW_ADDRESS 200
#define PORT_ROW_SCRATCH 201
#define PORT_ROW_WHOLE 205
#define PORT_ROWS 206
/* a row's place in the block's rows, in bytes */
#define PORT_ROW_PLACE(row) ((row) * (int)sizeof(port_row))

/* a step of the plan: which rows it reads and writes */
struct port_row_step
{
	__m128 sign[3];                     /* A's, B's and C's: the sign bit where negated, else 0 */
	long constant_index;
	unsigned short a[4], b[4], c[4];    /* where each part of each operand lies: its row's place */
	unsigned char vector_op, scalar_op;
	unsigned char vector_parts, scalar_parts; /* the parts of each result a write takes (x 8 to w 1) */
	unsigned char vector_mask, scalar_mask, output_mask; /* 0 where the step writes nothing there */
	unsigned char vector_row, scalar_row, output_row;    /* each write's register's first row */
	unsigned char output_from_scalar, position;
	unsigned char position_back;        /* the parts of the position's temporary that go back to output 0 */
	unsigned char constant;             /* which one it reads (enum port_step_constant) */
};
/* the constant that a step reads: none, the one that the step names, or that one moved on by the address register */
enum port_step_constant { PORT_STEP_CONSTANT_NONE, PORT_STEP_CONSTANT_OWN, PORT_STEP_CONSTANT_INDEXED };
extern struct port_row_step port_row_steps[PORT_PROGRAM_SLOTS];

/* the row that holds a part: temporary 12's parts are output 0's */
static inline int port_row_holding(int row)
{
	return row >= PORT_ROW_POSITION && row < PORT_ROW_POSITION + 4 ? PORT_ROW_OUTPUT + row - PORT_ROW_POSITION : row;
}

/* what a block needs of its program beside the steps */
struct port_row_shape
{
	enum port_program_part part;        /* what the plan works out: the program's whole result, or a part of it */
	DWORD steps, inputs;                /* its steps, and the input registers they read (a bit each) */
	DWORD outputs;                      /* the output registers the whole program writes, a bit each, in a part's plan too
	                                       (0 by the position's temporary too) */
	/* the rows a block starts with a value in: the parts of the temporaries and the outputs that something reads before
	   the program has written them. A program's steps run in their order with no branch and each write is made in every
	   lane, so a part written before anything reads it never shows what it held */
	int zero_count, one_count;
	unsigned char zeros[PORT_ROW_INPUT], ones[16];
	/* its scalar operations planned for all lanes at once, and lane by lane, for a group */
	int wide_steps, lane_steps;
};
extern struct port_row_shape port_row_shape;

/* makes port_row_steps and port_row_shape the selected program's, or those of a part of it */
void port_program_plan_rows(enum port_program_part part);
/* the next block looks the selected program up again */
void port_program_rows_forget(void);
/* Runs the selected program, or a part of it, on groups of four vertices and writes their results to outs.
   Returns 1 if the whole program writes fog, whichever part ran, 0 otherwise.
   If fill is NULL, the vertices come from inputs. Otherwise fill receives what unchanged,
   the number of lanes, a mask of the input registers that the program or its part reads,
   and the rows to fill. Each group has four lanes, including any padding in the last group. */
int port_program_run_rows(enum port_program_part part, float const (*const inputs[])[4], port_program_fill *fill,
	void const *what, struct port_vertex_out *const outs[], int groups);

/* Returns 1 for a power or logarithm whose writes do not need z, the full power or logarithm.
   The parts mask runs from 8 for x to 1 for w. For a power, x is 2 raised to floor(X)
   and y is X - floor(X). For a logarithm, x is floor(log2 |X|) and y is the mantissa.
   Both operations give 1 in w. */
static inline int port_row_exponent_only(int scalar_op, unsigned parts)
{
	return (scalar_op == PORT_SCALAR_POWER || scalar_op == PORT_SCALAR_LOGARITHM) && !(parts & 2u);
}

/* Computes the requested parts of a power or logarithm for four lanes when port_row_exponent_only
   returns 1. With the game's usual rounding, a 1 means those parts match port_program_scalar
   bit for bit. Ignore z. On a 0 the caller uses port_program_scalar for all four lanes.

   The shortcut uses the bits of a floating-point number to build a power of two or extract
   an exponent and mantissa. It falls back for values outside its range, NaNs and values
   just below a power of two whose logarithm may round up to the next integer.

   The game's invisible figures use three such steps per vertex. They often take the logarithm
   of zero, which gives minus infinity, then raise two to that power, which gives zero.
   port_program_scalar computes all four parts. Subtracting minus infinity from itself for y
   gives NaN and can make port_row_code_run repeat the block even when no write takes y.
   The shortcut avoids that subtraction when y is unused. */
static inline int port_row_exponent(int scalar_op, unsigned parts, __m128 x, __m128 result[4])
{
	__m128 const one = _mm_set1_ps(1.0f), sign = _mm_set1_ps(-0.0f), below_all = _mm_set1_ps(-INFINITY);
	__m128i const bias = _mm_set1_epi32(127);
	if (scalar_op == PORT_SCALAR_POWER)
	{
		__m128 const nothing = parts & 4u ? _mm_setzero_ps() : _mm_cmpeq_ps(x, below_all);
		__m128 const inside = _mm_and_ps(_mm_cmpge_ps(x, _mm_set1_ps(-126.0f)), _mm_cmplt_ps(x, _mm_set1_ps(128.0f)));
		__m128 whole;
		if (_mm_movemask_ps(_mm_or_ps(inside, nothing)) != 15)
			return 0;
		x = _mm_andnot_ps(nothing, x);
		whole = _mm_cvtepi32_ps(_mm_cvttps_epi32(x));
		whole = _mm_sub_ps(whole, _mm_and_ps(_mm_cmpgt_ps(whole, x), one));
		result[0] = _mm_castsi128_ps(_mm_slli_epi32(_mm_add_epi32(_mm_cvttps_epi32(whole), bias), 23));
		result[0] = _mm_andnot_ps(nothing, result[0]);
		/* For x = -0 the difference is -0, but port_program_scalar gives 0. Clear the sign. */
		result[1] = _mm_andnot_ps(sign, _mm_sub_ps(x, whole));
	}
	else
	{
		__m128 const size = _mm_andnot_ps(sign, x), zero = _mm_cmpeq_ps(x, _mm_setzero_ps());
		__m128i const bits = _mm_castps_si128(size), rest = _mm_and_si128(bits, _mm_set1_epi32(0x7fffff));
		__m128 const inside = _mm_and_ps(_mm_cmpge_ps(size, _mm_set1_ps(1.17549435e-38f)),
			_mm_castsi128_ps(_mm_cmpgt_epi32(_mm_set1_epi32(0x7f800000), bits)));
		/* (a 65,536th below a power of two; the logarithm rounds up from a 300,000th on at most) */
		__m128 const clear = _mm_and_ps(inside, _mm_castsi128_ps(_mm_cmpgt_epi32(_mm_set1_epi32(0x7fff00), rest)));
		if (_mm_movemask_ps(_mm_or_ps(clear, zero)) != 15)
			return 0;
		result[0] = _mm_cvtepi32_ps(_mm_sub_epi32(_mm_srli_epi32(bits, 23), bias));
		result[0] = _mm_or_ps(_mm_and_ps(zero, below_all), _mm_andnot_ps(zero, result[0]));
		result[1] = _mm_or_ps(_mm_castsi128_ps(rest), one);
	}
	result[2] = result[3] = one;
	return 1;
}

/* ---- the plan as machine code (graphics_program_code.c) ---- */

/* Returns the execution mode. HALO2_PORT_VERTEX_CODE selects 0 for "0" (loops),
   2 for "check" (both), and 1 for any other value or no setting (machine code if available). */
int port_row_code_mode(void);
/* finds the code of the selected program or of a part of it, or writes it, with port_row_shape; 0 where the loops must
   run it */
int port_row_code_find(enum port_program_part part);
/* another program has been selected: the next port_row_code_find looks its words up */
void port_row_code_forget_selected(void);
/* Returns 1 if the first part's code and two fifths of the second's are less work than the whole program's
   (port_program_parts_pay), and 0 if they are not or one of the three has no code. It may leave another part's plan in
   port_row_steps and port_row_shape */
int port_row_code_parts_pay(void);
/* Runs a block by the code that port_row_code_find selects. Returns 1 if the output rows hold the results.
   Returns 0 if they may differ from the loops' results. The caller must then use the loops' results. The code has
   changed the rows by then, so the loops need the initial values again or a copy of the rows from before the run. */
int port_row_code_run(port_row rows[PORT_ROWS], int groups);
/* a block run both ways was compared */
void port_row_code_compared(int different);

#endif /* !__cplusplus */
#endif
