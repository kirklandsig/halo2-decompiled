/* port/graphics/graphics_program_internal.h: what the vertex stage's three files share: the loaded programs and their
   decoded instructions (graphics_program.c), the plan in rows that a block of vertices runs by
   (graphics_program_rows.c), and that plan as the host's own instructions (graphics_program_code.c). */
#ifndef PORT_GRAPHICS_PROGRAM_INTERNAL_H
#define PORT_GRAPHICS_PROGRAM_INTERNAL_H

#include <xmmintrin.h>

#include "graphics_pixel.h"

/* ---- the program (graphics_program.c) ---- */

/* the program memory: 136 instructions of four words (the public descriptions' size; the game's programs are loaded at
   address 0, vertex_shader_load), how many are loaded (the highest end), and where the selected program starts */
#define PORT_PROGRAM_SLOTS 136
extern DWORD port_program_memory[PORT_PROGRAM_SLOTS][4];
extern DWORD port_program_loaded;
extern DWORD port_program_start;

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
	unsigned char scalar_op, vector_op, input;
	unsigned char vector_mask, result_temporary, scalar_mask, output_mask;
	unsigned char output_is_register, output_from_scalar, indexed, last;
	unsigned char reads;             /* the operands its operations read: A 1, B 2, C 4 */
	unsigned char position;          /* whether it reads or writes PORT_POSITION_TEMPORARY */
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
/* whether the step has the result it sends to an output or a constant */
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

/* the whole number a vertex program's address adds to a constant's: one that a long cannot hold (an infinity, no
   number), or any that leads out of the constants from every one of them, is one below them all */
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
   the step's constant's four, four of zeros (an operand from nowhere), and the machine code's own: the address
   register, four to work in, and the address register's whole numbers beside its floats */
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

/* the output registers (a vertex's result reads 0, 3 to 12) that are one number each */
#define PORT_OUTPUT_FOG 5
#define PORT_OUTPUT_POINT_SIZE 6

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
	unsigned char constant;             /* 0 none read, 1 the step's own, 2 indexed by the address register */
};
extern struct port_row_step port_row_steps[PORT_PROGRAM_SLOTS];

/* what a block needs of its program beside the steps */
struct port_row_shape
{
	DWORD outputs;                      /* the output registers it writes, a bit each (0 by the position's temporary too) */
	/* the rows a block starts with a value in: the parts of the temporaries and the outputs that something reads before
	   the program has written them. A program's steps run in their order with no branch and each write is made in every
	   lane, so a part written before anything reads it never shows what it held */
	int zero_count, one_count;
	unsigned char zeros[PORT_ROW_INPUT], ones[16];
	/* its scalar operations done on all lanes at once, and lane by lane, for a group */
	int wide_steps, lane_steps;
};
extern struct port_row_shape port_row_shape;

/* makes port_row_steps and port_row_shape the selected program's */
void port_program_plan_rows(void);
/* the next block looks the selected program up anew */
void port_program_rows_forget(void);
/* groups of four vertices through the selected program: from inputs, or with fill, which fills the inputs' rows itself
   (what is its own); returns whether the program writes the fog */
int port_program_run_rows(float const (*const inputs[])[4], port_program_fill *fill, void const *what,
	struct port_vertex_out *const outs[], int groups);

/* ---- the plan as machine code (graphics_program_code.c) ---- */

/* HALO2_PORT_VERTEX_CODE: 1 (unset too), the code runs; 0, the loops over the plan; 2 ("check"), both */
int port_row_code_mode(void);
/* finds the selected program's code or writes it, with port_row_shape; 0 where the loops must run the program */
int port_row_code_find(void);
/* a block by that code; 0 where its result may not be the loops', which must then run the block again */
int port_row_code_run(port_row rows[PORT_ROWS], int groups);
/* a block run both ways was compared */
void port_row_code_compared(int different);

#endif
