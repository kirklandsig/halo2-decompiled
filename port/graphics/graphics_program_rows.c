/* port/graphics/graphics_program_rows.c: runs a block of vertices through the selected vertex program in rows.

   Start at port_program_run_rows. It calls port_rows_ready when the program needs preparation,
   initializes the rows, fills the inputs, runs port_rows_steps and collects each group's
   vertices with port_rows_results.

   Each part of a register occupies one row (graphics_program_internal.h). Each group of four vertices uses
   one host register in that row, with one vertex per lane. The loops fetch the operands, test the step
   and choose the operation once per block.

   port_program_plan_rows records which rows each operand reads, its sign, which parts of each result
   are used and where they go. It also records which rows need initial values. The loops reuse this plan
   until the game loads a program or selects another one.

   graphics_program_code.c compiles the plan and caches the machine code and row layout. A cache hit
   restores the layout without rebuilding the steps. The loops build the steps if they need them.
   They run the block when machine code is unavailable or rejects the block.

   Each vertex comes out the same, bit for bit, as alone and from the words' interpreter (graphics_program.c): the
   operations are port_program_run_steps's, in the same order on each lane. The loops write the vector result, the
   scalar result, the output, then the parts of the position the output leaves alone, each operand read first. A
   part that nothing takes, which is left out, has no part in the others. host/program_test.c compares them on random
   programs with NaNs of both signs, and HALO2_PORT_VERTEX_PLAN=check every vertex whose program writes no constants.

   A block can come with its inputs already in the rows (port_program_run_filled): the drawing reads the vertex streams
   straight into them. */

#define _GNU_SOURCE
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_program_internal.h"

struct port_row_step port_row_steps[PORT_PROGRAM_SLOTS];
struct port_row_shape port_row_shape;
/* whether port_row_steps is the selected program's */
static int port_row_planned;
/* how the blocks of the program at a start run (port_rows_ready) */
static enum { PORT_ROWS_UNKNOWN, PORT_ROWS_LOOPS, PORT_ROWS_CODE, PORT_ROWS_BOTH } port_rows_way;
static DWORD port_rows_start;

/* the plans made, and the blocks' scalar steps planned for all lanes at once (up to PORT_SCALAR_OVER_ROOT, and the
   exponents alone, port_row_exponent) and lane by lane (the others), a count for each group */
static unsigned long port_row_plans, port_row_wide_steps, port_row_lane_steps;

/* Outputs read by the plan and its check, in register parts. The four-part
   results go straight to PLACE, with colours clamped to [0, 1]. The last
   two colours are for two-sided lighting. Fog and point size use one part each. */
static struct { int output, parts, colour; size_t place; } const port_row_results[] =
{
	{ 0, 4, 0, offsetof(struct port_vertex_out, x) },
	{ 3, 4, 1, offsetof(struct port_vertex_out, color) }, { 4, 4, 1, offsetof(struct port_vertex_out, specular) },
	{ 9, 4, 0, offsetof(struct port_vertex_out, texture[0]) }, { 10, 4, 0, offsetof(struct port_vertex_out, texture[1]) },
	{ 11, 4, 0, offsetof(struct port_vertex_out, texture[2]) }, { 12, 4, 0, offsetof(struct port_vertex_out, texture[3]) },
	{ 7, 4, 1, offsetof(struct port_vertex_out, back[0]) }, { 8, 4, 1, offsetof(struct port_vertex_out, back[1]) },
	{ PORT_OUTPUT_FOG, 1, 0, offsetof(struct port_vertex_out, fog) },
	{ PORT_OUTPUT_POINT_SIZE, 1, 0, offsetof(struct port_vertex_out, point_size) }
};
#define PORT_ROW_RESULTS (int)(sizeof(port_row_results) / sizeof(port_row_results[0]))
/* (each four floats in a row) */
typedef char port_vertex_out_groups[offsetof(struct port_vertex_out, w) == offsetof(struct port_vertex_out, x) + 12 &&
	offsetof(struct port_vertex_out, color) == offsetof(struct port_vertex_out, x) + 16 &&
	sizeof(((struct port_vertex_out *)0)->texture[0]) == 16 ? 1 : -1];

/* whether the program writes an output register, or its position's temporary for output 0 */
static inline int port_row_writes(int output)
{
	return port_row_shape.outputs >> output & 1;
}

/* whether result k (port_row_results) comes from the rows: the position always, the others where they are written */
static inline int port_row_takes(int k)
{
	return port_row_results[k].output == 0 || port_row_writes(port_row_results[k].output);
}

/* ---- the plan ---- */

/* the parts of the temporaries and the outputs that have a value by now: written, or given one to start with */
static unsigned char port_row_seen[PORT_ROW_INPUT];

/* these parts are read: those with no value yet start with one (an output's fourth part 1, every other part 0) */
static void port_row_read(int first, int parts)
{
	int row;
	for (row = first; row < first + parts; row++)
	{
		if (port_row_seen[row])
			continue;
		port_row_seen[row] = 1;
		if (row >= PORT_ROW_OUTPUT && (row & 3) == 3)
			port_row_shape.ones[port_row_shape.one_count++] = (unsigned char)row;
		else
			port_row_shape.zeros[port_row_shape.zero_count++] = (unsigned char)row;
	}
}

static void port_row_written(int first, unsigned mask)
{
	int i;
	for (i = 0; i < 4; i++)
		if (mask & (8u >> i))
			port_row_seen[first + i] = 1;
}

/* where the parts of the step's operand k lie, and its sign; one that its operations do not read is zeros */
static void port_row_plan_operand(struct port_row_step *row, struct port_program_step const *step, int k)
{
	struct port_program_operand const *operand = &step->operand[k];
	unsigned short *places = k == 0 ? row->a : k == 1 ? row->b : row->c;
	int const read = step->reads >> k & 1;
	int first = PORT_ROW_ZERO, i;
	switch (read ? operand->kind : PORT_OPERAND_NONE)
	{
	case PORT_OPERAND_TEMPORARY: first = 4 * operand->temporary; break;
	case PORT_OPERAND_INPUT: first = PORT_ROW_INPUT + 4 * step->input; break;
	case PORT_OPERAND_CONSTANT:
		first = PORT_ROW_CONSTANT;
		row->constant = step->indexed ? 2 : 1;
		break;
	default: break;
	}
	for (i = 0; i < 4; i++)
		places[i] = (unsigned short)PORT_ROW_PLACE(first + operand->swizzle[i]);
	row->sign[k] = read && operand->negate ? _mm_set1_ps(-0.0f) : _mm_setzero_ps();
}

/* what the step writes, and where */
static void port_row_plan_writes(struct port_row_step *row, struct port_program_step const *step)
{
	int const output = (int)(step->output_address & 15);
	if (step->vector_op && step->vector_op != PORT_VECTOR_ADDRESS)
		row->vector_mask = step->vector_mask;
	if (step->scalar_op)
		row->scalar_mask = step->scalar_mask;
	if (step->output_is_register && port_program_step_outputs(step))
		row->output_mask = step->output_mask;
	row->vector_row = (unsigned char)(4 * step->result_temporary);
	row->scalar_row = (unsigned char)(4 * (step->vector_op ? 1 : step->result_temporary));
	row->output_row = (unsigned char)(PORT_ROW_OUTPUT + 4 * output);
	row->output_from_scalar = step->output_from_scalar;
	row->vector_parts = (unsigned char)(row->vector_mask | (step->output_from_scalar ? 0 : row->output_mask));
	row->scalar_parts = (unsigned char)(row->scalar_mask | (step->output_from_scalar ? row->output_mask : 0));
	/* the position goes back to output 0 but for the parts that the step writes there itself */
	if (step->result_temporary == PORT_POSITION_TEMPORARY && (row->vector_mask || (row->scalar_mask && !step->vector_op)))
		row->position_back = (unsigned char)(15u & ~(output == 0 ? row->output_mask : 0u));
	if (row->output_mask)
		port_row_shape.outputs |= 1u << output;
	if (row->position_back)
		port_row_shape.outputs |= 1u;
}

/* the parts that the step reads, then those it writes (the position's temporary is output 0's copy at each step that
   reads or writes it) */
static void port_row_plan_values(struct port_row_step const *row, struct port_program_step const *step)
{
	int k;
	if (row->position)
	{
		port_row_read(PORT_ROW_OUTPUT, 4);
		port_row_written(PORT_ROW_POSITION, 15u);
	}
	for (k = 0; k < 3; k++)
		if (port_program_step_reads(step, k, PORT_OPERAND_TEMPORARY))
			port_row_read(4 * step->operand[k].temporary, 4);
	port_row_written(row->vector_row, row->vector_mask);
	port_row_written(row->scalar_row, row->scalar_mask);
	port_row_written(row->output_row, row->output_mask);
	if (row->position_back)
		port_row_written(PORT_ROW_OUTPUT, 15u);
}

void port_program_plan_rows(void)
{
	DWORD n;
	int k;
	memset(port_row_seen, 0, sizeof(port_row_seen));
	memset(&port_row_shape, 0, sizeof(port_row_shape));
	for (n = 0; n < port_program_blocks.steps; n++)
	{
		struct port_program_step const *step = port_program_step_at(port_program_blocks.start + n);
		struct port_row_step *row = &port_row_steps[n];
		memset(row, 0, sizeof(*row));
		row->vector_op = step->vector_op;
		row->scalar_op = step->scalar_op;
		row->position = step->position;
		row->constant_index = step->constant_index;
		for (k = 0; k < 3; k++)
			port_row_plan_operand(row, step, k);
		port_row_plan_writes(row, step);
		if (step->scalar_op > PORT_SCALAR_OVER_ROOT && !port_row_exponent_only(step->scalar_op, row->scalar_parts))
			port_row_shape.lane_steps++;
		else if (step->scalar_op)
			port_row_shape.wide_steps++;
		port_row_plan_values(row, step);
	}
	/* and what a vertex's result reads at the end */
	for (k = 0; k < PORT_ROW_RESULTS; k++)
		if (port_row_takes(k))
			port_row_read(PORT_ROW_OUTPUT + 4 * port_row_results[k].output, port_row_results[k].parts);
	port_row_planned = 1;
	port_row_plans++;
}

/* ---- the loops over the plan ---- */

/* port_row_mul and port_row_add keep the first operand's NaN when both operands are NaNs.
   On x86, multiply and add keep the NaN already in the result register. The compiler
   treats both operations as commutative and can put either operand in that register.
   The assembly puts the first operand there to match the interpreter in graphics_program.c.
   The arithmetic instruction itself stays the same.

   For multiplication alone, a zero operand gives zero even when the other operand is
   infinite or NaN, as in port_word_mul. Only products that are NaNs need a second look. */
static inline __m128 port_row_mul(__m128 a, __m128 b)
{
	__m128 product = a;
#if defined(__i386__) || defined(__x86_64__)
	__asm__("mulps %1, %0" : "+x"(product) : "x"(b));
#else
	product = port_mul4_ordered(a, b);
#endif
	if (__builtin_expect(_mm_movemask_ps(_mm_cmpunord_ps(product, product)), 0))
	{
		__m128 const none = _mm_setzero_ps(), odd = _mm_cmpunord_ps(product, product);
		product = _mm_andnot_ps(_mm_and_ps(odd, _mm_or_ps(_mm_cmpeq_ps(a, none), _mm_cmpeq_ps(b, none))), product);
	}
	return product;
}

static inline __m128 port_row_add(__m128 a, __m128 b)
{
#if defined(__i386__) || defined(__x86_64__)
	__asm__("addps %1, %0" : "+x"(a) : "x"(b));
#else
	a = port_add4_ordered(a, b);
#endif
	return a;
}

/* each group of the block, each part a mask names, and part i of the step's operands for group g */
#define PORT_ROW_GROUPS for (g = 0; g < groups; g++)
#define PORT_ROW_PARTS(mask) for (i = 0; i < 4; i++) if ((mask) & (8u >> i))
#define PORT_ROW_AT(place) (*(__m128 const *)((char const *)rows + (place) + (int)sizeof(__m128) * g))
#define PORT_A(i) _mm_xor_ps(PORT_ROW_AT(s->a[i]), sa)
#define PORT_B(i) _mm_xor_ps(PORT_ROW_AT(s->b[i]), sb)
#define PORT_C(i) _mm_xor_ps(PORT_ROW_AT(s->c[i]), sc)

/* the loops' parts are compiled into port_rows_loops twice: for a full block, whose count of groups the compiler then
   knows, and for any other */
#define PORT_ROWS_INLINE inline __attribute__((always_inline))

/* four floats of each of four lanes into the four parts' registers of a group */
static PORT_ROWS_INLINE void port_rows_from_lanes(port_row *rows, int g, float const *lane0, float const *lane1,
	float const *lane2, float const *lane3)
{
	__m128 x = _mm_loadu_ps(lane0), y = _mm_loadu_ps(lane1), z = _mm_loadu_ps(lane2), w = _mm_loadu_ps(lane3);
	_MM_TRANSPOSE4_PS(x, y, z, w);
	rows[0][g] = x;
	rows[1][g] = y;
	rows[2][g] = z;
	rows[3][g] = w;
}

/* the step's constant: one for every lane, or each lane's by its address register */
static PORT_ROWS_INLINE void port_rows_constant(struct port_row_step const *s, port_row *rows, int groups)
{
	int i, g, l;
	if (s->constant == 1)
	{
		float const *constant = port_program_constant(s->constant_index);
		for (i = 0; i < 4; i++)
			PORT_ROW_GROUPS rows[PORT_ROW_CONSTANT + i][g] = _mm_set1_ps(constant[i]);
	}
	else if (s->constant == 2)
		PORT_ROW_GROUPS
		{
			float address[4];
			float const *lane[4];
			_mm_storeu_ps(address, rows[PORT_ROW_ADDRESS][g]);
			for (l = 0; l < 4; l++)
				lane[l] = port_program_constant(s->constant_index + port_address_step(address[l]));
			port_rows_from_lanes(rows + PORT_ROW_CONSTANT, g, lane[0], lane[1], lane[2], lane[3]);
		}
}

/* Computes the dot product for each vertex and copies it to all four result parts.
   When both operands are NaNs, the order matches the interpreter in graphics_program.c.
   Each product keeps A's NaN. The first sum keeps the first product's NaN.
   The third product takes precedence over that sum.
   DOT4 gives the fourth product precedence over the sum so far.
   DOT_POINT gives the sum so far precedence over B's fourth part. */
static PORT_ROWS_INLINE void port_rows_dot(struct port_row_step const *s, port_row *rows, int groups, port_row vector[4])
{
	__m128 const sa = s->sign[0], sb = s->sign[1];
	int g;
	PORT_ROW_GROUPS
	{
		__m128 sum = port_row_add(port_row_mul(PORT_A(0), PORT_B(0)), port_row_mul(PORT_A(1), PORT_B(1)));
		sum = port_row_add(port_row_mul(PORT_A(2), PORT_B(2)), sum);
		if (s->vector_op == PORT_VECTOR_DOT_POINT)
			sum = port_row_add(sum, PORT_B(3));
		else if (s->vector_op == PORT_VECTOR_DOT4)
			sum = port_row_add(port_row_mul(PORT_A(3), PORT_B(3)), sum);
		vector[0][g] = vector[1][g] = vector[2][g] = vector[3][g] = sum;
	}
}

/* the vector operation, on the parts that a write takes. A vector output of the address register's step takes zeros */
static PORT_ROWS_INLINE void port_rows_vector(struct port_row_step const *s, port_row *rows, int groups, port_row vector[4])
{
	__m128 const sa = s->sign[0], sb = s->sign[1], sc = s->sign[2], one = _mm_set1_ps(1.0f);
	unsigned const parts = s->vector_parts;
	int i, g;
	switch (s->vector_op)
	{
	case PORT_VECTOR_MOVE: PORT_ROW_PARTS(parts) PORT_ROW_GROUPS vector[i][g] = PORT_A(i); break;
	case PORT_VECTOR_MULTIPLY: PORT_ROW_PARTS(parts) PORT_ROW_GROUPS vector[i][g] = port_row_mul(PORT_A(i), PORT_B(i)); break;
	case PORT_VECTOR_ADD: PORT_ROW_PARTS(parts) PORT_ROW_GROUPS vector[i][g] = port_row_add(PORT_A(i), PORT_C(i)); break;
	case PORT_VECTOR_MULTIPLY_ADD:
		PORT_ROW_PARTS(parts) PORT_ROW_GROUPS vector[i][g] = port_row_add(port_row_mul(PORT_A(i), PORT_B(i)), PORT_C(i));
		break;
	case PORT_VECTOR_DOT3: case PORT_VECTOR_DOT_POINT: case PORT_VECTOR_DOT4:
		if (parts)
			port_rows_dot(s, rows, groups, vector);
		break;
	case PORT_VECTOR_DISTANCE:
		PORT_ROW_GROUPS
		{
			vector[0][g] = one;
			vector[1][g] = port_row_mul(PORT_A(1), PORT_B(1));
			vector[2][g] = PORT_A(2);
			vector[3][g] = PORT_B(3);
		}
		break;
	case PORT_VECTOR_LEAST: PORT_ROW_PARTS(parts) PORT_ROW_GROUPS vector[i][g] = _mm_min_ps(PORT_A(i), PORT_B(i)); break;
	case PORT_VECTOR_MOST:
		PORT_ROW_PARTS(parts) PORT_ROW_GROUPS
		{
			__m128 const a = PORT_A(i), b = PORT_B(i), take_a = _mm_cmpge_ps(a, b);
			vector[i][g] = _mm_or_ps(_mm_and_ps(take_a, a), _mm_andnot_ps(take_a, b));
		}
		break;
	case PORT_VECTOR_BELOW:
		PORT_ROW_PARTS(parts) PORT_ROW_GROUPS vector[i][g] = _mm_and_ps(_mm_cmplt_ps(PORT_A(i), PORT_B(i)), one);
		break;
	case PORT_VECTOR_NOT_BELOW:
		PORT_ROW_PARTS(parts) PORT_ROW_GROUPS vector[i][g] = _mm_and_ps(_mm_cmpge_ps(PORT_A(i), PORT_B(i)), one);
		break;
	case PORT_VECTOR_ADDRESS:
		PORT_ROW_GROUPS
		{
			rows[PORT_ROW_ADDRESS][g] = PORT_A(0);
			vector[0][g] = vector[1][g] = vector[2][g] = vector[3][g] = _mm_setzero_ps();
		}
		break;
	default: break;
	}
}

/* the clamped reciprocal of each lane (port_rcc) */
static __m128 port_row_rcc(__m128 x)
{
	__m128 const least = _mm_set1_ps(5.42101e-20f), most = _mm_set1_ps(1.884467e19f), sign = _mm_set1_ps(-0.0f);
	__m128 const r = _mm_div_ps(_mm_set1_ps(1.0f), x);
	__m128 size = _mm_andnot_ps(sign, r), below, above;
	below = _mm_cmplt_ps(size, least);
	size = _mm_or_ps(_mm_and_ps(below, least), _mm_andnot_ps(below, size));
	above = _mm_cmpgt_ps(size, most);
	size = _mm_or_ps(_mm_and_ps(above, most), _mm_andnot_ps(above, size));
	return _mm_xor_ps(size, _mm_and_ps(_mm_cmplt_ps(r, _mm_setzero_ps()), sign));
}

/* the scalar operation: up to PORT_SCALAR_OVER_ROOT on all lanes at once, and so the exponents alone
   where port_row_exponent can give them. The rest lane by lane */
static PORT_ROWS_INLINE void port_rows_scalar(struct port_row_step const *s, port_row *rows, int groups, port_row scalar[4])
{
	__m128 const sc = s->sign[2], one = _mm_set1_ps(1.0f);
	int i, g, l;
	PORT_ROW_GROUPS
	{
		__m128 const c = PORT_C(0);
		__m128 value;
		if (s->scalar_op == PORT_SCALAR_MOVE)
		{
			for (i = 0; i < 4; i++)
				scalar[i][g] = PORT_C(i);
			continue;
		}
		if (port_row_exponent_only(s->scalar_op, s->scalar_parts))
		{
			__m128 exponent[4];
			if (port_row_exponent(s->scalar_op, s->scalar_parts, c, exponent))
			{
				for (i = 0; i < 4; i++)
					scalar[i][g] = exponent[i];
				continue;
			}
		}
		if (s->scalar_op > PORT_SCALAR_OVER_ROOT)
		{
			float parts[4][4], lane[4], result[4][4];
			for (i = 0; i < 4; i++)
				_mm_storeu_ps(parts[i], PORT_C(i));
			for (l = 0; l < 4; l++)
			{
				for (i = 0; i < 4; i++)
					lane[i] = parts[i][l];
				port_program_scalar(s->scalar_op, lane, result[l]);
			}
			port_rows_from_lanes(scalar, g, result[0], result[1], result[2], result[3]);
			continue;
		}
		value = s->scalar_op == PORT_SCALAR_OVER ? _mm_div_ps(one, c) : s->scalar_op == PORT_SCALAR_OVER_HELD ? port_row_rcc(c) :
			_mm_div_ps(one, _mm_sqrt_ps(_mm_andnot_ps(_mm_set1_ps(-0.0f), c)));
		for (i = 0; i < 4; i++)
			scalar[i][g] = value;
	}
}

static PORT_ROWS_INLINE void port_rows_run_plan(port_row *rows, int groups)
{
	DWORD n;
	int i, g;
	for (n = 0; n < port_program_blocks.steps; n++)
	{
		struct port_row_step const *s = &port_row_steps[n];
		port_row vector[4], scalar[4], *output = s->output_from_scalar ? scalar : vector;
		if (s->position)
			for (i = 0; i < 4; i++)
				PORT_ROW_GROUPS rows[PORT_ROW_POSITION + i][g] = rows[PORT_ROW_OUTPUT + i][g];
		port_rows_constant(s, rows, groups);
		port_rows_vector(s, rows, groups, vector);
		if (s->scalar_parts)
			port_rows_scalar(s, rows, groups, scalar);
		PORT_ROW_PARTS(s->vector_mask) PORT_ROW_GROUPS rows[s->vector_row + i][g] = vector[i][g];
		PORT_ROW_PARTS(s->scalar_mask) PORT_ROW_GROUPS rows[s->scalar_row + i][g] = scalar[i][g];
		PORT_ROW_PARTS(s->output_mask) PORT_ROW_GROUPS rows[s->output_row + i][g] = output[i][g];
		PORT_ROW_PARTS(s->position_back) PORT_ROW_GROUPS rows[PORT_ROW_OUTPUT + i][g] = rows[PORT_ROW_POSITION + i][g];
	}
}

/* the block's steps by the loops, planned first where only the program's code was needed until now */
static void port_rows_loops(port_row *rows, int groups)
{
	if (!port_row_planned)
		port_program_plan_rows();
	if (groups == PORT_PROGRAM_GROUPS)
		port_rows_run_plan(rows, PORT_PROGRAM_GROUPS);
	else
		port_rows_run_plan(rows, groups);
}

/* ---- a block ---- */

void port_program_rows_forget(void)
{
	port_rows_way = PORT_ROWS_UNKNOWN;
}

/* makes the selected program ready for its blocks: its code found or written, and its plan made where the loops run it
   or are compared with the code */
static void port_rows_ready(void)
{
	int const mode = port_row_code_mode();
	port_row_planned = 0;
	if (!mode || !port_row_code_find())
		port_rows_way = PORT_ROWS_LOOPS;
	else
		port_rows_way = mode == 2 ? PORT_ROWS_BOTH : PORT_ROWS_CODE;
	if (port_rows_way != PORT_ROWS_CODE && !port_row_planned)
		port_program_plan_rows();
	port_rows_start = port_program_start;
}

/* Initializes the address register, the parts read before their first write and the rows of zeros.
   It fills whole rows even for a short block. With a fixed row size the compiler emits four
   stores inline. With the block's actual group count it calls the C library. */
static void port_rows_begin(port_row *rows)
{
	int i;
	memset(rows[PORT_ROW_ADDRESS], 0, sizeof(port_row));
	memset(rows[PORT_ROW_WHOLE], 0, sizeof(port_row));
	memset(rows[PORT_ROW_ZERO], 0, 4 * sizeof(port_row));
	for (i = 0; i < port_row_shape.zero_count; i++)
		memset(rows[port_row_shape.zeros[i]], 0, sizeof(port_row));
	for (i = 0; i < port_row_shape.one_count; i++)
	{
		int g;
		for (g = 0; g < PORT_PROGRAM_GROUPS; g++)
			rows[port_row_shape.ones[i]][g] = _mm_set1_ps(1.0f);
	}
}

/* the input registers the program reads, from each vertex's own */
static void port_rows_inputs(port_row *rows, float const (*const inputs[])[4], int groups)
{
	int i, g;
	PORT_ROW_GROUPS
	{
		float const (*const *lanes)[4] = inputs + 4 * g;
		for (i = 0; i < PORT_VERTEX_REGISTERS; i++)
			if (port_program_blocks.inputs & (1u << i))
				port_rows_from_lanes(rows + PORT_ROW_INPUT + 4 * i, g, lanes[0][i], lanes[1][i], lanes[2][i], lanes[3][i]);
	}
}

/* whether the first parts of an output differ in any of the block's vertices */
static int port_rows_differ(port_row *rows, port_row *others, int output, int parts, int groups)
{
	int i, different = 0;
	for (i = PORT_ROW_OUTPUT + 4 * output; i < PORT_ROW_OUTPUT + 4 * output + parts; i++)
		different |= memcmp(rows[i], others[i], (size_t)groups * sizeof(__m128)) != 0;
	return different;
}

/* Runs the block both ways and compares the output rows for HALO2_PORT_VERTEX_CODE=check.
   If the machine code rejects the block, the loops supply the results before the comparison.
   That block therefore counts as a match. */
static void port_rows_check(port_row *rows, int groups)
{
	static port_row again[PORT_ROWS];
	int k, different = 0;
	memcpy(again, rows, sizeof(again));
	port_rows_loops(again, groups);
	if (!port_row_code_run(rows, groups))
		memcpy(rows, again, sizeof(again));
	for (k = 0; k < PORT_ROW_RESULTS; k++)
		if (port_row_takes(k))
			different |= port_rows_differ(rows, again, port_row_results[k].output, port_row_results[k].parts, groups);
	port_row_code_compared(different);
}

/* the block's steps, by the program's code or the loops */
static void port_rows_steps(port_row *rows, int groups)
{
	if (port_rows_way == PORT_ROWS_BOTH)
		port_rows_check(rows, groups);
	else if (port_rows_way == PORT_ROWS_LOOPS)
		port_rows_loops(rows, groups);
	else if (!port_row_code_run(rows, groups))
	{
		/* (the inputs' rows are as they were filled) */
		port_rows_begin(rows);
		port_rows_loops(rows, groups);
	}
	port_row_wide_steps += (unsigned long)(port_row_shape.wide_steps * groups);
	port_row_lane_steps += (unsigned long)(port_row_shape.lane_steps * groups);
}

/* Keeps finite fog values in each lane, as in port_fog_end.
   Positive infinity becomes 1. Negative infinity and NaN become 0. */
static inline __m128 port_fog_ends(__m128 fog)
{
	__m128 zero = _mm_setzero_ps(), finite = _mm_cmpeq_ps(_mm_sub_ps(fog, fog), zero);
	return _mm_or_ps(_mm_and_ps(finite, fog), _mm_andnot_ps(finite, _mm_and_ps(_mm_cmpgt_ps(fog, zero), _mm_set1_ps(1.0f))));
}

/* each lane within 0 to 1; what is NaN stays */
static inline __m128 port_row_unit(__m128 v)
{
	__m128 const zero = _mm_setzero_ps(), one = _mm_set1_ps(1.0f);
	__m128 const above = _mm_cmpgt_ps(v, one), below = _mm_cmplt_ps(v, zero);
	return _mm_andnot_ps(below, _mm_or_ps(_mm_and_ps(above, one), _mm_andnot_ps(above, v)));
}

/* Store four parts of a result, at byte PLACE of it, for four vertices. After the transpose each vector has all the parts of
   one vertex. */
static inline void port_rows_place(struct port_vertex_out *const lanes[4], size_t place,
	__m128 lane0, __m128 lane1, __m128 lane2, __m128 lane3)
{
	_mm_storeu_ps((float *)((char *)lanes[0] + place), lane0);
	_mm_storeu_ps((float *)((char *)lanes[1] + place), lane1);
	_mm_storeu_ps((float *)((char *)lanes[2] + place), lane2);
	_mm_storeu_ps((float *)((char *)lanes[3] + place), lane3);
}

/* Copies the output rows into the results of four vertices.
   Unwritten outputs default to (0, 0, 0, 1). Fog and point size default to 1.
   When two-sided lighting is off, the two back colors stay untouched. */
static void port_rows_results(port_row *rows, int g, struct port_vertex_out *const lanes[4])
{
	__m128 const none = _mm_setr_ps(0.0f, 0.0f, 0.0f, 1.0f), one = _mm_set1_ps(1.0f);
	float fog[4], size[4];
	int k, l;
	/* With each output known, its place and its colour test are constants. */
#pragma clang loop unroll(full)
	for (k = 0; k < PORT_ROW_RESULTS; k++)
	{
		port_row const *part = (port_row const *)rows + PORT_ROW_OUTPUT + 4 * port_row_results[k].output;
		__m128 x, y, z, w;
		if (port_row_results[k].parts == 1)
			break;
		if (port_row_results[k].place == offsetof(struct port_vertex_out, back) && !port_two_sided())
			break;
		if (!port_row_takes(k))
		{
			port_rows_place(lanes, port_row_results[k].place, none, none, none, none);
			continue;
		}
		x = part[0][g], y = part[1][g], z = part[2][g], w = part[3][g];
		if (port_row_results[k].colour)
			x = port_row_unit(x), y = port_row_unit(y), z = port_row_unit(z), w = port_row_unit(w);
		_MM_TRANSPOSE4_PS(x, y, z, w);
		port_rows_place(lanes, port_row_results[k].place, x, y, z, w);
	}
	_mm_storeu_ps(fog, port_row_writes(PORT_OUTPUT_FOG) ?
		port_fog_ends(rows[PORT_ROW_OUTPUT + 4 * PORT_OUTPUT_FOG][g]) : one);
	_mm_storeu_ps(size, port_row_writes(PORT_OUTPUT_POINT_SIZE) ?
		rows[PORT_ROW_OUTPUT + 4 * PORT_OUTPUT_POINT_SIZE][g] : one);
	for (l = 0; l < 4; l++)
	{
		lanes[l]->fog = fog[l];
		lanes[l]->point_size = size[l];
	}
}

/* Return 1 if nobody has to call port_rows_begin first, since the program's machine code sets the rows' first values itself, as
   the ARM writer's does. With the check the loops run on the same rows and need these values too. */
static inline int port_rows_code_begins(void)
{
#if defined(__aarch64__)
	return port_rows_way == PORT_ROWS_CODE;
#else
	return 0;
#endif
}

int port_program_run_rows(float const (*const inputs[])[4], port_program_fill *fill, void const *what,
	struct port_vertex_out *const outs[], int groups)
{
	port_row rows[PORT_ROWS];
	int g;
	if (port_rows_way == PORT_ROWS_UNKNOWN || port_rows_start != port_program_start)
		port_rows_ready();
	if (!port_rows_code_begins())
		port_rows_begin(rows);
	if (fill)
		fill(what, 4 * groups, port_program_blocks.inputs, (float *)rows[PORT_ROW_INPUT]);
	else
		port_rows_inputs(rows, inputs, groups);
	port_rows_steps(rows, groups);
	PORT_ROW_GROUPS
		port_rows_results(rows, g, outs + 4 * g);
	return port_row_writes(PORT_OUTPUT_FOG);
}

/* ---- the counts ---- */

unsigned long port_program_row_plan_count(void)
{
	return port_row_plans;
}

void port_program_wide_counts(unsigned long *wide, unsigned long *lane_steps)
{
	*wide = port_row_wide_steps;
	*lane_steps = port_row_lane_steps;
}
