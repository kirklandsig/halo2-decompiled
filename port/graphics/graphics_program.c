/* port/graphics/graphics_program.c: the vertex stage, on the host's
   processor: the graphics unit's vertex programs, which the game loads
   itself (D3DDevice_LoadVertexShaderProgram: vertex_shader_load loads its
   built-in program, g_vertex_shader_builtin_code, or a shader tag's), run one vertex at a time
   with the vertex registers as inputs and the constants the game sets
   (D3DDevice_SetVertexShaderConstant and its forms). The result of each
   vertex is its place in the window and its colour, which the device's
   drawing (graphics_draw.c) hands to the rasteriser of the backend that
   is on. A later step translates the programs for the host device
   instead; this file stays as the reference it is checked against.

   What the game's code shows:
   - A program is a word followed by instructions of four words each:
     vertex_shader_get_program gives the count as the program's bytes over 16
     (g_render_builtin_vertex_shader_table: 0x154 bytes, a header word and 21 instructions), and the
     header word holds that count in its bits 16 to 23 (g_vertex_shader_builtin_code starts
     with 0x00152078).
   - The constants are 192 four-float registers, the game's addresses -96
     to 95 (render_view_set_constants writes twelve at -96; interface_quad_set_material five at
     81). render_view_set_constants's registers -86 and -85 are the window's scale
     and offset (half the width and minus half the height, 16777215 for
     the depth; the centre plus 0.5): g_vertex_shader_builtin_code's last instructions
     multiply the position by -86, by the reciprocal of its w, and add
     -85, so a program's position output is already in the window, its
     depth in 24-bit steps.
   - Immediate drawing writes input registers: 0 the position, 3 a
     texture coordinate, 9 a colour (interface_quad_draw_corners), and the colour is
     read back by the program as one input (g_vertex_shader_builtin_code moves input 9 to the
     first colour output).

   The instructions' fields follow the public, open-source descriptions of
   the graphics unit's vertex programs, said here in the port's own words
   (and they decode g_vertex_shader_builtin_code into a program that does exactly what
   interface_quad_set_material's and render_view_set_constants's constants are made for): in the
   second word, the scalar operation (bits 25 to 27), the vector operation
   (21 to 24), the constant (13 to 20, 96 being the game's address 0), the
   input register (9 to 12), then operand A's negation and swizzle (8, and
   two bits each from 6 down to 0); in the third word, A's temporary
   register (28 to 31) and source kind (26, 27: 1 a temporary, 2 an
   input, 3 a constant), B's negation (25), swizzle (17 to 24), temporary
   (13 to 16) and kind (11, 12), C's negation (10), swizzle (2 to 9) and
   the high two bits of its temporary (0, 1); in the fourth word, the low
   two bits of C's temporary (30, 31), C's kind (28, 29), the vector
   result's mask for a temporary (24 to 27), that temporary (20 to 23), the
   scalar result's mask for a temporary (16 to 19), the mask for an output
   (12 to 15), whether that output is an output register or a constant
   (11), its address (3 to 10), whether it takes the scalar result (2),
   whether the constant is indexed by the address register (1) and the
   last instruction (0). A mask's bits are x (8), y, z and w (1). Temporary
   12 is the position output itself. When both results go to temporaries
   the scalar one goes to temporary 1.

   Round 352: an instruction's fields are taken out of its words once,
   the first time it runs after it was loaded (port_program_decode), and
   each vertex then runs the decoded instructions through the same
   single-precision steps in the same order as the words' own
   interpreter, which stays as the reference (port_program_run_words).
   HALO2_PORT_VERTEX_PLAN chooses: unset or 1 the decoded instructions, 0
   the words' interpreter alone, "check" both at every vertex, their
   results compared bit for bit (a program that writes a constant runs
   once, decoded: running it twice would write the constant twice), the
   vertices that differed counted and noted.

   Round 357: a draw from the vertex streams runs its vertices four at
   once (port_program_run_four, one vertex a lane of the host's four-wide
   float registers), each lane the same steps in the same order as one
   vertex alone; HALO2_PORT_VERTEX_FOUR=0 runs one at a time.

   Round 358: the four-lane run does its scalar operations 1 to 4 on all
   four lanes at once (port_four_scalar_wide), with the same bits;
   HALO2_PORT_VERTEX_WIDE=0 does them lane by lane as before.

   Round 368: a block of 16 vertices can come with its inputs already in
   the rows (port_program_fill gives the rows, port_program_run_filled
   runs them; the drawing reads the streams straight into them), a part
   of a temporary or an output gets its starting value only when the
   program reads it before writing it, and on the 32-bit x86 Linux image
   a program's steps are written once as the host's own instructions
   (port_row_code_write), the same operations in the same order as the
   loops over the rows. HALO2_PORT_VERTEX_CODE chooses: unset or 1 so, 0
   the loops, "check" both, compared bit for bit. */

#define _GNU_SOURCE
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <xmmintrin.h>

#include "graphics.h"

/* round 375 (lane 2's question of its round 260): a fog output that is no
   finite number. Weighed across a triangle it is no number at any pixel, and
   the two paths then differed: the software path drew the pixel black, the
   backend in the fog's colour. A corner's factor is within 0 to 1 when it is
   used (the pixel stage cuts it there), so an infinite one is 1 or 0 at its
   corner already, and one that is no number 0. A finite one stays as it is */
static float port_fog_end(float fog)
{
	return fog - fog == 0.0f ? fog : fog > 0.0f ? 1.0f : 0.0f;
}

static __m128 port_fog_ends(__m128 fog)
{
	__m128 zero = _mm_setzero_ps(), finite = _mm_cmpeq_ps(_mm_sub_ps(fog, fog), zero);
	return _mm_or_ps(_mm_and_ps(finite, fog), _mm_andnot_ps(finite, _mm_and_ps(_mm_cmpgt_ps(fog, zero), _mm_set1_ps(1.0f))));
}

/* the program memory: 136 instructions (the public descriptions' size;
   the game's programs are loaded at address 0, vertex_shader_load) */
#define PORT_PROGRAM_SLOTS 136
static DWORD port_program_memory[PORT_PROGRAM_SLOTS][4];
static DWORD port_program_loaded;     /* instructions loaded so far (the highest end) */
static DWORD port_program_start;      /* where the selected program starts */
static unsigned long port_program_runs, port_program_faults;

/* round 352: the instructions decoded, a slot each, valid until a program
   is loaded over the slot */
struct port_program_operand
{
	unsigned char kind;              /* 1 a temporary, 2 the input register, 3 the constant, else none */
	unsigned char temporary;
	unsigned char negate;
	unsigned char swizzle[4];        /* the part each of x, y, z and w reads */
};
struct port_program_step
{
	struct port_program_operand a, b, c;
	unsigned char scalar_op, vector_op, input;
	unsigned char vector_mask, result_temporary, scalar_mask, output_mask;
	unsigned char output_is_register, output_from_scalar, indexed, last;
	unsigned char reads;             /* the operands its operations read: A 1, B 2, C 4 */
	unsigned char position;          /* whether it reads or writes temporary 12, the position */
	DWORD output_address;
	long constant_index;
};
static struct port_program_step port_program_steps[PORT_PROGRAM_SLOTS];
static unsigned char port_program_decoded[PORT_PROGRAM_SLOTS];
/* whether the program at a start writes a constant (-1: not yet known;
   known for port_program_pure_at's start alone) */
static int port_program_writes_constant = -1;
static DWORD port_program_pure_at;
/* round 357: whether the program at a start runs four vertices at once
   (-1: not yet known; known for port_program_four_at's start alone), and
   the input registers it reads */
static int port_program_four = -1;
static DWORD port_program_four_at, port_program_four_inputs;
/* round 368: its steps, from its start to its last */
static DWORD port_program_four_steps;
/* round 358: the temporaries the program at port_program_four_at reads
   (an operand of a temporary its operations read) */
static DWORD port_program_four_temporaries;
static unsigned long port_program_four_runs, port_program_four_lanes;
/* round 365: the blocks of up to four groups of four lanes run */
static unsigned long port_program_blocks;
/* round 358: whether the four-lane run does scalar operations 1 to 4 on
   all lanes at once (HALO2_PORT_VERTEX_WIDE=0: lane by lane, as round 357
   did), and the scalar steps it ran each way */
static int port_program_wide = 1;
static unsigned long port_program_wide_steps, port_program_lane_steps;
/* round 366: the block runner's plan in rows (port_program_plan_rows):
   its steps (-1: no plan), the start it is of, and whether the program
   writes the fog output and the point size output; HALO2_PORT_VERTEX_ROWS:
   1 the rows (the default), 0 round 365's runner, -1 not read yet; and
   the blocks each ran */
static int port_row_count = -1;
static DWORD port_row_at;
static int port_program_rows = -1;
static unsigned long port_program_row_blocks, port_program_group_blocks, port_program_row_plans;
/* HALO2_PORT_VERTEX_PLAN: 1 decoded (the default), 0 the words, 2 check;
   -1 not read yet */
static int port_program_mode = -1;
static unsigned long port_program_checked, port_program_different;

void port_program_load(DWORD const *program, DWORD address)
{
	DWORD count, i;
	if (!program)
		return;
	count = (program[0] >> 16) & 0xffu;
	if (address >= PORT_PROGRAM_SLOTS)
		return;
	if (count > PORT_PROGRAM_SLOTS - address)
	{
		port_graphics_note("graphics: a vertex program longer than the program memory was cut");
		count = PORT_PROGRAM_SLOTS - address;
	}
	for (i = 0; i < count; i++)
	{
		memcpy(port_program_memory[address + i], program + 1 + 4 * i, 4 * sizeof(DWORD));
		port_program_decoded[address + i] = 0;
	}
	port_program_writes_constant = -1;
	port_program_four = -1;
	port_row_count = -1;
	if (address + count > port_program_loaded)
		port_program_loaded = address + count;
	port_program_start = address;
}

void port_program_select(DWORD address)
{
	port_program_start = address < PORT_PROGRAM_SLOTS ? address : 0;
	if (port_program_start != port_program_pure_at)
		port_program_writes_constant = -1;
	if (port_program_start != port_program_four_at)
		port_program_four = -1;
}

int port_program_ready(void)
{
	return port_program_loaded > port_program_start;
}

void port_program_counts(unsigned long *runs, unsigned long *faults)
{
	*runs = port_program_runs;
	*faults = port_program_faults;
}

/* the whole number a vertex program's address adds to a constant's: one
   that a long cannot hold (an infinity, no number), or any that leads out
   of the constants from every one of them, is one below them all */
static __inline long port_address_step(float address)
{
	return address > -256.0f && address < 256.0f ? (long)port_floorf(address) : -256;
}

static DWORD port_field(DWORD word, int bit, int bits)
{
	return (word >> bit) & ((1u << bits) - 1u);
}

/* an operand: its kind's register (a temporary, the instruction's input
   register or its constant), swizzled, negated */
static void port_operand(float out[4], DWORD kind, DWORD temporary, DWORD swizzle, DWORD negate,
	float const temporaries[16][4], float const *input, float const *constant)
{
	float const *source;
	float value[4];
	int i;
	switch (kind)
	{
	case 1: source = temporaries[temporary & 15]; break;
	case 2: source = input; break;
	case 3: source = constant; break;
	default: source = NULL; break;
	}
	for (i = 0; i < 4; i++)
		value[i] = source ? source[(swizzle >> (6 - 2 * i)) & 3] : 0.0f;
	for (i = 0; i < 4; i++)
		out[i] = negate ? -value[i] : value[i];
}

static void port_write(float destination[4], float const value[4], DWORD mask)
{
	int i;
	for (i = 0; i < 4; i++)
		if (mask & (8u >> i))
			destination[i] = value[i];
}

/* the clamped reciprocal: the reciprocal kept within the range the public
   descriptions give (about 5.42e-20 to 1.88e19 in size, its sign kept) */
static float port_rcc(float x)
{
	float r = 1.0f / x;
	float size = fabsf(r);
	if (size < 5.42101e-20f)
		size = 5.42101e-20f;
	else if (size > 1.884467e19f)
		size = 1.884467e19f;
	return r < 0.0f ? -size : size;
}

/* round 369: a product and a sum of two floats as the one host
   instruction with the first operand in the result register, for the two
   runners of one vertex below (the words' interpreter and the steps').
   Where both operands are NaNs the host keeps the one its result register
   held; the compiler takes a product and a sum as commutative and picks
   that register itself, so the plain C these runners had kept one NaN
   built at -O1 (the build the four-lane runners, the rows and the
   programs' code were matched to) and in some dot products the other at
   -O3 (round 368's finding: 98 of 44,338 random vertices). Written so,
   the NaN kept is the one named first at every level, in -O1's order:
   a product keeps A's; a sum of A and C keeps A's; a product with C added
   the product's; a dot product's first sum the first product's over the
   second's, then the third product's over the sum so far, then the
   fourth product's over that, or (with B's fourth part added) the sum's
   over B's fourth part. The values are the same instruction's either
   way. */
static inline float port_word_mul(float a, float b)
{
	float product = a;
#if defined(__i386__) || defined(__x86_64__)
	__asm__("mulss %1, %0" : "+x"(product) : "x"(b));
#else
	product = port_mul_ordered(a, b);   /* port/compat/not_x86 */
#endif
	/* lane 7's round 348: nothing times anything is nothing in the
	   graphics unit's multiplies, an infinity and a NaN too, as the public
	   descriptions of its vertex programs give it; the host's answer to
	   those is a NaN. The game's programs come to it: a length of 0 whose
	   reciprocal square root is infinite, times the zeros it was made of
	   (in the first level's opening 34 vertices had a colour that was no
	   number, and black triangles from it, that this makes numbers) */
	if (product != product && (a == 0.0f || b == 0.0f))
		return 0.0f;
	return product;
}

static inline float port_word_add(float a, float b)
{
#if defined(__i386__) || defined(__x86_64__)
	__asm__("addss %1, %0" : "+x"(a) : "x"(b));
#else
	a = port_add_ordered(a, b);
#endif
	return a;
}

/* the three-part dot product of A and B in that order (the sum so far) */
static inline float port_word_dot3(float const a[4], float const b[4])
{
	float const first = port_word_add(port_word_mul(a[0], b[0]), port_word_mul(a[1], b[1]));
	return port_word_add(port_word_mul(a[2], b[2]), first);
}

/* the words' interpreter (the reference): decodes every field of every
   instruction at every vertex */
static void port_program_outputs(float const outputs[16][4], int fog_written, int size_written,
	struct port_vertex_out *out);

static int port_program_run_words(float const inputs[PORT_VERTEX_REGISTERS][4], struct port_vertex_out *out,
	int *fog_out)
{
	float temporaries[16][4];
	float outputs[16][4];
	float address = 0.0f;
	DWORD pc = port_program_start, steps = 0;
	int i, fog_written = 0, size_written = 0;
	memset(temporaries, 0, sizeof(temporaries));
	for (i = 0; i < 16; i++)
	{
		outputs[i][0] = outputs[i][1] = outputs[i][2] = 0.0f;
		outputs[i][3] = 1.0f;
	}
	while (pc < port_program_loaded && steps++ < PORT_PROGRAM_SLOTS)
	{
		DWORD const *word = port_program_memory[pc];
		DWORD scalar_op = port_field(word[1], 25, 3), vector_op = port_field(word[1], 21, 4);
		long constant_index = (long)port_field(word[1], 13, 8);
		DWORD input = port_field(word[1], 9, 4);
		DWORD c_temporary = (port_field(word[2], 0, 2) << 2) | port_field(word[3], 30, 2);
		DWORD vector_mask = port_field(word[3], 24, 4), result_temporary = port_field(word[3], 20, 4);
		DWORD scalar_mask = port_field(word[3], 16, 4), output_mask = port_field(word[3], 12, 4);
		DWORD output_is_register = port_field(word[3], 11, 1), output_address = port_field(word[3], 3, 8);
		DWORD output_from_scalar = port_field(word[3], 2, 1), indexed = port_field(word[3], 1, 1);
		float a[4], b[4], c[4], vector[4], scalar[4], s;
		float const *constant;
		/* temporary 12 is the position output */
		memcpy(temporaries[12], outputs[0], sizeof(outputs[0]));
		if (indexed)
			constant_index += port_address_step(address);
		constant = constant_index >= 0 && constant_index < PORT_VERTEX_CONSTANTS ?
			port_graphics.vertex_constants[constant_index] : NULL;
		{
			static float const zero[4];
			if (!constant)
				constant = zero;
		}
		port_operand(a, port_field(word[2], 26, 2), port_field(word[2], 28, 4),
			(port_field(word[1], 6, 2) << 6) | (port_field(word[1], 4, 2) << 4) | (port_field(word[1], 2, 2) << 2) |
			port_field(word[1], 0, 2), port_field(word[1], 8, 1), temporaries, inputs[input & 15],
			constant);
		port_operand(b, port_field(word[2], 11, 2), port_field(word[2], 13, 4), port_field(word[2], 17, 8),
			port_field(word[2], 25, 1), temporaries, inputs[input & 15], constant);
		port_operand(c, port_field(word[3], 28, 2), c_temporary, port_field(word[2], 2, 8),
			port_field(word[2], 10, 1), temporaries, inputs[input & 15], constant);
		memset(vector, 0, sizeof(vector));
		switch (vector_op)
		{
		case 0: break;                                     /* none */
		case 1: memcpy(vector, a, sizeof(vector)); break;  /* move */
		/* round 369: the products and sums with their first operand named
		   (port_word_mul, port_word_add above) */
		case 2: for (i = 0; i < 4; i++) vector[i] = port_word_mul(a[i], b[i]); break;
		case 3: for (i = 0; i < 4; i++) vector[i] = port_word_add(a[i], c[i]); break;
		case 4: for (i = 0; i < 4; i++) vector[i] = port_word_add(port_word_mul(a[i], b[i]), c[i]); break;
		case 5: vector[0] = port_word_dot3(a, b);
			vector[1] = vector[2] = vector[3] = vector[0]; break;
		case 6: vector[0] = port_word_add(port_word_dot3(a, b), b[3]);
			vector[1] = vector[2] = vector[3] = vector[0]; break;
		case 7: vector[0] = port_word_add(port_word_mul(a[3], b[3]), port_word_dot3(a, b));
			vector[1] = vector[2] = vector[3] = vector[0]; break;
		case 8: vector[0] = 1.0f; vector[1] = port_word_mul(a[1], b[1]); vector[2] = a[2]; vector[3] = b[3]; break;
		case 9: for (i = 0; i < 4; i++) vector[i] = a[i] < b[i] ? a[i] : b[i]; break;
		case 10: for (i = 0; i < 4; i++) vector[i] = a[i] >= b[i] ? a[i] : b[i]; break;
		case 11: for (i = 0; i < 4; i++) vector[i] = a[i] < b[i] ? 1.0f : 0.0f; break;
		case 12: for (i = 0; i < 4; i++) vector[i] = a[i] >= b[i] ? 1.0f : 0.0f; break;
		case 13: address = a[0]; break;                    /* the address register */
		default:
			port_program_faults++;
			port_graphics_note("graphics: a vertex program operation the vertex stage does not know was skipped");
			break;
		}
		s = c[0];
		switch (scalar_op)
		{
		case 0: break;
		case 1: memcpy(scalar, c, sizeof(scalar)); break;
		case 2: scalar[0] = scalar[1] = scalar[2] = scalar[3] = 1.0f / s; break;
		case 3: scalar[0] = scalar[1] = scalar[2] = scalar[3] = port_rcc(s); break;
		case 4: scalar[0] = scalar[1] = scalar[2] = scalar[3] = 1.0f / sqrtf(fabsf(s)); break;
		case 5:
			scalar[0] = exp2f(port_floorf(s));
			scalar[1] = s - port_floorf(s);
			scalar[2] = exp2f(s);
			scalar[3] = 1.0f;
			break;
		case 6:
			if (s == 0.0f)
			{
				scalar[0] = scalar[2] = -INFINITY;
				scalar[1] = 1.0f;
			}
			else
			{
				float e = port_floorf(log2f(fabsf(s)));
				scalar[0] = e;
				scalar[1] = fabsf(s) / exp2f(e);
				scalar[2] = log2f(fabsf(s));
			}
			scalar[3] = 1.0f;
			break;
		case 7:
		{
			float power = c[3] < -127.9961f ? -127.9961f : c[3] > 127.9961f ? 127.9961f : c[3];
			scalar[0] = scalar[3] = 1.0f;
			scalar[1] = c[0] > 0.0f ? c[0] : 0.0f;
			scalar[2] = c[0] > 0.0f && c[1] > 0.0f ? powf(c[1], power) : 0.0f;
			break;
		}
		}
		if (scalar_op == 0)
			memset(scalar, 0, sizeof(scalar));
		/* the results: the vector one to its temporary, the scalar one to
		   its own, or to temporary 1 whenever the instruction has a vector
		   operation too, even one that writes only an output: the game's
		   own programs read it there (the window transform at the end of
		   the title scene's programs pairs the reciprocal of w with a
		   multiply into a texture output, and its last instruction reads
		   the reciprocal from temporary 1's w); one of them to an output
		   or a constant */
		if (vector_op && vector_op != 13 && vector_mask)
			port_write(temporaries[result_temporary], vector, vector_mask);
		if (scalar_op && scalar_mask)
			port_write(temporaries[vector_op ? 1 : result_temporary], scalar, scalar_mask);
		/* lane 7's round 348: temporary 12 is the position itself, so what
		   was just written to it is in output 0 before this instruction's
		   own output is written, and an output 0 written by the same
		   instruction stands (copied after the output, as before, the old
		   position went over the parts of it temporary 12 did not take: all
		   of them where a vector operation with no temporary of its own is
		   paired with a scalar one, whose result goes to temporary 1) */
		memcpy(outputs[0], temporaries[12], sizeof(outputs[0]));
		if (output_mask && (output_from_scalar ? scalar_op != 0 : vector_op != 0))
		{
			float const *value = output_from_scalar ? scalar : vector;
			if (output_is_register)
			{
				port_write(outputs[output_address & 15], value, output_mask);
				/* output 5 is the fog output, 6 the point size */
				if ((output_address & 15) == 5)
					fog_written = 1;
				if ((output_address & 15) == 6)
					size_written = 1;
			}
			else if (output_address < PORT_VERTEX_CONSTANTS)
				port_write(port_graphics.vertex_constants[output_address], value, output_mask);
		}
		if (word[3] & 1)
			break;
		pc++;
	}
	port_program_outputs((float const (*)[4])outputs, fog_written, size_written, out);
	*fog_out = fog_written;
	return 1;
}

/* the result of each vertex from its outputs */
static void port_program_outputs(float const outputs[16][4], int fog_written, int size_written,
	struct port_vertex_out *out)
{
	int i;
	out->x = outputs[0][0];
	out->y = outputs[0][1];
	out->z = outputs[0][2];
	out->w = outputs[0][3];
	for (i = 0; i < 4; i++)
		out->color[i] = outputs[3][i] < 0.0f ? 0.0f : outputs[3][i] > 1.0f ? 1.0f : outputs[3][i];
	for (i = 0; i < 4; i++)
		out->specular[i] = outputs[4][i] < 0.0f ? 0.0f : outputs[4][i] > 1.0f ? 1.0f : outputs[4][i];
	/* the texture coordinates: outputs 9 to 12 for stages 0 to 3 */
	for (i = 0; i < 16; i++)
		out->texture[i / 4][i % 4] = outputs[9 + i / 4][i % 4];
	/* the fog factor: output 5's first part (the outputs in the order the
	   game's programs and the public descriptions of the vertex programs
	   give: the position 0, the two colours 3 and 4, the fog 5, the
	   texture coordinates 9 to 12). A program that wrote none leaves the
	   pixel as it is: a factor of 1 (the port's choice), counted; one that
	   is no finite number is brought to an end (port_fog_end) */
	out->fog = fog_written ? port_fog_end(outputs[5][0]) : 1.0f;
	/* a point's size: output 6's first part (the point size output, in
	   the public descriptions' order; the weather's points pass their
	   size to the program in the position's fourth part,
	   view_projection_and_weather.cpp), in pixels; a program that writes none draws a
	   point one pixel square (the port's choice: the game names no point
	   size state) */
	out->point_size = size_written ? outputs[6][0] : 1.0f;
	if (port_two_sided())
		for (i = 0; i < 8; i++)
		{
			float const part = outputs[7 + i / 4][i % 4];
			out->back[i / 4][i % 4] = part < 0.0f ? 0.0f : part > 1.0f ? 1.0f : part;
		}
}

/* round 352: an instruction's fields, once */
static void port_program_decode(DWORD pc)
{
	DWORD const *word = port_program_memory[pc];
	struct port_program_step *step = &port_program_steps[pc];
	DWORD a_swizzle = (port_field(word[1], 6, 2) << 6) | (port_field(word[1], 4, 2) << 4) |
		(port_field(word[1], 2, 2) << 2) | port_field(word[1], 0, 2);
	DWORD b_swizzle = port_field(word[2], 17, 8), c_swizzle = port_field(word[2], 2, 8);
	int i;
	memset(step, 0, sizeof(*step));
	step->scalar_op = (unsigned char)port_field(word[1], 25, 3);
	step->vector_op = (unsigned char)port_field(word[1], 21, 4);
	step->constant_index = (long)port_field(word[1], 13, 8);
	step->input = (unsigned char)port_field(word[1], 9, 4);
	step->a.kind = (unsigned char)port_field(word[2], 26, 2);
	step->a.temporary = (unsigned char)port_field(word[2], 28, 4);
	step->a.negate = (unsigned char)port_field(word[1], 8, 1);
	step->b.kind = (unsigned char)port_field(word[2], 11, 2);
	step->b.temporary = (unsigned char)port_field(word[2], 13, 4);
	step->b.negate = (unsigned char)port_field(word[2], 25, 1);
	step->c.kind = (unsigned char)port_field(word[3], 28, 2);
	step->c.temporary = (unsigned char)((port_field(word[2], 0, 2) << 2) | port_field(word[3], 30, 2));
	step->c.negate = (unsigned char)port_field(word[2], 10, 1);
	for (i = 0; i < 4; i++)
	{
		step->a.swizzle[i] = (unsigned char)((a_swizzle >> (6 - 2 * i)) & 3);
		step->b.swizzle[i] = (unsigned char)((b_swizzle >> (6 - 2 * i)) & 3);
		step->c.swizzle[i] = (unsigned char)((c_swizzle >> (6 - 2 * i)) & 3);
	}
	step->vector_mask = (unsigned char)port_field(word[3], 24, 4);
	step->result_temporary = (unsigned char)port_field(word[3], 20, 4);
	step->scalar_mask = (unsigned char)port_field(word[3], 16, 4);
	step->output_mask = (unsigned char)port_field(word[3], 12, 4);
	step->output_is_register = (unsigned char)port_field(word[3], 11, 1);
	step->output_address = port_field(word[3], 3, 8);
	step->output_from_scalar = (unsigned char)port_field(word[3], 2, 1);
	step->indexed = (unsigned char)port_field(word[3], 1, 1);
	step->last = (unsigned char)(word[3] & 1);
	/* the operands the operations read: the vector operation's (none
	   for 0; A for the move and the address; A and C for the add; all
	   three for the multiply-add; A and B for the others, and an
	   operation not known reads none), the scalar operation's C */
	switch (step->vector_op)
	{
	case 0: break;
	case 1: case 13: step->reads |= 1; break;
	case 3: step->reads |= 1 | 4; break;
	case 4: step->reads |= 1 | 2 | 4; break;
	default:
		if (step->vector_op <= 12)
			step->reads |= 1 | 2;
		break;
	}
	if (step->scalar_op)
		step->reads |= 4;
	/* temporary 12 mirrors the position (the words' interpreter copies
	   the position into it before each instruction): needed where an
	   operand read reads it or a result is written into it */
	step->position = ((step->reads & 1) && step->a.kind == 1 && step->a.temporary == 12) ||
		((step->reads & 2) && step->b.kind == 1 && step->b.temporary == 12) ||
		((step->reads & 4) && step->c.kind == 1 && step->c.temporary == 12) || step->result_temporary == 12;
	port_program_decoded[pc] = 1;
}

/* an operand, as port_operand reads it (none reads zeros, negated to
   minus zero as there) */
static inline void port_program_fetch(float out[4], struct port_program_operand const *operand,
	float const temporaries[16][4], float const *input, float const *constant)
{
	static float const zero[4];
	float const *source = operand->kind == 1 ? temporaries[operand->temporary] : operand->kind == 2 ? input :
		operand->kind == 3 ? constant : zero;
	float value[4];
	int i;
	for (i = 0; i < 4; i++)
		value[i] = source[operand->swizzle[i]];
	if (operand->negate)
		for (i = 0; i < 4; i++)
			out[i] = -value[i];
	else
		for (i = 0; i < 4; i++)
			out[i] = value[i];
}

/* round 352: one vertex through the decoded instructions: the words'
   interpreter's steps, in its order, on the fields taken out once */
static int port_program_run_steps(float const inputs[PORT_VERTEX_REGISTERS][4], struct port_vertex_out *out,
	int *fog_out)
{
	float temporaries[16][4];
	float outputs[16][4];
	float address = 0.0f;
	DWORD pc = port_program_start, steps = 0;
	int i, fog_written = 0, size_written = 0;
	memset(temporaries, 0, sizeof(temporaries));
	for (i = 0; i < 16; i++)
	{
		outputs[i][0] = outputs[i][1] = outputs[i][2] = 0.0f;
		outputs[i][3] = 1.0f;
	}
	while (pc < port_program_loaded && steps++ < PORT_PROGRAM_SLOTS)
	{
		struct port_program_step const *step;
		float a[4], b[4], c[4], vector[4], scalar[4], s;
		float const *constant, *input;
		long constant_index;
		DWORD vector_op, scalar_op;
		if (!port_program_decoded[pc])
			port_program_decode(pc);
		step = &port_program_steps[pc];
		vector_op = step->vector_op;
		scalar_op = step->scalar_op;
		/* temporary 12 is the position output (copied only where the
		   instruction reads or writes it: it is read nowhere else) */
		if (step->position)
			memcpy(temporaries[12], outputs[0], sizeof(outputs[0]));
		constant_index = step->constant_index;
		if (step->indexed)
			constant_index += port_address_step(address);
		{
			static float const zero[4];
			constant = constant_index >= 0 && constant_index < PORT_VERTEX_CONSTANTS ?
				port_graphics.vertex_constants[constant_index] : zero;
		}
		input = inputs[step->input];
		/* only the operands the operations read (the others have no
		   effect) */
		if (step->reads & 1)
			port_program_fetch(a, &step->a, (float const (*)[4])temporaries, input, constant);
		if (step->reads & 2)
			port_program_fetch(b, &step->b, (float const (*)[4])temporaries, input, constant);
		if (step->reads & 4)
			port_program_fetch(c, &step->c, (float const (*)[4])temporaries, input, constant);
		/* the vector result is all written by operations 1 to 12; else
		   zeros, as the words' interpreter has it */
		if (vector_op == 0 || vector_op > 12)
			memset(vector, 0, sizeof(vector));
		switch (vector_op)
		{
		case 0: break;                                     /* none */
		case 1: memcpy(vector, a, sizeof(vector)); break;  /* move */
		/* round 369: the products and sums with their first operand named
		   (port_word_mul, port_word_add above) */
		case 2: for (i = 0; i < 4; i++) vector[i] = port_word_mul(a[i], b[i]); break;
		case 3: for (i = 0; i < 4; i++) vector[i] = port_word_add(a[i], c[i]); break;
		case 4: for (i = 0; i < 4; i++) vector[i] = port_word_add(port_word_mul(a[i], b[i]), c[i]); break;
		case 5: vector[0] = port_word_dot3(a, b);
			vector[1] = vector[2] = vector[3] = vector[0]; break;
		case 6: vector[0] = port_word_add(port_word_dot3(a, b), b[3]);
			vector[1] = vector[2] = vector[3] = vector[0]; break;
		case 7: vector[0] = port_word_add(port_word_mul(a[3], b[3]), port_word_dot3(a, b));
			vector[1] = vector[2] = vector[3] = vector[0]; break;
		case 8: vector[0] = 1.0f; vector[1] = port_word_mul(a[1], b[1]); vector[2] = a[2]; vector[3] = b[3]; break;
		case 9: for (i = 0; i < 4; i++) vector[i] = a[i] < b[i] ? a[i] : b[i]; break;
		case 10: for (i = 0; i < 4; i++) vector[i] = a[i] >= b[i] ? a[i] : b[i]; break;
		case 11: for (i = 0; i < 4; i++) vector[i] = a[i] < b[i] ? 1.0f : 0.0f; break;
		case 12: for (i = 0; i < 4; i++) vector[i] = a[i] >= b[i] ? 1.0f : 0.0f; break;
		case 13: address = a[0]; break;                    /* the address register */
		default:
			port_program_faults++;
			port_graphics_note("graphics: a vertex program operation the vertex stage does not know was skipped");
			break;
		}
		/* the scalar result is read only when there is a scalar
		   operation, which writes all of it */
		switch (scalar_op)
		{
		case 0: break;
		case 1: memcpy(scalar, c, sizeof(scalar)); break;
		case 2: s = c[0]; scalar[0] = scalar[1] = scalar[2] = scalar[3] = 1.0f / s; break;
		case 3: s = c[0]; scalar[0] = scalar[1] = scalar[2] = scalar[3] = port_rcc(s); break;
		case 4: s = c[0]; scalar[0] = scalar[1] = scalar[2] = scalar[3] = 1.0f / sqrtf(fabsf(s)); break;
		case 5:
			s = c[0];
			scalar[0] = exp2f(port_floorf(s));
			scalar[1] = s - port_floorf(s);
			scalar[2] = exp2f(s);
			scalar[3] = 1.0f;
			break;
		case 6:
			s = c[0];
			if (s == 0.0f)
			{
				scalar[0] = scalar[2] = -INFINITY;
				scalar[1] = 1.0f;
			}
			else
			{
				float e = port_floorf(log2f(fabsf(s)));
				scalar[0] = e;
				scalar[1] = fabsf(s) / exp2f(e);
				scalar[2] = log2f(fabsf(s));
			}
			scalar[3] = 1.0f;
			break;
		case 7:
		{
			float power = c[3] < -127.9961f ? -127.9961f : c[3] > 127.9961f ? 127.9961f : c[3];
			scalar[0] = scalar[3] = 1.0f;
			scalar[1] = c[0] > 0.0f ? c[0] : 0.0f;
			scalar[2] = c[0] > 0.0f && c[1] > 0.0f ? powf(c[1], power) : 0.0f;
			break;
		}
		}
		/* the results, as the words' interpreter writes them */
		if (vector_op && vector_op != 13 && step->vector_mask)
			port_write(temporaries[step->result_temporary], vector, step->vector_mask);
		if (scalar_op && step->scalar_mask)
			port_write(temporaries[vector_op ? 1 : step->result_temporary], scalar, step->scalar_mask);
		if (step->result_temporary == 12)
			memcpy(outputs[0], temporaries[12], sizeof(outputs[0]));
		if (step->output_mask && (step->output_from_scalar ? scalar_op != 0 : vector_op != 0))
		{
			float const *value = step->output_from_scalar ? scalar : vector;
			DWORD output_address = step->output_address;
			if (step->output_is_register)
			{
				port_write(outputs[output_address & 15], value, step->output_mask);
				/* output 5 is the fog output, 6 the point size */
				if ((output_address & 15) == 5)
					fog_written = 1;
				if ((output_address & 15) == 6)
					size_written = 1;
			}
			else if (output_address < PORT_VERTEX_CONSTANTS)
				port_write(port_graphics.vertex_constants[output_address], value, step->output_mask);
		}
		if (step->last)
			break;
		pc++;
	}
	port_program_outputs((float const (*)[4])outputs, fog_written, size_written, out);
	*fog_out = fog_written;
	return 1;
}

/* round 352: whether the selected program writes a constant (an output
   to a constant in an instruction that has the result it outputs), from
   its start to its last instruction in the order it runs; such a program
   changes what the next vertex reads, so neither the check nor a draw's
   reuse of a vertex may run it again */
int port_program_writes_constants(void)
{
	DWORD pc = port_program_start, steps = 0;
	int writes = 0;
	if (port_program_writes_constant >= 0 && port_program_pure_at == port_program_start)
		return port_program_writes_constant;
	while (pc < port_program_loaded && steps++ < PORT_PROGRAM_SLOTS)
	{
		struct port_program_step const *step;
		if (!port_program_decoded[pc])
			port_program_decode(pc);
		step = &port_program_steps[pc];
		if (step->output_mask && !step->output_is_register &&
			(step->output_from_scalar ? step->scalar_op != 0 : step->vector_op != 0))
			writes = 1;
		if (step->last)
			break;
		pc++;
	}
	port_program_writes_constant = writes;
	port_program_pure_at = port_program_start;
	return writes;
}

static int port_program_mode_asked(void)
{
	if (port_program_mode < 0)
	{
		char const *asked = getenv("HALO2_PORT_VERTEX_PLAN");
		port_program_mode = !asked || !*asked ? 1 : !strcmp(asked, "check") ? 2 : !strcmp(asked, "0") ? 0 : 1;
	}
	return port_program_mode;
}

/* round 358: the four-float groups of a vertex's result that the
   four-lane run writes whole (the position, the colours, each texture
   coordinate) lie four floats in a row */
typedef char port_vertex_out_groups[offsetof(struct port_vertex_out, w) == offsetof(struct port_vertex_out, x) + 12 &&
	offsetof(struct port_vertex_out, color) == offsetof(struct port_vertex_out, x) + 16 &&
	sizeof(((struct port_vertex_out *)0)->texture[0]) == 16 ? 1 : -1];

/* round 357: four vertices at once (lane 2's round 242, request 4). The
   decoded steps run on four vertices together, one vertex a lane of the
   host's four-wide float registers, so each step's operand fetch, test
   and switch are paid once for four vertices. Each lane's arithmetic is
   the same operations in the same order as port_program_run_steps (the
   host's floats are single-precision SSE there too), so each vertex comes
   out the same, bit for bit: the minimum is the instruction's own (a < b ?
   a : b), the maximum and the compares take a mask (a >= b), the scalar
   operations run lane by lane through the same code. Only a program that
   writes no constant and whose operations are all known runs this way (the
   others one vertex at a time, as before). HALO2_PORT_VERTEX_FOUR=0 keeps
   every vertex to itself; HALO2_PORT_VERTEX_PLAN=check compares each lane
   with the words' interpreter, and the vertex reuse's check (which runs a
   reused vertex again by itself) compares it with the one-vertex run. */
int port_program_four_ready(void)
{
	static int asked = -1;
	DWORD pc = port_program_start, steps = 0, inputs = 0, temporaries = 0;
	int ready = 1;
	if (asked < 0)
	{
		char const *four = getenv("HALO2_PORT_VERTEX_FOUR");
		char const *wide = getenv("HALO2_PORT_VERTEX_WIDE");
		asked = !(four && !strcmp(four, "0"));
		port_program_wide = !(wide && !strcmp(wide, "0"));
	}
	if (!asked || port_program_mode_asked() == 0)
		return 0;
	if (port_program_four >= 0 && port_program_four_at == port_program_start)
		return port_program_four;
	if (port_program_writes_constants())
		ready = 0;
	while (ready && pc < port_program_loaded && steps++ < PORT_PROGRAM_SLOTS)
	{
		struct port_program_step const *step;
		if (!port_program_decoded[pc])
			port_program_decode(pc);
		step = &port_program_steps[pc];
		if (step->vector_op > 13)
			ready = 0;
		if (((step->reads & 1) && step->a.kind == 2) || ((step->reads & 2) && step->b.kind == 2) ||
			((step->reads & 4) && step->c.kind == 2))
			inputs |= 1u << step->input;
		if ((step->reads & 1) && step->a.kind == 1)
			temporaries |= 1u << step->a.temporary;
		if ((step->reads & 2) && step->b.kind == 1)
			temporaries |= 1u << step->b.temporary;
		if ((step->reads & 4) && step->c.kind == 1)
			temporaries |= 1u << step->c.temporary;
		if (step->last)
			break;
		pc++;
	}
	port_program_four = ready;
	port_program_four_inputs = inputs;
	port_program_four_temporaries = temporaries;
	port_program_four_steps = steps;
	port_program_four_at = port_program_start;
	return ready;
}

/* an operand for four lanes: each of its parts the source's part its
   swizzle names (none reads zeros), negated by the sign bit as the
   one-vertex fetch negates */
static inline void port_four_fetch(__m128 out[4], struct port_program_operand const *operand,
	__m128 const temporaries[16][4], __m128 const input[4], __m128 const constant[4])
{
	static __m128 const zeros[4];
	/* round 358: the source once, then its parts */
	__m128 const *source = operand->kind == 1 ? temporaries[operand->temporary] : operand->kind == 2 ? input :
		operand->kind == 3 ? constant : zeros;
	int i;
	for (i = 0; i < 4; i++)
		out[i] = source[operand->swizzle[i]];
	if (operand->negate)
	{
		__m128 const sign = _mm_set1_ps(-0.0f);
		for (i = 0; i < 4; i++)
			out[i] = _mm_xor_ps(out[i], sign);
	}
}

static inline void port_four_write(__m128 destination[4], __m128 const value[4], DWORD mask)
{
	int i;
	for (i = 0; i < 4; i++)
		if (mask & (8u >> i))
			destination[i] = value[i];
}

/* a scalar operation on one lane, as port_program_run_steps has it */
static void port_four_scalar(DWORD scalar_op, float const c[4], float scalar[4])
{
	float s;
	switch (scalar_op)
	{
	case 1: memcpy(scalar, c, 4 * sizeof(float)); break;
	case 2: s = c[0]; scalar[0] = scalar[1] = scalar[2] = scalar[3] = 1.0f / s; break;
	case 3: s = c[0]; scalar[0] = scalar[1] = scalar[2] = scalar[3] = port_rcc(s); break;
	case 4: s = c[0]; scalar[0] = scalar[1] = scalar[2] = scalar[3] = 1.0f / sqrtf(fabsf(s)); break;
	case 5:
		s = c[0];
		scalar[0] = exp2f(port_floorf(s));
		scalar[1] = s - port_floorf(s);
		scalar[2] = exp2f(s);
		scalar[3] = 1.0f;
		break;
	case 6:
		s = c[0];
		if (s == 0.0f)
		{
			scalar[0] = scalar[2] = -INFINITY;
			scalar[1] = 1.0f;
		}
		else
		{
			float e = port_floorf(log2f(fabsf(s)));
			scalar[0] = e;
			scalar[1] = fabsf(s) / exp2f(e);
			scalar[2] = log2f(fabsf(s));
		}
		scalar[3] = 1.0f;
		break;
	case 7:
	{
		float power = c[3] < -127.9961f ? -127.9961f : c[3] > 127.9961f ? 127.9961f : c[3];
		scalar[0] = scalar[3] = 1.0f;
		scalar[1] = c[0] > 0.0f ? c[0] : 0.0f;
		scalar[2] = c[0] > 0.0f && c[1] > 0.0f ? powf(c[1], power) : 0.0f;
		break;
	}
	default: scalar[0] = scalar[1] = scalar[2] = scalar[3] = 0.0f; break;
	}
}

/* round 358: scalar operations 1 to 4 (the move, the reciprocal, the
   clamped reciprocal, the reciprocal square root) on all four lanes at
   once: each lane the one-vertex code's operations on that lane's c[0]
   (the move: c itself), in the same order. The division and the square
   root are the single-precision ones of the one-vertex code (one rounding
   each, a lane at a time or four at once alike), the size the sign bit
   cleared (as fabsf), the clamp's tests the same ordered compares (false
   for a NaN, which keeps its size), the sign put back by the sign bit (as
   the one-vertex code's negation). The other operations (the powers of
   two, the logarithm and the lighting one) stay lane by lane through
   port_four_scalar, since they call the C library. Every float's bits
   come out as port_four_scalar gives them (round 358 compared the two for
   all 2^32 values of c[0]). */
static void port_four_scalar_wide(DWORD scalar_op, __m128 const c[4], __m128 scalar[4])
{
	__m128 const one = _mm_set1_ps(1.0f), sign = _mm_set1_ps(-0.0f);
	__m128 r;
	switch (scalar_op)
	{
	case 1:
		scalar[0] = c[0];
		scalar[1] = c[1];
		scalar[2] = c[2];
		scalar[3] = c[3];
		return;
	case 2:
		r = _mm_div_ps(one, c[0]);
		break;
	case 3:
	{
		__m128 const least = _mm_set1_ps(5.42101e-20f), most = _mm_set1_ps(1.884467e19f);
		__m128 size, below, above;
		r = _mm_div_ps(one, c[0]);
		size = _mm_andnot_ps(sign, r);
		below = _mm_cmplt_ps(size, least);
		size = _mm_or_ps(_mm_and_ps(below, least), _mm_andnot_ps(below, size));
		above = _mm_cmpgt_ps(size, most);
		size = _mm_or_ps(_mm_and_ps(above, most), _mm_andnot_ps(above, size));
		r = _mm_xor_ps(size, _mm_and_ps(_mm_cmplt_ps(r, _mm_setzero_ps()), sign));
		break;
	}
	default:
		r = _mm_div_ps(one, _mm_sqrt_ps(_mm_andnot_ps(sign, c[0])));
		break;
	}
	scalar[0] = scalar[1] = scalar[2] = scalar[3] = r;
}

/* round 366: a product and a sum whose machine instruction keeps the
   first operand where both are NaNs. The host's multiply and add keep
   the NaN of the operand their result register held; the compiler takes
   these operations as commutative and chooses that register itself, so
   the same C can keep either NaN depending on the code around it (the
   rows' first build kept the second operand's in about 1% of the random
   programs' vertices, all of them products and sums of two NaNs). Written
   as the one instruction with the first operand in the result register,
   the NaN kept is the one the source names first, which is the one the
   words' interpreter keeps in these operations (and round 358's order of
   the dot products' sums); the value is the same instruction's either
   way. Round 370: round 365's runner takes them too: its own products and
   sums, in plain C, kept the interpreter's NaN on the Linux build and
   the other one in about 1% of the random programs' vertices built for
   Windows (host/program_test.c, run there for the first time). Lane 7's
   round 348: a lane with a 0 among its two operands is 0 whatever the
   other is, as in port_word_mul; only a product that is no number is
   looked at again. */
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

/* round 365: a block of up to PORT_PROGRAM_GROUPS groups of four vertices
   through the decoded instructions (lane l of group g reads
   inputs[4 * g + l] and fills outs[4 * g + l]); the caller has asked
   port_program_four_ready. Each step is taken out of the program once for
   the whole block (its decoded fields, its operand tests, a constant that
   is not indexed made four-wide) and then run on each group in turn, so a
   group's lanes go through the same operations in the same order as round
   357's four-lane run (and so as one vertex alone): each vertex comes out
   the same, bit for bit, whatever block it is run in. Round 364's
   profile of map C had this function at about 22% of the main thread's
   processor time on Vulkan, most of it the work every step did again for
   each four vertices. */
#define PORT_PROGRAM_GROUPS (PORT_PROGRAM_BLOCK / 4)
static void port_program_run_steps_block(float const (*const inputs[])[4], struct port_vertex_out *const outs[],
	int groups, int *fog_out)
{
	__m128 temporaries[PORT_PROGRAM_GROUPS][16][4], outputs[PORT_PROGRAM_GROUPS][16][4];
	__m128 input[PORT_PROGRAM_GROUPS][PORT_VERTEX_REGISTERS][4];
	float address[PORT_PROGRAM_GROUPS][4];
	DWORD pc = port_program_start, steps = 0, read = port_program_four_inputs;
	int i, l, g, fog_written = 0, size_written = 0;
	__m128 const zero = _mm_setzero_ps(), one = _mm_set1_ps(1.0f);
	for (g = 0; g < groups; g++)
	{
		float const (*const *lanes)[4] = inputs + 4 * g;
		address[g][0] = address[g][1] = address[g][2] = address[g][3] = 0.0f;
		/* round 358: the temporaries start at zero where the program reads
		   them (one it never reads cannot change a result; temporary 12,
		   the position, is filled from output 0 before each step that reads
		   or writes it), and the outputs (0, 0, 0, 1) where a result reads
		   them (the position 0, the colours 3 and 4, the fog 5, the point
		   size 6, the texture coordinates 9 to 12) */
		for (i = 0; i < 16; i++)
		{
			if (port_program_four_temporaries & (1u << i))
				temporaries[g][i][0] = temporaries[g][i][1] = temporaries[g][i][2] = temporaries[g][i][3] = zero;
			if (i == 1 || i == 2 || i > 12)
				continue;
			outputs[g][i][0] = outputs[g][i][1] = outputs[g][i][2] = zero;
			outputs[g][i][3] = one;
		}
		/* the input registers the program reads, lane by lane into parts */
		for (i = 0; i < PORT_VERTEX_REGISTERS; i++)
			if (read & (1u << i))
			{
				__m128 x = _mm_loadu_ps(lanes[0][i]), y = _mm_loadu_ps(lanes[1][i]);
				__m128 z = _mm_loadu_ps(lanes[2][i]), w = _mm_loadu_ps(lanes[3][i]);
				_MM_TRANSPOSE4_PS(x, y, z, w);
				input[g][i][0] = x;
				input[g][i][1] = y;
				input[g][i][2] = z;
				input[g][i][3] = w;
			}
	}
	while (pc < port_program_loaded && steps++ < PORT_PROGRAM_SLOTS)
	{
		struct port_program_step const *step;
		__m128 shared[4];
		DWORD vector_op, scalar_op, output_address = 0;
		int reads_constant, writes_vector, writes_scalar, writes_output, wide;
		if (!port_program_decoded[pc])
			port_program_decode(pc);
		step = &port_program_steps[pc];
		vector_op = step->vector_op;
		scalar_op = step->scalar_op;
		reads_constant = ((step->reads & 1) && step->a.kind == 3) || ((step->reads & 2) && step->b.kind == 3) ||
			((step->reads & 4) && step->c.kind == 3);
		if (reads_constant && !step->indexed)
		{
			/* one constant for all four lanes and for every group of the
			   block, each part the same in every lane (as the gather below
			   gives it) */
			static float const none[4];
			float const *row = step->constant_index >= 0 && step->constant_index < PORT_VERTEX_CONSTANTS ?
				port_graphics.vertex_constants[step->constant_index] : none;
			for (i = 0; i < 4; i++)
				shared[i] = _mm_set1_ps(row[i]);
		}
		/* what the step writes, the same for every group */
		writes_vector = vector_op && vector_op != 13 && step->vector_mask;
		writes_scalar = scalar_op && step->scalar_mask;
		writes_output = step->output_mask && step->output_is_register &&
			(step->output_from_scalar ? scalar_op != 0 : vector_op != 0);
		if (writes_output)
		{
			output_address = step->output_address & 15;
			if (output_address == 5)
				fog_written = 1;
			if (output_address == 6)
				size_written = 1;
		}
		wide = scalar_op && scalar_op <= 4 && port_program_wide;
		for (g = 0; g < groups; g++)
		{
			__m128 (*const temporary)[4] = temporaries[g];
			__m128 a[4], b[4], c[4], vector[4], scalar[4], gathered[4];
			__m128 const *constant = shared;
			if (step->position)
				memcpy(temporary[12], outputs[g][0], sizeof(outputs[g][0]));
			if (reads_constant && step->indexed)
			{
				static float const none[4];
				float const *lane[4];
				for (l = 0; l < 4; l++)
				{
					long constant_index = step->constant_index + port_address_step(address[g][l]);
					lane[l] = constant_index >= 0 && constant_index < PORT_VERTEX_CONSTANTS ?
						port_graphics.vertex_constants[constant_index] : none;
				}
				for (i = 0; i < 4; i++)
					gathered[i] = _mm_setr_ps(lane[0][i], lane[1][i], lane[2][i], lane[3][i]);
				constant = gathered;
			}
			if (step->reads & 1)
				port_four_fetch(a, &step->a, (__m128 const (*)[4])temporary, input[g][step->input], constant);
			if (step->reads & 2)
				port_four_fetch(b, &step->b, (__m128 const (*)[4])temporary, input[g][step->input], constant);
			if (step->reads & 4)
				port_four_fetch(c, &step->c, (__m128 const (*)[4])temporary, input[g][step->input], constant);
			switch (vector_op)
			{
			case 1: for (i = 0; i < 4; i++) vector[i] = a[i]; break;
			case 2: for (i = 0; i < 4; i++) vector[i] = port_row_mul(a[i], b[i]); break;
			case 3: for (i = 0; i < 4; i++) vector[i] = port_row_add(a[i], c[i]); break;
			case 4: for (i = 0; i < 4; i++) vector[i] = port_row_add(port_row_mul(a[i], b[i]), c[i]); break;
			/* the dot products' sums in the rows' operand order, which
			   keeps the words' interpreter's NaN (round 358 found the order
			   by random programs) */
			case 5: case 6: case 7:
				vector[0] = port_row_add(port_row_mul(a[2], b[2]), port_row_add(port_row_mul(a[0], b[0]),
					port_row_mul(a[1], b[1])));
				if (vector_op == 6)
					vector[0] = port_row_add(vector[0], b[3]);
				else if (vector_op == 7)
					vector[0] = port_row_add(port_row_mul(a[3], b[3]), vector[0]);
				vector[1] = vector[2] = vector[3] = vector[0];
				break;
			case 8: vector[0] = one; vector[1] = port_row_mul(a[1], b[1]); vector[2] = a[2]; vector[3] = b[3]; break;
			case 9: for (i = 0; i < 4; i++) vector[i] = _mm_min_ps(a[i], b[i]); break;
			case 10:
				for (i = 0; i < 4; i++)
				{
					__m128 m = _mm_cmpge_ps(a[i], b[i]);
					vector[i] = _mm_or_ps(_mm_and_ps(m, a[i]), _mm_andnot_ps(m, b[i]));
				}
				break;
			case 11: for (i = 0; i < 4; i++) vector[i] = _mm_and_ps(_mm_cmplt_ps(a[i], b[i]), one); break;
			case 12: for (i = 0; i < 4; i++) vector[i] = _mm_and_ps(_mm_cmpge_ps(a[i], b[i]), one); break;
			case 13:
				_mm_storeu_ps(address[g], a[0]);
				vector[0] = vector[1] = vector[2] = vector[3] = zero;
				break;
			default: vector[0] = vector[1] = vector[2] = vector[3] = zero; break;
			}
			if (wide)
			{
				port_four_scalar_wide(scalar_op, c, scalar);
				port_program_wide_steps++;
			}
			else if (scalar_op)
			{
				float parts[4][4], lane[4], result[4][4];
				for (i = 0; i < 4; i++)
					_mm_storeu_ps(parts[i], c[i]);
				for (l = 0; l < 4; l++)
				{
					for (i = 0; i < 4; i++)
						lane[i] = parts[i][l];
					port_four_scalar(scalar_op, lane, result[l]);
				}
				for (i = 0; i < 4; i++)
					scalar[i] = _mm_setr_ps(result[0][i], result[1][i], result[2][i], result[3][i]);
				port_program_lane_steps++;
			}
			if (writes_vector)
				port_four_write(temporary[step->result_temporary], vector, step->vector_mask);
			if (writes_scalar)
				port_four_write(temporary[vector_op ? 1 : step->result_temporary], scalar, step->scalar_mask);
			if (step->result_temporary == 12)
				memcpy(outputs[g][0], temporary[12], sizeof(outputs[g][0]));
			if (writes_output)
				port_four_write(outputs[g][output_address], step->output_from_scalar ? scalar : vector,
					step->output_mask);
		}
		if (step->last)
			break;
		pc++;
	}
	/* round 358: each vertex's result straight from the lanes, as
	   port_program_outputs makes it from one vertex's outputs: each of its
	   four-float groups (the position from output 0, the colours from 3
	   and 4, the texture coordinates from 9 to 12) one lane of that
	   output's parts turned round, the colours kept within 0 and 1 on all
	   lanes at once by the same tests (x < 0 gives 0, else x > 1 gives 1,
	   else x, a NaN kept), the fog factor (output 5's first part, or 1)
	   and the point size (output 6's first part, or 1) a lane each */
	for (g = 0; g < groups; g++)
	{
		struct port_vertex_out *const *lanes = outs + 4 * g;
		float fog[4], size[4];
		int const parts = port_two_sided() ? 9 : 7;
		for (i = 0; i < parts; i++)
		{
			static unsigned char const from[9] = { 0, 3, 4, 9, 10, 11, 12, 7, 8 };
			static size_t const place[9] = { offsetof(struct port_vertex_out, x),
				offsetof(struct port_vertex_out, color), offsetof(struct port_vertex_out, specular),
				offsetof(struct port_vertex_out, texture[0]), offsetof(struct port_vertex_out, texture[1]),
				offsetof(struct port_vertex_out, texture[2]), offsetof(struct port_vertex_out, texture[3]),
				offsetof(struct port_vertex_out, back[0]), offsetof(struct port_vertex_out, back[1]) };
			__m128 x = outputs[g][from[i]][0], y = outputs[g][from[i]][1];
			__m128 z = outputs[g][from[i]][2], w = outputs[g][from[i]][3];
			_MM_TRANSPOSE4_PS(x, y, z, w);
			if (i == 1 || i == 2 || i > 6)
			{
				__m128 v[4];
				int k;
				v[0] = x, v[1] = y, v[2] = z, v[3] = w;
				for (k = 0; k < 4; k++)
				{
					__m128 above = _mm_cmpgt_ps(v[k], one), below = _mm_cmplt_ps(v[k], zero);
					v[k] = _mm_andnot_ps(below, _mm_or_ps(_mm_and_ps(above, one), _mm_andnot_ps(above, v[k])));
				}
				x = v[0], y = v[1], z = v[2], w = v[3];
			}
			_mm_storeu_ps((float *)((char *)lanes[0] + place[i]), x);
			_mm_storeu_ps((float *)((char *)lanes[1] + place[i]), y);
			_mm_storeu_ps((float *)((char *)lanes[2] + place[i]), z);
			_mm_storeu_ps((float *)((char *)lanes[3] + place[i]), w);
		}
		_mm_storeu_ps(fog, fog_written ? port_fog_ends(outputs[g][5][0]) : one);
		_mm_storeu_ps(size, size_written ? outputs[g][6][0] : one);
		for (l = 0; l < 4; l++)
		{
			lanes[l]->fog = fog[l];
			lanes[l]->point_size = size[l];
		}
	}
	*fog_out = fog_written;
}

/* round 366: the block in rows. Round 365's block runner still chose each
   operand's source by its kind and copied its parts by the swizzle for
   every group of four (on map C on Vulkan the runner was about 27% of
   the main thread's processor time, most of it that fetch and the
   per-group tests). Here each part (x, y, z or w) of each register of the
   block is one row: a host register for each group, the group's four
   vertices one a lane. The rows: the temporaries' 64 (temporary t's part
   p at 4t + p), the outputs' 64, the input registers' 64, the step's
   constant's four and four rows of zeros (an operand of no kind). Each
   step of the program is planned once (port_program_plan_rows: the row
   each part of each operand reads, its sign, the parts of each result
   something takes, the rows each result goes to, and the program's fog
   and point size outputs), the plan kept until a program is loaded or
   another one selected; a block then runs each step by its operation
   over its parts and the block's groups, each operand read where it lies
   (its row, its sign bit flipped by an exclusive or with the plan's
   sign, which is 0 for an operand not negated). The operations are round
   365's, in the same order and form on each group's lanes, the results
   written in its order (the vector one, the scalar one, the output, the
   position back from temporary 12), each read made before any write; a
   part no result takes is not computed (each part's arithmetic is its
   own, so the parts that are written come out the same). So each vertex
   comes out the same, bit for bit, as from round 365's runner and the
   words' interpreter (host/program_test.c compares all three on random
   programs with NaNs of both signs; HALO2_PORT_VERTEX_PLAN=check compares
   every vertex of a run with the words' interpreter).
   HALO2_PORT_VERTEX_ROWS=0 runs round 365's block runner instead. */
#define PORT_ROW_OUTPUT 64
#define PORT_ROW_INPUT 128
#define PORT_ROW_CONSTANT 192
#define PORT_ROW_ZERO 196
#define PORT_ROW_SINK 200
/* round 368: the machine code's: the address register, and four rows of
   its own (port_row_code_write) */
#define PORT_ROW_ADDRESS 201
#define PORT_ROW_SCRATCH 202
/* round 370: the address register's whole numbers, four a group, beside
   its floats (port_rc_whole) */
#define PORT_ROW_WHOLE 206
#define PORT_ROWS 207
/* a row's place in the block's rows, in bytes */
#define PORT_ROW_PLACE(row) ((row) * PORT_PROGRAM_GROUPS * (int)sizeof(__m128))
struct port_row_step
{
	__m128 sign[3];                     /* A's, B's and C's: the sign bit where negated, else 0 */
	long constant_index;
	unsigned short a[4], b[4], c[4];    /* where each part of each operand lies: its row's place (bytes) */
	unsigned char vector_op, scalar_op;
	unsigned char vector_parts, scalar_parts; /* the parts of each result a write takes (x 8 to w 1) */
	unsigned char vector_mask, scalar_mask, output_mask; /* 0 where the step writes nothing there */
	unsigned char vector_row, scalar_row, output_row;    /* each write's register's first row */
	unsigned char output_from_scalar, position, position_back;
	unsigned char constant;             /* 0 none read, 1 the step's own, 2 indexed by the address register */
	/* round 366: whether the step writes its vector result straight to
	   its rows (no scalar operation, and no part reads a row an earlier
	   part writes), and the row each part goes to as the vector result
	   (into its temporary) and as the output (each a row's place, in
	   bytes): the sink, a row nothing reads, where that part goes
	   nowhere */
	unsigned char direct;
	unsigned short vector_to[4], output_to[4];
};
static struct port_row_step port_row_steps[PORT_PROGRAM_SLOTS];
/* what a block needs of its program beside the steps */
struct port_row_shape
{
	/* the output registers the program writes (a bit each; output 0 too
	   where it writes temporary 12), and whether the fog output and the
	   point size output are among them */
	DWORD outputs;
	int fog, size;
	/* round 368: the rows a block starts with a value in, 0 (zeros) or 1
	   (ones): the parts of the temporaries and the outputs that something
	   reads before the program has written them (port_row_starts). A
	   program's steps run in their order with no branch and each write is
	   made in every lane, so a part written before anything reads it never
	   shows what it held; the rounds before gave every part of every
	   temporary read and of every output a value for each group of every
	   block, 1.4% of the main thread on map C */
	int zero_count, one_count;
	unsigned char zeros[2 * 64], ones[16];
	/* round 368: its scalar operations done on all lanes at once, and lane
	   by lane, for a group (the counts the notes give) */
	int wide_steps, lane_steps;
};
static struct port_row_shape port_row_shape;

/* the four parts from this row on are read: those not written yet start
   with a value (an output's fourth part 1, every other part 0) */
static void port_row_starts(unsigned char seen[2 * 64], int first, int parts)
{
	int i;
	for (i = 0; i < parts; i++)
	{
		int const row = first + i;
		if (row >= 2 * 64 || seen[row])
			continue;
		seen[row] = 1;
		if (row >= PORT_ROW_OUTPUT && (row & 3) == 3)
			port_row_shape.ones[port_row_shape.one_count++] = (unsigned char)row;
		else
			port_row_shape.zeros[port_row_shape.zero_count++] = (unsigned char)row;
	}
}

static void port_row_written(unsigned char seen[2 * 64], int first, unsigned mask)
{
	int i;
	for (i = 0; i < 4; i++)
		if (mask & (8u >> i))
			seen[first + i] = 1;
}

static void port_row_operand(unsigned short places[4], __m128 *sign, struct port_program_operand const *operand,
	int read, DWORD input)
{
	int base, i;
	switch (read ? operand->kind : 0)
	{
	case 1: base = 4 * (operand->temporary & 15); break;
	case 2: base = PORT_ROW_INPUT + 4 * (int)(input & 15); break;
	case 3: base = PORT_ROW_CONSTANT; break;
	default: base = PORT_ROW_ZERO; break;
	}
	for (i = 0; i < 4; i++)
		places[i] = (unsigned short)PORT_ROW_PLACE(base + operand->swizzle[i]);
	*sign = read && operand->negate ? _mm_set1_ps(-0.0f) : _mm_setzero_ps();
}

/* the plan of the selected program (port_program_four_ready has walked it
   and found it fit for a block) */
static void port_program_plan_rows(void)
{
	DWORD pc = port_program_start, steps = 0, outputs = 0;
	int n = 0, fog = 0, size = 0, k;
	/* round 368: a part written, or given its first value */
	unsigned char seen[2 * 64];
	static unsigned char const results[9] = { 0, 3, 4, 9, 10, 11, 12, 7, 8 };
	memset(seen, 0, sizeof(seen));
	port_row_shape.zero_count = port_row_shape.one_count = 0;
	port_row_shape.wide_steps = port_row_shape.lane_steps = 0;
	while (pc < port_program_loaded && steps++ < PORT_PROGRAM_SLOTS)
	{
		struct port_program_step const *step;
		struct port_row_step *row = &port_row_steps[n++];
		int writes_vector, writes_scalar, writes_output;
		if (!port_program_decoded[pc])
			port_program_decode(pc);
		step = &port_program_steps[pc];
		memset(row, 0, sizeof(*row));
		port_row_operand(row->a, &row->sign[0], &step->a, step->reads & 1, step->input);
		port_row_operand(row->b, &row->sign[1], &step->b, step->reads & 2, step->input);
		port_row_operand(row->c, &row->sign[2], &step->c, step->reads & 4, step->input);
		row->vector_op = step->vector_op;
		row->scalar_op = step->scalar_op;
		/* what the step writes, as round 365's runner tests it */
		writes_vector = step->vector_op && step->vector_op != 13 && step->vector_mask;
		writes_scalar = step->scalar_op && step->scalar_mask;
		writes_output = step->output_mask && step->output_is_register &&
			(step->output_from_scalar ? step->scalar_op != 0 : step->vector_op != 0);
		row->vector_mask = (unsigned char)(writes_vector ? step->vector_mask : 0);
		row->scalar_mask = (unsigned char)(writes_scalar ? step->scalar_mask : 0);
		row->output_mask = (unsigned char)(writes_output ? step->output_mask : 0);
		row->vector_row = (unsigned char)(4 * step->result_temporary);
		row->scalar_row = (unsigned char)(4 * (step->vector_op ? 1 : step->result_temporary));
		row->output_row = (unsigned char)(PORT_ROW_OUTPUT + 4 * (step->output_address & 15));
		row->output_from_scalar = step->output_from_scalar;
		row->vector_parts = (unsigned char)(row->vector_mask | (writes_output && !step->output_from_scalar ?
			step->output_mask : 0));
		row->scalar_parts = (unsigned char)(row->scalar_mask | (writes_output && step->output_from_scalar ?
			step->output_mask : 0));
		if (writes_output)
			outputs |= 1u << (step->output_address & 15);
		if (writes_output && (step->output_address & 15) == 5)
			fog = 1;
		if (writes_output && (step->output_address & 15) == 6)
			size = 1;
		if (step->scalar_op && step->scalar_op <= 4)
			port_row_shape.wide_steps++;
		else if (step->scalar_op)
			port_row_shape.lane_steps++;
		row->position = step->position;
		/* (lane 7's round 348) the parts of temporary 12 that go back to
		   output 0: all but those the step writes into output 0 itself */
		row->position_back = (unsigned char)((writes_vector || (writes_scalar && !step->vector_op)) &&
			step->result_temporary == 12 ? 15u & ~(row->output_row == PORT_ROW_OUTPUT ? row->output_mask : 0u) : 0u);
		if (row->position_back)
			outputs |= 1u;
		if (((step->reads & 1) && step->a.kind == 3) || ((step->reads & 2) && step->b.kind == 3) ||
			((step->reads & 4) && step->c.kind == 3))
			row->constant = step->indexed ? 2 : 1;
		row->constant_index = step->constant_index;
		/* round 366: the straight writes, for the operations that compute
		   each part from the same part of their operands (1 to 4 and 9 to
		   12: the parts in turn, each over the groups) and the dot products
		   (each group's sum once, before its writes) */
		{
			int i, j, safe = !step->scalar_op && ((step->vector_op >= 1 && step->vector_op <= 7) ||
				(step->vector_op >= 9 && step->vector_op <= 12));
			for (i = 0; i < 4; i++)
			{
				row->vector_to[i] = (unsigned short)PORT_ROW_PLACE(row->vector_mask & (8u >> i) ?
					row->vector_row + i : PORT_ROW_SINK);
				row->output_to[i] = (unsigned short)PORT_ROW_PLACE(row->output_mask & (8u >> i) &&
					!row->output_from_scalar ? row->output_row + i : PORT_ROW_SINK);
			}
			if (safe && (step->vector_op <= 4 || step->vector_op >= 9))
				for (i = 0; i < 4; i++)
					for (j = i + 1; j < 4; j++)
						if ((row->vector_parts & (8u >> i)) && (row->vector_parts & (8u >> j)) &&
							row->vector_to[i] != PORT_ROW_PLACE(PORT_ROW_SINK) &&
							(row->a[j] == row->vector_to[i] || row->b[j] == row->vector_to[i] ||
							row->c[j] == row->vector_to[i]))
							safe = 0;
			row->direct = (unsigned char)safe;
		}
		/* round 368: what the step reads, then what it writes (temporary 12
		   is output 0's copy at each step that reads or writes it) */
		if (row->position)
		{
			port_row_starts(seen, PORT_ROW_OUTPUT, 4);
			port_row_written(seen, 48, 15u);
		}
		if ((step->reads & 1) && step->a.kind == 1)
			port_row_starts(seen, 4 * (step->a.temporary & 15), 4);
		if ((step->reads & 2) && step->b.kind == 1)
			port_row_starts(seen, 4 * (step->b.temporary & 15), 4);
		if ((step->reads & 4) && step->c.kind == 1)
			port_row_starts(seen, 4 * (step->c.temporary & 15), 4);
		port_row_written(seen, row->vector_row, row->vector_mask);
		port_row_written(seen, row->scalar_row, row->scalar_mask);
		port_row_written(seen, row->output_row, row->output_mask);
		if (row->position_back)
			port_row_written(seen, PORT_ROW_OUTPUT, 15u);
		if (step->last)
			break;
		pc++;
	}
	/* round 368: and what a vertex's result reads at the end */
	for (k = 0; k < 9; k++)
		if (!results[k] || (outputs & (1u << results[k])))
			port_row_starts(seen, PORT_ROW_OUTPUT + 4 * results[k], 4);
	if (fog)
		port_row_starts(seen, PORT_ROW_OUTPUT + 20, 1);
	if (size)
		port_row_starts(seen, PORT_ROW_OUTPUT + 24, 1);
	port_row_count = n;
	port_program_row_plans++;
	port_row_shape.outputs = outputs;
	port_row_shape.fog = fog;
	port_row_shape.size = size;
	port_row_at = port_program_start;
}

/* each group of the block (the loops below run over the block's groups) */
#define PORT_ROW_GROUPS for (g = 0; g < groups; g++)
/* each part a result takes */
#define PORT_ROW_PARTS(parts) for (i = 0; i < 4; i++) if ((parts) & (8u >> i))

static inline __attribute__((always_inline)) void port_program_rows_steps(__m128 rows[PORT_ROWS][PORT_PROGRAM_GROUPS],
	float address[PORT_PROGRAM_GROUPS][4], int groups)
{
	__m128 const zero = _mm_setzero_ps(), one = _mm_set1_ps(1.0f);
	int i, g, k, l, count = port_row_count;
	for (k = 0; k < count; k++)
	{
		struct port_row_step const *s = &port_row_steps[k];
		__m128 vector[4][PORT_PROGRAM_GROUPS], scalar[4][PORT_PROGRAM_GROUPS];
		__m128 const sa = s->sign[0], sb = s->sign[1], sc = s->sign[2];
		unsigned parts = s->vector_parts;
		/* temporary 12 is the position output, read or written here */
		if (s->position)
			for (i = 0; i < 4; i++)
				PORT_ROW_GROUPS
					rows[48 + i][g] = rows[PORT_ROW_OUTPUT + i][g];
		/* the step's constant: one for every lane (each part the same in
		   all four), or each lane's by its address register, as the plain
		   runner has them (a row past the constants reads zeros). The rows
		   are spread anew for each block: keeping every constant's from
		   block to block gave the same numbers and was no faster */
		if (s->constant == 1)
		{
			static float const none[4];
			float const *row = s->constant_index >= 0 && s->constant_index < PORT_VERTEX_CONSTANTS ?
				port_graphics.vertex_constants[s->constant_index] : none;
			for (i = 0; i < 4; i++)
			{
				__m128 const v = _mm_set1_ps(row[i]);
				PORT_ROW_GROUPS
					rows[PORT_ROW_CONSTANT + i][g] = v;
			}
		}
		else if (s->constant == 2)
		{
			static float const none[4];
			PORT_ROW_GROUPS
			{
				float const *lane[4];
				__m128 x, y, z, w;
				for (l = 0; l < 4; l++)
				{
					long constant_index = s->constant_index + port_address_step(address[g][l]);
					lane[l] = constant_index >= 0 && constant_index < PORT_VERTEX_CONSTANTS ?
						port_graphics.vertex_constants[constant_index] : none;
				}
				x = _mm_loadu_ps(lane[0]), y = _mm_loadu_ps(lane[1]);
				z = _mm_loadu_ps(lane[2]), w = _mm_loadu_ps(lane[3]);
				_MM_TRANSPOSE4_PS(x, y, z, w);
				rows[PORT_ROW_CONSTANT + 0][g] = x;
				rows[PORT_ROW_CONSTANT + 1][g] = y;
				rows[PORT_ROW_CONSTANT + 2][g] = z;
				rows[PORT_ROW_CONSTANT + 3][g] = w;
			}
		}
#define PORT_ROW_AT(place) (*(__m128 *)((char *)rows + (place) + (int)sizeof(__m128) * g))
#define PORT_A(i) _mm_xor_ps(PORT_ROW_AT(s->a[i]), sa)
#define PORT_B(i) _mm_xor_ps(PORT_ROW_AT(s->b[i]), sb)
#define PORT_C(i) _mm_xor_ps(PORT_ROW_AT(s->c[i]), sc)
		/* round 366: the straight writes (see port_program_plan_rows):
		   each part's result into its rows (a part that goes nowhere into
		   the sink) as soon as it is computed */
		if (s->direct)
		{
#define PORT_ROW_TO(value) do { __m128 const r_ = (value); v[g] = r_; o[g] = r_; } while (0)
#define PORT_ROW_EACH PORT_ROW_PARTS(parts) for (v = (__m128 *)((char *)rows + s->vector_to[i]), \
	o = (__m128 *)((char *)rows + s->output_to[i]), g = 0; g < groups; g++)
			__m128 *v, *o;
			switch (s->vector_op)
			{
			case 1: PORT_ROW_EACH PORT_ROW_TO(PORT_A(i)); break;
			case 2: PORT_ROW_EACH PORT_ROW_TO(port_row_mul(PORT_A(i), PORT_B(i))); break;
			case 3: PORT_ROW_EACH PORT_ROW_TO(port_row_add(PORT_A(i), PORT_C(i))); break;
			case 4: PORT_ROW_EACH PORT_ROW_TO(port_row_add(port_row_mul(PORT_A(i), PORT_B(i)), PORT_C(i))); break;
			case 9: PORT_ROW_EACH PORT_ROW_TO(_mm_min_ps(PORT_A(i), PORT_B(i))); break;
			case 10:
				PORT_ROW_EACH
				{
					__m128 const a = PORT_A(i), b = PORT_B(i), m = _mm_cmpge_ps(a, b);
					PORT_ROW_TO(_mm_or_ps(_mm_and_ps(m, a), _mm_andnot_ps(m, b)));
				}
				break;
			case 11: PORT_ROW_EACH PORT_ROW_TO(_mm_and_ps(_mm_cmplt_ps(PORT_A(i), PORT_B(i)), one)); break;
			case 12: PORT_ROW_EACH PORT_ROW_TO(_mm_and_ps(_mm_cmpge_ps(PORT_A(i), PORT_B(i)), one)); break;
			default:
				/* the dot products (5 to 7), each group's sum once, in the
				   order below */
				PORT_ROW_GROUPS
				{
					__m128 d = port_row_add(port_row_mul(PORT_A(0), PORT_B(0)), port_row_mul(PORT_A(1), PORT_B(1)));
					d = port_row_add(port_row_mul(PORT_A(2), PORT_B(2)), d);
					if (s->vector_op == 6)
						d = port_row_add(d, PORT_B(3));
					else if (s->vector_op == 7)
						d = port_row_add(port_row_mul(PORT_A(3), PORT_B(3)), d);
					PORT_ROW_PARTS(parts)
					{
						PORT_ROW_AT(s->vector_to[i]) = d;
						PORT_ROW_AT(s->output_to[i]) = d;
					}
				}
				break;
			}
#undef PORT_ROW_TO
#undef PORT_ROW_EACH
		}
		else
		{
			/* the vector operation, on the parts a write takes */
			switch (s->vector_op)
			{
			case 1:
				PORT_ROW_PARTS(parts) PORT_ROW_GROUPS vector[i][g] = PORT_A(i);
				break;
			case 2:
				PORT_ROW_PARTS(parts) PORT_ROW_GROUPS vector[i][g] = port_row_mul(PORT_A(i), PORT_B(i));
				break;
			case 3:
				PORT_ROW_PARTS(parts) PORT_ROW_GROUPS vector[i][g] = port_row_add(PORT_A(i), PORT_C(i));
				break;
			case 4:
				PORT_ROW_PARTS(parts) PORT_ROW_GROUPS
					vector[i][g] = port_row_add(port_row_mul(PORT_A(i), PORT_B(i)), PORT_C(i));
				break;
			/* the dot products, the sum in every part. The NaN each sum keeps
			   is the words' interpreter's (round 366 searched every order of
			   the products' and sums' operands on random values with NaNs
			   against it): each product A's first, the first sum the first
			   product's, then the next product's (and for the fourth part
			   the fourth product's) over the sum so far, the sum so far over
			   B's fourth part. The values are those of round 358's order */
			case 5:
				if (parts)
					PORT_ROW_GROUPS
					{
						__m128 const d = port_row_add(port_row_mul(PORT_A(2), PORT_B(2)),
							port_row_add(port_row_mul(PORT_A(0), PORT_B(0)), port_row_mul(PORT_A(1), PORT_B(1))));
						vector[0][g] = vector[1][g] = vector[2][g] = vector[3][g] = d;
					}
				break;
			case 6:
				if (parts)
					PORT_ROW_GROUPS
					{
						__m128 const d = port_row_add(port_row_add(port_row_mul(PORT_A(2), PORT_B(2)),
							port_row_add(port_row_mul(PORT_A(0), PORT_B(0)), port_row_mul(PORT_A(1), PORT_B(1)))), PORT_B(3));
						vector[0][g] = vector[1][g] = vector[2][g] = vector[3][g] = d;
					}
				break;
			case 7:
				if (parts)
					PORT_ROW_GROUPS
					{
						__m128 const d = port_row_add(port_row_mul(PORT_A(3), PORT_B(3)),
							port_row_add(port_row_mul(PORT_A(2), PORT_B(2)),
							port_row_add(port_row_mul(PORT_A(0), PORT_B(0)), port_row_mul(PORT_A(1), PORT_B(1)))));
						vector[0][g] = vector[1][g] = vector[2][g] = vector[3][g] = d;
					}
				break;
			case 8:
				PORT_ROW_GROUPS
				{
					vector[0][g] = one;
					if (parts & 4)
						vector[1][g] = port_row_mul(PORT_A(1), PORT_B(1));
					vector[2][g] = PORT_A(2);
					vector[3][g] = PORT_B(3);
				}
				break;
			case 9:
				PORT_ROW_PARTS(parts) PORT_ROW_GROUPS vector[i][g] = _mm_min_ps(PORT_A(i), PORT_B(i));
				break;
			case 10:
				PORT_ROW_PARTS(parts) PORT_ROW_GROUPS
				{
					__m128 const a = PORT_A(i), b = PORT_B(i), m = _mm_cmpge_ps(a, b);
					vector[i][g] = _mm_or_ps(_mm_and_ps(m, a), _mm_andnot_ps(m, b));
				}
				break;
			case 11:
				PORT_ROW_PARTS(parts) PORT_ROW_GROUPS vector[i][g] = _mm_and_ps(_mm_cmplt_ps(PORT_A(i), PORT_B(i)), one);
				break;
			case 12:
				PORT_ROW_PARTS(parts) PORT_ROW_GROUPS vector[i][g] = _mm_and_ps(_mm_cmpge_ps(PORT_A(i), PORT_B(i)), one);
				break;
			case 13:
				/* the address register; an output of this step's vector
				   result takes zeros, as in round 365's runner */
				PORT_ROW_GROUPS
				{
					_mm_storeu_ps(address[g], PORT_A(0));
					vector[0][g] = vector[1][g] = vector[2][g] = vector[3][g] = zero;
				}
				break;
			default:
				break;
			}
			/* the scalar operation: 1 to 4 on all lanes at once (round 358),
			   the others lane by lane through the C library, as round 365's
			   runner has them */
			if (s->scalar_op)
			{
				unsigned want = s->scalar_parts;
				if (s->scalar_op <= 4 && port_program_wide)
				{
					switch (want ? s->scalar_op : 0)
					{
					case 0:
						break;
					case 1:
						PORT_ROW_PARTS(want) PORT_ROW_GROUPS scalar[i][g] = PORT_C(i);
						break;
					case 2:
						PORT_ROW_GROUPS
						{
							__m128 const r = _mm_div_ps(one, PORT_C(0));
							scalar[0][g] = scalar[1][g] = scalar[2][g] = scalar[3][g] = r;
						}
						break;
					case 3:
						PORT_ROW_GROUPS
						{
							__m128 const least = _mm_set1_ps(5.42101e-20f), most = _mm_set1_ps(1.884467e19f);
							__m128 const sign = _mm_set1_ps(-0.0f);
							__m128 r, size, below, above;
							r = _mm_div_ps(one, PORT_C(0));
							size = _mm_andnot_ps(sign, r);
							below = _mm_cmplt_ps(size, least);
							size = _mm_or_ps(_mm_and_ps(below, least), _mm_andnot_ps(below, size));
							above = _mm_cmpgt_ps(size, most);
							size = _mm_or_ps(_mm_and_ps(above, most), _mm_andnot_ps(above, size));
							r = _mm_xor_ps(size, _mm_and_ps(_mm_cmplt_ps(r, _mm_setzero_ps()), sign));
							scalar[0][g] = scalar[1][g] = scalar[2][g] = scalar[3][g] = r;
						}
						break;
					default:
						PORT_ROW_GROUPS
						{
							__m128 const r = _mm_div_ps(one, _mm_sqrt_ps(_mm_andnot_ps(_mm_set1_ps(-0.0f), PORT_C(0))));
							scalar[0][g] = scalar[1][g] = scalar[2][g] = scalar[3][g] = r;
						}
						break;
					}
					port_program_wide_steps += (unsigned long)groups;
				}
				else
				{
					if (want)
						PORT_ROW_GROUPS
					{
						float parts4[4][4], lane[4], result[4][4];
						for (i = 0; i < 4; i++)
							_mm_storeu_ps(parts4[i], PORT_C(i));
						for (l = 0; l < 4; l++)
						{
							for (i = 0; i < 4; i++)
								lane[i] = parts4[i][l];
							port_four_scalar(s->scalar_op, lane, result[l]);
						}
						for (i = 0; i < 4; i++)
							scalar[i][g] = _mm_setr_ps(result[0][i], result[1][i], result[2][i], result[3][i]);
					}
					port_program_lane_steps += (unsigned long)groups;
				}
			}
	#undef PORT_A
	#undef PORT_B
	#undef PORT_C
	#undef PORT_ROW_AT
			/* the writes, in round 365's order */
			if (s->vector_mask)
				PORT_ROW_PARTS(s->vector_mask) PORT_ROW_GROUPS rows[s->vector_row + i][g] = vector[i][g];
			if (s->scalar_mask)
				PORT_ROW_PARTS(s->scalar_mask) PORT_ROW_GROUPS rows[s->scalar_row + i][g] = scalar[i][g];
			if (s->output_mask)
			{
				__m128 (*const value)[PORT_PROGRAM_GROUPS] = s->output_from_scalar ? scalar : vector;
				PORT_ROW_PARTS(s->output_mask) PORT_ROW_GROUPS rows[s->output_row + i][g] = value[i][g];
			}
		}
		if (s->position_back)
			PORT_ROW_PARTS(s->position_back)
				PORT_ROW_GROUPS
					rows[PORT_ROW_OUTPUT + i][g] = rows[48 + i][g];
	}
}

/* ---- round 368 (speed): the plan in rows as machine code ----

   port_program_rows_steps goes through the plan at every block: each
   step's operation chosen by a switch, each part by a test of its mask,
   each operand by its place, its sign flipped by a sign that is mostly 0,
   and the step's constant written into four shared rows for the step to
   read back. None of that changes until another program is loaded, so
   port_row_code_write writes, once a program, the host's own instructions
   for the plan with all of it decided (as lane 2's round 243 does for the
   pixel stage's combiners): straight-line code for one group of four
   vertices, run for each group of the block in turn. Each step is the
   same operations on the same values in the same order as the loops', the
   first operand of a product or a sum the one in the result's register, so
   each part comes out the same bits, NaNs too:
   - an operand is read where it lies: its row, or the constant's own
     memory made four-wide (the constants change between draws, their
     places do not), or no memory for a part that is always 0; its sign
     flipped only where the step negates it;
   - each part goes to its rows as soon as it is made where no later part
     of the step reads what it writes, else from registers once all four
     are made; the scalar result, read before any write, waits in a
     register (or in scratch rows, for a move of several parts);
   - temporary 12 is output 0 itself: the loops copy output 0 into it
     before a step that names it and back after one that writes it, and an
     output the step writes there too is then lost, which the code leaves
     out;
   - the scalar operations that call the C library (5 to 7) and the
     constants indexed by the address register go through two calls below,
     a group at a time, with the loops' own arithmetic.
   A group is one after another rather than each step over every group: no
   lane reads another's numbers, and the address register is a row of the
   group's own.

   The code is kept by the program's words (from its start to its last
   step), with what the plan says of the program beside it, so a program
   the game loads again is found and neither planned nor written again (map
   C loads about 80 programs a frame, a few dozen different ones). When the
   memory or the table is full both start again from nothing. Only on a
   32-bit x86 host (the port's Linux image, and since round 369 its
   Windows image): elsewhere, where the host gives no memory to run, or
   for a program with a step the writer does not take, the loops run as
   before. (The Mac on Apple Silicon has a writer of its own,
   port/macos/graphics/vertex_code_arm64.h, under the same setting.)

   HALO2_PORT_VERTEX_CODE: unset or 1, the code runs; 0, the loops; check,
   both from the same rows, every part a vertex's result reads compared bit
   for bit, a difference counted and noted. -1 not read yet */
static int port_row_code_mode = -1;
/* blocks run by the code, programs written, found again, refused, and with
   the check blocks compared and different */
static unsigned long port_row_code_counted[6];

static int port_row_code_on(void)
{
	if (port_row_code_mode < 0)
	{
		char const *code = getenv("HALO2_PORT_VERTEX_CODE");
		port_row_code_mode = code && !strcmp(code, "0") ? 0 : code && !strcmp(code, "check") ? 2 : 1;
	}
	return port_row_code_mode;
}

int port_program_code_choose(int mode)
{
	int before = port_row_code_on();
	port_row_code_mode = mode;
	port_row_count = -1;
	return before;
}

void port_program_code_counts(unsigned long counts[6])
{
	memcpy(counts, port_row_code_counted, sizeof(port_row_code_counted));
}

/* the current program's code (NULL: none, the loops run), and whether the
   loops' plan (port_row_steps) is this program's */
typedef void port_row_code_run(__m128 *group, int groups);
static port_row_code_run *port_row_code;
static int port_row_steps_planned;

/* round 369: the memory the code is written into comes from the runtime
   (port/runtime/host_memory.h's port_host_code_memory, lane 12's round
   297, made at round 368's request), which gives it on both hosts; before,
   this file asked Linux for the mapping itself. Since round 370 the
   Windows image runs the code too: host/program_test.c, built as a
   Windows program with every file of the device and run under Wine, at
   both levels the port is built at, had every block of its random
   programs the same by the code and by the loops, bit for bit. So the
   test is the processor's alone */
/* The Mac on Apple Silicon (ARM64) has a writer of its own, port/macos/graphics/vertex_code_arm64.h; the table of
   the programs kept is the same */
#if defined(__APPLE__) && defined(__aarch64__)
#define PORT_ROW_CODE_ARM64 1
#endif
#if defined(__i386__) || defined(PORT_ROW_CODE_ARM64)
#if defined(__i386__)
#include "../runtime/host_memory.h"
#endif

#define PORT_ROW_CODE_BYTES (2u << 20)      /* the mapping: each program's words and code in turn */
#define PORT_ROW_CODE_MOST 512u             /* programs kept */
#define PORT_ROW_CODE_SLOTS 1024u           /* the table's places, a power of two above it */
/* the most code one step makes, in bytes (a step's four parts of the
   longest operation are under 400) */
#ifdef PORT_ROW_CODE_ARM64
#define PORT_ROW_CODE_STEP 4096u
#else
#define PORT_ROW_CODE_STEP 1024u
#endif

struct port_row_kept
{
	DWORD hash, count;                      /* the words' hash; the steps */
	DWORD const *words;                     /* the program's words, in the mapping */
	port_row_code_run *code;                /* NULL: refused */
	struct port_row_shape shape;
};
static struct port_row_kept port_row_kept[PORT_ROW_CODE_MOST];
static unsigned short port_row_kept_at[PORT_ROW_CODE_SLOTS];   /* one more than the program's number; 0 none */
static unsigned port_row_kept_count;
static unsigned char *port_row_code_memory, *port_row_code_next;

#ifdef PORT_ROW_CODE_ARM64
#include "../macos/graphics/vertex_code_arm64.h"
#else
/* the numbers the code reads, a lane each */
static union { DWORD words[4]; __m128 v; } const port_row_code_sign = { { 0x80000000u, 0x80000000u, 0x80000000u, 0x80000000u } };
static union { float f[4]; __m128 v; } const port_row_code_one = { { 1.0f, 1.0f, 1.0f, 1.0f } },
	port_row_code_least = { { 5.42101e-20f, 5.42101e-20f, 5.42101e-20f, 5.42101e-20f } },
	port_row_code_most = { { 1.884467e19f, 1.884467e19f, 1.884467e19f, 1.884467e19f } };

/* the packed operations (the byte after 0x0f) */
enum
{
	PORT_RC_LOAD = 0x28, PORT_RC_STORE = 0x29, PORT_RC_SQRT = 0x51, PORT_RC_AND = 0x54, PORT_RC_AND_NOT = 0x55,
	PORT_RC_OR = 0x56, PORT_RC_XOR = 0x57, PORT_RC_ADD = 0x58, PORT_RC_MUL = 0x59, PORT_RC_MIN = 0x5d,
	PORT_RC_DIV = 0x5e, PORT_RC_MAX = 0x5f, PORT_RC_COMPARE = 0xc2, PORT_RC_SHUFFLE = 0xc6
};
#define PORT_RC_LESS 1        /* the compare's kinds: first < second, first <= second */
#define PORT_RC_LESS_EQUAL 2

struct port_row_writer
{
	unsigned char *at;
	struct port_row_step const *step;
	int refused;
};

static inline void port_rc_byte(struct port_row_writer *c, unsigned value)
{
	*c->at++ = (unsigned char)value;
}

static inline void port_rc_word(struct port_row_writer *c, DWORD value)
{
	memcpy(c->at, &value, 4);
	c->at += 4;
}

/* operation xmm, from (two registers) */
static void port_rc_registers(struct port_row_writer *c, unsigned op, unsigned xmm, unsigned from)
{
	port_rc_byte(c, 0x0f);
	port_rc_byte(c, op);
	port_rc_byte(c, 0xc0 | (xmm << 3) | from);
}

/* operation xmm with a row of the group (from ebx; a store: the row takes
   xmm), and with a number of its own address */
static void port_rc_row(struct port_row_writer *c, unsigned op, unsigned xmm, int row)
{
	port_rc_byte(c, 0x0f);
	port_rc_byte(c, op);
	port_rc_byte(c, 0x83 | (xmm << 3));
	port_rc_word(c, (DWORD)PORT_ROW_PLACE(row));
}

static void port_rc_address(struct port_row_writer *c, unsigned op, unsigned xmm, void const *address)
{
	port_rc_byte(c, 0x0f);
	port_rc_byte(c, op);
	port_rc_byte(c, 0x05 | (xmm << 3));
	port_rc_word(c, (DWORD)(uintptr_t)address);
}

static void port_rc_zero(struct port_row_writer *c, unsigned xmm)
{
	port_rc_registers(c, PORT_RC_XOR, xmm, xmm);
}

/* where part i of operand k (0 A, 1 B, 2 C) of the step lies: the group's
   row; or a constant's own memory; or neither, a part that is 0 */
struct port_rc_source
{
	int row;
	float const *constant;
	int negate;
};

static struct port_rc_source port_rc_operand(struct port_row_writer *c, int k, int i)
{
	struct port_row_step const *s = c->step;
	unsigned short const *places = k == 0 ? s->a : k == 1 ? s->b : s->c;
	struct port_rc_source source;
	int row = places[i] / PORT_ROW_PLACE(1);
	source.row = -1;
	source.constant = NULL;
	source.negate = _mm_movemask_ps(s->sign[k]) != 0;
	if (row >= PORT_ROW_ZERO && row < PORT_ROW_ZERO + 4)
		return source;
	if (row >= PORT_ROW_CONSTANT && row < PORT_ROW_CONSTANT + 4 && s->constant == 1)
	{
		if (s->constant_index >= 0 && s->constant_index < PORT_VERTEX_CONSTANTS)
			source.constant = &port_graphics.vertex_constants[s->constant_index][row - PORT_ROW_CONSTANT];
		return source;
	}
	if (row >= 48 && row < 52)
	{
		/* temporary 12: output 0 itself, at a step that says so */
		if (!s->position)
			c->refused = 1;
		row += PORT_ROW_OUTPUT - 48;
	}
	source.row = row;
	return source;
}

static void port_rc_load(struct port_row_writer *c, unsigned xmm, int k, int i)
{
	struct port_rc_source const source = port_rc_operand(c, k, i);
	if (source.row >= 0)
		port_rc_row(c, PORT_RC_LOAD, xmm, source.row);
	else if (source.constant)
	{
		/* one float (f3), then in every lane */
		port_rc_byte(c, 0xf3);
		port_rc_address(c, 0x10, xmm, source.constant);
		port_rc_registers(c, PORT_RC_SHUFFLE, xmm, xmm);
		port_rc_byte(c, 0);
	}
	else
		port_rc_zero(c, xmm);
	if (source.negate)
		port_rc_address(c, PORT_RC_XOR, xmm, &port_row_code_sign);
}

/* operation xmm with an operand's part, through spare where it is not a
   row as it lies */
static void port_rc_with(struct port_row_writer *c, unsigned op, unsigned xmm, int k, int i, unsigned spare)
{
	struct port_rc_source const source = port_rc_operand(c, k, i);
	if (source.row >= 0 && !source.negate)
		port_rc_row(c, op, xmm, source.row);
	else
	{
		port_rc_load(c, spare, k, i);
		port_rc_registers(c, op, xmm, spare);
	}
}

/* part i of the step's vector result into xmm (not 1, 2 or 7); 1 and 2
   are used. Not the dot products */
static void port_rc_vector(struct port_row_writer *c, unsigned xmm, int i)
{
	switch (c->step->vector_op)
	{
	case 1:
		port_rc_load(c, xmm, 0, i);
		break;
	case 2:
		port_rc_load(c, xmm, 0, i);
		port_rc_with(c, PORT_RC_MUL, xmm, 1, i, 1);
		break;
	case 3:
		port_rc_load(c, xmm, 0, i);
		port_rc_with(c, PORT_RC_ADD, xmm, 2, i, 1);
		break;
	case 4:
		port_rc_load(c, xmm, 0, i);
		port_rc_with(c, PORT_RC_MUL, xmm, 1, i, 1);
		port_rc_with(c, PORT_RC_ADD, xmm, 2, i, 1);
		break;
	case 8:
		if (i == 0)
			port_rc_address(c, PORT_RC_LOAD, xmm, &port_row_code_one);
		else
			port_rc_load(c, xmm, i == 3 ? 1 : 0, i);
		if (i == 1)
			port_rc_with(c, PORT_RC_MUL, xmm, 1, 1, 1);
		break;
	case 9:
		port_rc_load(c, xmm, 0, i);
		port_rc_with(c, PORT_RC_MIN, xmm, 1, i, 1);
		break;
	case 10:
		/* a >= b ? a : b, as b <= a: not the host's maximum, which takes
		   the second of two zeros */
		port_rc_load(c, xmm, 0, i);
		port_rc_load(c, 1, 1, i);
		port_rc_registers(c, PORT_RC_LOAD, 2, 1);
		port_rc_registers(c, PORT_RC_COMPARE, 2, xmm);
		port_rc_byte(c, PORT_RC_LESS_EQUAL);
		port_rc_registers(c, PORT_RC_AND, xmm, 2);
		port_rc_registers(c, PORT_RC_AND_NOT, 2, 1);
		port_rc_registers(c, PORT_RC_OR, xmm, 2);
		break;
	case 11: case 12:
	{
		int const less = c->step->vector_op == 11;
		port_rc_load(c, xmm, less ? 0 : 1, i);
		port_rc_load(c, 1, less ? 1 : 0, i);
		port_rc_registers(c, PORT_RC_COMPARE, xmm, 1);
		port_rc_byte(c, less ? PORT_RC_LESS : PORT_RC_LESS_EQUAL);
		port_rc_address(c, PORT_RC_AND, xmm, &port_row_code_one);
		break;
	}
	case 13:
		/* an output of the address register's step takes zeros */
		port_rc_zero(c, xmm);
		break;
	default:
		c->refused = 1;
		break;
	}
}

/* the dot products (5 to 7), in the loops' order; the register the sum is
   in (0 to 3 are used) */
static unsigned port_rc_dot(struct port_row_writer *c)
{
	port_rc_load(c, 0, 0, 0);
	port_rc_with(c, PORT_RC_MUL, 0, 1, 0, 3);
	port_rc_load(c, 1, 0, 1);
	port_rc_with(c, PORT_RC_MUL, 1, 1, 1, 3);
	port_rc_registers(c, PORT_RC_ADD, 0, 1);
	port_rc_load(c, 2, 0, 2);
	port_rc_with(c, PORT_RC_MUL, 2, 1, 2, 3);
	port_rc_registers(c, PORT_RC_ADD, 2, 0);
	if (c->step->vector_op == 5)
		return 2;
	if (c->step->vector_op == 6)
	{
		port_rc_with(c, PORT_RC_ADD, 2, 1, 3, 3);
		return 2;
	}
	port_rc_load(c, 1, 0, 3);
	port_rc_with(c, PORT_RC_MUL, 1, 1, 3, 3);
	port_rc_registers(c, PORT_RC_ADD, 1, 2);
	return 1;
}

/* the calls the code makes, a group at a time (cdecl; the code keeps
   nothing in a register over them but the two it saved for itself, and
   the stack's alignment is not kept for them: each host function of the
   port aligns its own, -mstackrealign) */
static void port_row_code_scalar(__m128 *group, int scalar_op)
{
	float parts[4][4], lane[4], result[4][4];
	int i, l;
	for (i = 0; i < 4; i++)
	{
		__m128 part = group[(PORT_ROW_SCRATCH + i) * PORT_PROGRAM_GROUPS];
		_mm_storeu_ps(parts[i], part);
		/* lane 7's round 348: a NaN these operations take in is said to
		   port_row_code_run_whole, as the lighting operation answers one
		   with 0 where the number it should have been has another answer */
		__asm__ volatile("minps %0, %0" : "+x"(part));
	}
	for (l = 0; l < 4; l++)
	{
		for (i = 0; i < 4; i++)
			lane[i] = parts[i][l];
		port_four_scalar((DWORD)scalar_op, lane, result[l]);
	}
	for (i = 0; i < 4; i++)
		group[(PORT_ROW_SCRATCH + i) * PORT_PROGRAM_GROUPS] =
			_mm_setr_ps(result[0][i], result[1][i], result[2][i], result[3][i]);
}

static void port_row_code_indexed(__m128 *group, int constant)
{
	static float const none[4];
	float address[4];
	float const *lane[4];
	__m128 x, y, z, w;
	int l;
	_mm_storeu_ps(address, group[PORT_ROW_ADDRESS * PORT_PROGRAM_GROUPS]);
	for (l = 0; l < 4; l++)
	{
		long const index = constant + port_address_step(address[l]);
		lane[l] = index >= 0 && index < PORT_VERTEX_CONSTANTS ? port_graphics.vertex_constants[index] : none;
	}
	x = _mm_loadu_ps(lane[0]), y = _mm_loadu_ps(lane[1]);
	z = _mm_loadu_ps(lane[2]), w = _mm_loadu_ps(lane[3]);
	_MM_TRANSPOSE4_PS(x, y, z, w);
	group[(PORT_ROW_CONSTANT + 0) * PORT_PROGRAM_GROUPS] = x;
	group[(PORT_ROW_CONSTANT + 1) * PORT_PROGRAM_GROUPS] = y;
	group[(PORT_ROW_CONSTANT + 2) * PORT_PROGRAM_GROUPS] = z;
	group[(PORT_ROW_CONSTANT + 3) * PORT_PROGRAM_GROUPS] = w;
}

/* call to(the group, number) */
static void port_rc_call(struct port_row_writer *c, void (*to)(__m128 *group, int number), int number)
{
	port_rc_byte(c, 0x68);                  /* push number */
	port_rc_word(c, (DWORD)number);
	port_rc_byte(c, 0x53);                  /* push ebx */
	port_rc_byte(c, 0xe8);                  /* call to */
	port_rc_word(c, (DWORD)((uintptr_t)to - ((uintptr_t)c->at + 4)));
	port_rc_byte(c, 0x83);                  /* add esp, 8 */
	port_rc_byte(c, 0xc4);
	port_rc_byte(c, 8);
}

/* round 369: the constant a step reads through the address register,
   written as the host's own instructions where round 368 called
   port_row_code_indexed for each group (0.5 ms a frame on map C, half of
   it the call's own coming and going). For each of the group's four
   lanes: the address row's number made a whole number not above it (the
   conversion that cuts towards 0, less 1 where that came out above the
   number: port_floorf's value for every float the conversion can hold;
   since round 370 port_rc_whole does this once, where the address
   register is written, and the lane reads its row), the step's own
   constant number added, and that constant's four floats
   read into the lane's register, or zeros where the sum is no constant's
   number (compared as an unsigned number, so a negative one is none as
   well). A float the conversion cannot hold (a NaN, or 2^31 and above in
   size) gives no constant's number either way: the call adds the
   conversion's own answer for those, -2^31, and so does this, less 1 for
   a number below -2^31, and with a constant number of 0 to 255 neither
   sum lies in 0 to 191. The four lanes are then turned into the four
   shared rows (first parts, second parts, ...), by moves alone, as the
   call's transpose does. It uses registers 0 to 5 and eax: nothing of the
   step is in a register yet. HALO2_PORT_VERTEX_INDEXED=0 keeps the
   call. */
static int port_row_code_indexed_inline = -1;

static void port_rc_pair(struct port_row_writer *c, unsigned op, unsigned xmm, unsigned from)
{
	port_rc_registers(c, op, xmm, from);
}

/* round 370: the address register's whole numbers, made where the step
   that writes it stores its floats (register 0 holds them): each lane cut
   towards 0, made a float again, and 1 taken where that float is above
   the lane's own (the compare gives all ones there, which is -1 as a
   whole number, and zeros for a NaN), as port_rc_indexed did for each
   lane of each step that reads a constant through the register. Registers
   0 to 2 are used */
static void port_rc_whole(struct port_row_writer *c)
{
	port_rc_byte(c, 0xf3);                  /* cvttps2dq xmm1, xmm0 */
	port_rc_registers(c, 0x5b, 1, 0);
	port_rc_registers(c, 0x5b, 2, 1);       /* cvtdq2ps xmm2, xmm1 */
	port_rc_registers(c, PORT_RC_COMPARE, 0, 2);
	port_rc_byte(c, PORT_RC_LESS);
	port_rc_byte(c, 0x66);                  /* paddd xmm1, xmm0 */
	port_rc_registers(c, 0xfe, 1, 0);
	port_rc_byte(c, 0x66);                  /* movdqa [ebx + whole], xmm1 */
	port_rc_row(c, 0x7f, 1, PORT_ROW_WHOLE);
}

static void port_rc_indexed(struct port_row_writer *c, int constant)
{
	DWORD const whole = (DWORD)PORT_ROW_PLACE(PORT_ROW_WHOLE);
	unsigned l;
	if (port_row_code_indexed_inline < 0)
	{
		char const *v = getenv("HALO2_PORT_VERTEX_INDEXED");
		port_row_code_indexed_inline = !(v && v[0] == '0' && !v[1]);
	}
	if (!port_row_code_indexed_inline || constant < 0 || constant > 255)
	{
		port_rc_call(c, port_row_code_indexed, constant);
		return;
	}
	for (l = 0; l < 4; l++)
	{
		port_rc_byte(c, 0x8b);              /* mov eax, [ebx + whole + 4 l] */
		port_rc_byte(c, 0x83);
		port_rc_word(c, whole + 4 * l);
		port_rc_byte(c, 0x05);              /* add eax, the step's constant number */
		port_rc_word(c, (DWORD)constant);
		port_rc_byte(c, 0x3d);              /* cmp eax, the constants' count */
		port_rc_word(c, (DWORD)PORT_VERTEX_CONSTANTS);
		port_rc_byte(c, 0x73);              /* jae: no constant's number, to the zeros (over 3 + 7 + 2 bytes) */
		port_rc_byte(c, 12);
		port_rc_byte(c, 0xc1);              /* shl eax, 4: a constant is four floats */
		port_rc_byte(c, 0xe0);
		port_rc_byte(c, 4);
		port_rc_byte(c, 0x0f);              /* movups xmm l, [eax + the constants] */
		port_rc_byte(c, 0x10);
		port_rc_byte(c, 0x80 | (l << 3));
		port_rc_word(c, (DWORD)(uintptr_t)&port_graphics.vertex_constants[0][0]);
		port_rc_byte(c, 0xeb);              /* jmp over the zeros (3 bytes) */
		port_rc_byte(c, 3);
		port_rc_zero(c, l);
	}
	/* lanes 0 to 3 in registers 0 to 3, each a constant's (x, y, z, w):
	   the rows of the first parts, the second, the third and the fourth */
	port_rc_pair(c, PORT_RC_LOAD, 4, 0);
	port_rc_pair(c, 0x14, 0, 1);            /* unpcklps: x0 x1 y0 y1 */
	port_rc_pair(c, 0x15, 4, 1);            /* unpckhps: z0 z1 w0 w1 */
	port_rc_pair(c, PORT_RC_LOAD, 5, 2);
	port_rc_pair(c, 0x14, 2, 3);            /* x2 x3 y2 y3 */
	port_rc_pair(c, 0x15, 5, 3);            /* z2 z3 w2 w3 */
	port_rc_pair(c, PORT_RC_LOAD, 1, 0);
	port_rc_pair(c, 0x16, 0, 2);            /* movlhps: x0 x1 x2 x3 */
	port_rc_pair(c, 0x12, 2, 1);            /* movhlps: y0 y1 y2 y3 */
	port_rc_pair(c, PORT_RC_LOAD, 3, 4);
	port_rc_pair(c, 0x16, 4, 5);            /* z0 z1 z2 z3 */
	port_rc_pair(c, 0x12, 5, 3);            /* w0 w1 w2 w3 */
	port_rc_row(c, PORT_RC_STORE, 0, PORT_ROW_CONSTANT + 0);
	port_rc_row(c, PORT_RC_STORE, 2, PORT_ROW_CONSTANT + 1);
	port_rc_row(c, PORT_RC_STORE, 4, PORT_ROW_CONSTANT + 2);
	port_rc_row(c, PORT_RC_STORE, 5, PORT_ROW_CONSTANT + 3);
}

/* one step */
static void port_rc_step(struct port_row_writer *c)
{
	struct port_row_step const *s = c->step;
	unsigned const parts = s->vector_parts, want = s->scalar_op ? s->scalar_parts : 0;
	/* the rows each part of each result goes to: its temporary's (12 is
	   output 0) and the output's, -1 where it goes nowhere (the output's
	   is stored after the temporary's, so an output 0 the step writes
	   stands, as in the words' interpreter) */
	int to[2][4], out[4], i, j, scratch = 0, straight = 1;
	unsigned scalar = 7;
	for (i = 0; i < 4; i++)
	{
		unsigned const bit = 8u >> i;
		to[0][i] = s->vector_mask & bit ? s->vector_row + i : -1;
		to[1][i] = s->scalar_mask & bit ? s->scalar_row + i : -1;
		out[i] = s->output_mask & bit ? s->output_row + i : -1;
		for (j = 0; j < 2; j++)
			if (to[j][i] >= 48 && to[j][i] < 52)
				to[j][i] += PORT_ROW_OUTPUT - 48;
	}
	if (s->constant == 2)
		port_rc_indexed(c, (int)s->constant_index);
	/* the scalar result first: it reads before anything is written */
	if (want && s->scalar_op == 1)
	{
		/* a move: one value in register 7, or its parts in the scratch
		   rows */
		int first = -1;
		for (i = 0; i < 4; i++)
			if (want & (8u >> i))
			{
				if (first < 0)
					first = i;
				else if (s->c[i] != s->c[first])
					scratch = 1;
			}
		if (!scratch)
			port_rc_load(c, scalar, 2, first);
		else
			for (i = 0; i < 4; i++)
				if (want & (8u >> i))
				{
					port_rc_load(c, scalar, 2, i);
					port_rc_row(c, PORT_RC_STORE, scalar, PORT_ROW_SCRATCH + i);
				}
	}
	else if (want && s->scalar_op == 2)
	{
		port_rc_address(c, PORT_RC_LOAD, scalar, &port_row_code_one);
		port_rc_with(c, PORT_RC_DIV, scalar, 2, 0, 1);
	}
	else if (want && s->scalar_op == 3)
	{
		/* the size kept within the two bounds: below < least ? least : size
		   is the maximum with the bound first, above > most ? most : size
		   the minimum with it first (each its second operand for a NaN or
		   two equal ones); the sign put back where 1 / c < 0 */
		port_rc_address(c, PORT_RC_LOAD, 1, &port_row_code_one);
		port_rc_with(c, PORT_RC_DIV, 1, 2, 0, 2);               /* 1: r */
		port_rc_address(c, PORT_RC_LOAD, 2, &port_row_code_sign);
		port_rc_registers(c, PORT_RC_AND_NOT, 2, 1);            /* 2: its size */
		port_rc_address(c, PORT_RC_LOAD, 3, &port_row_code_least);
		port_rc_registers(c, PORT_RC_MAX, 3, 2);
		port_rc_address(c, PORT_RC_LOAD, scalar, &port_row_code_most);
		port_rc_registers(c, PORT_RC_MIN, scalar, 3);
		port_rc_zero(c, 2);
		port_rc_registers(c, PORT_RC_COMPARE, 1, 2);
		port_rc_byte(c, PORT_RC_LESS);
		port_rc_address(c, PORT_RC_AND, 1, &port_row_code_sign);
		port_rc_registers(c, PORT_RC_XOR, scalar, 1);
	}
	else if (want && s->scalar_op == 4)
	{
		port_rc_address(c, PORT_RC_LOAD, 1, &port_row_code_sign);
		port_rc_with(c, PORT_RC_AND_NOT, 1, 2, 0, 2);
		port_rc_registers(c, PORT_RC_SQRT, 1, 1);
		port_rc_address(c, PORT_RC_LOAD, scalar, &port_row_code_one);
		port_rc_registers(c, PORT_RC_DIV, scalar, 1);
	}
	else if (want)
	{
		for (i = 0; i < 4; i++)
		{
			port_rc_load(c, scalar, 2, i);
			port_rc_row(c, PORT_RC_STORE, scalar, PORT_ROW_SCRATCH + i);
		}
		port_rc_call(c, port_row_code_scalar, s->scalar_op);
		scratch = 1;
	}
	/* the vector result */
	if (s->vector_op == 13)
	{
		port_rc_load(c, 0, 0, 0);
		port_rc_row(c, PORT_RC_STORE, 0, PORT_ROW_ADDRESS);
		port_rc_whole(c);
	}
	if (parts && s->vector_op >= 5 && s->vector_op <= 7)
	{
		unsigned const sum = port_rc_dot(c);
		for (i = 0; i < 4; i++)
		{
			if (to[0][i] >= 0)
				port_rc_row(c, PORT_RC_STORE, sum, to[0][i]);
			if (out[i] >= 0 && !s->output_from_scalar)
				port_rc_row(c, PORT_RC_STORE, sum, out[i]);
		}
	}
	else if (parts)
	{
		/* a part straight to its rows, where no later part reads them */
		for (i = 0; i < 4; i++)
			for (j = i + 1; j < 4; j++)
				if ((parts & (8u >> i)) && (parts & (8u >> j)))
				{
					int k;
					for (k = 0; k < 3; k++)
					{
						int const row = port_rc_operand(c, k, j).row;
						if (row >= 0 && (row == to[0][i] || (row == out[i] && !s->output_from_scalar)))
							straight = 0;
					}
				}
		for (i = 0; i < 4; i++)
			if (parts & (8u >> i))
			{
				unsigned const xmm = straight ? 0 : 3 + (unsigned)i;
				port_rc_vector(c, xmm, i);
				if (straight && to[0][i] >= 0)
					port_rc_row(c, PORT_RC_STORE, xmm, to[0][i]);
				if (straight && out[i] >= 0 && !s->output_from_scalar)
					port_rc_row(c, PORT_RC_STORE, xmm, out[i]);
			}
		for (i = 0; i < 4 && !straight; i++)
			if (parts & (8u >> i))
			{
				if (to[0][i] >= 0)
					port_rc_row(c, PORT_RC_STORE, 3 + (unsigned)i, to[0][i]);
				if (out[i] >= 0 && !s->output_from_scalar)
					port_rc_row(c, PORT_RC_STORE, 3 + (unsigned)i, out[i]);
			}
	}
	/* the scalar result to its rows, after the vector one's */
	for (i = 0; i < 4; i++)
		if (want & (8u >> i))
		{
			if (scratch)
				port_rc_row(c, PORT_RC_LOAD, scalar, PORT_ROW_SCRATCH + i);
			if (to[1][i] >= 0)
				port_rc_row(c, PORT_RC_STORE, scalar, to[1][i]);
			if (out[i] >= 0 && s->output_from_scalar)
				port_rc_row(c, PORT_RC_STORE, scalar, out[i]);
		}
}

/* lane 7's round 348: a look at what a vertex's result takes from the
   group (port_row_code_run_whole). The host's minimum with a NaN on
   either side sets the processor's flag for an operation with no answer:
   two parts at a time, each two in a register of their own, so no look
   waits for another */
static void port_rc_look(struct port_row_writer *c)
{
	static unsigned char const results[11] = { 0, 3, 4, 9, 10, 11, 12, 7, 8, 5, 6 };
	int k, i, n = 0;
	for (k = 0; k < 11; k++)
	{
		if (results[k] && !(port_row_shape.outputs & (1u << results[k])))
			continue;
		for (i = 0; i < (k < 9 ? 4 : 1); i++, n++)
			port_rc_row(c, n & 1 ? PORT_RC_MIN : PORT_RC_LOAD, (unsigned)(n >> 1) & 7,
				PORT_ROW_OUTPUT + 4 * results[k] + i);
	}
	if (n & 1)
		port_rc_registers(c, PORT_RC_MIN, (unsigned)(n >> 1) & 7, (unsigned)(n >> 1) & 7);
}

/* the plan (port_row_steps, count of them) as code at at; 0 where a step
   is not taken. *end: where the code ends */
static int port_row_code_write(unsigned char *at, int count, unsigned char **end)
{
	struct port_row_writer c;
	unsigned char *loop;
	int k;
	c.at = at;
	c.refused = 0;
	port_rc_byte(&c, 0x53);                 /* push ebx */
	port_rc_byte(&c, 0x56);                 /* push esi */
	port_rc_byte(&c, 0x8b);                 /* mov ebx, [esp + 12]: the group's rows */
	port_rc_byte(&c, 0x5c);
	port_rc_byte(&c, 0x24);
	port_rc_byte(&c, 12);
	port_rc_byte(&c, 0x8b);                 /* mov esi, [esp + 16]: the groups */
	port_rc_byte(&c, 0x74);
	port_rc_byte(&c, 0x24);
	port_rc_byte(&c, 16);
	loop = c.at;
	for (k = 0; k < count && !c.refused; k++)
	{
		c.step = &port_row_steps[k];
		port_rc_step(&c);
	}
	port_rc_look(&c);
	port_rc_byte(&c, 0x83);                 /* add ebx, 16: the next group */
	port_rc_byte(&c, 0xc3);
	port_rc_byte(&c, (unsigned)sizeof(__m128));
	port_rc_byte(&c, 0x4e);                 /* dec esi */
	port_rc_byte(&c, 0x0f);                 /* jnz loop */
	port_rc_byte(&c, 0x85);
	port_rc_word(&c, (DWORD)((uintptr_t)loop - ((uintptr_t)c.at + 4)));
	port_rc_byte(&c, 0x5e);                 /* pop esi */
	port_rc_byte(&c, 0x5b);                 /* pop ebx */
	port_rc_byte(&c, 0xc3);                 /* ret */
	*end = c.at;
	return !c.refused;
}

#endif /* PORT_ROW_CODE_ARM64 */

#ifdef PORT_ROW_CODE_ARM64
#define PORT_ROW_CODE_RUN port_row_code_pages_run
#else
#define PORT_ROW_CODE_RUN port_host_code_pages_run
#endif

/* the selected program's code and shape, kept or made now; 0 where the
   loops must run it (then planned, unless the shape is known) */
static int port_row_code_find(void)
{
	DWORD const count = port_program_four_steps, *words = port_program_memory[port_program_start];
	DWORD hash = count * 0x9e3779b1u, i;
	struct port_row_kept *kept;
	unsigned char *at;
	size_t room;
	unsigned slot;
	static int failed;
	for (i = 0; i < 4 * count; i++)
		hash = (hash ^ words[i]) * 0x01000193u + (hash >> 15);
	for (slot = hash & (PORT_ROW_CODE_SLOTS - 1); port_row_kept_at[slot]; slot = (slot + 1) & (PORT_ROW_CODE_SLOTS - 1))
	{
		kept = &port_row_kept[port_row_kept_at[slot] - 1];
		if (kept->hash == hash && kept->count == count && !memcmp(kept->words, words, 16 * (size_t)count))
		{
			port_row_code_counted[2]++;
			port_row_code = kept->code;
			port_row_shape = kept->shape;
			return kept->code != NULL;
		}
	}
	if (failed)
		return 0;
	if (!port_row_code_memory)
	{
		/* (the name is the mapping's in the Linux process's map, for a
		   profile; NULL where the host gives no memory that can run: the
		   loops then run every program) */
#ifdef PORT_ROW_CODE_ARM64
		void *mapped = port_row_code_pages(PORT_ROW_CODE_BYTES);
#else
		void *mapped = port_host_code_pages(PORT_ROW_CODE_BYTES, "port vertex code");
#endif
		if (!mapped)
		{
			failed = 1;
			return 0;
		}
		port_row_code_memory = port_row_code_next = mapped;
	}
	if (port_row_kept_count == PORT_ROW_CODE_MOST || (size_t)(port_row_code_memory + PORT_ROW_CODE_BYTES -
		port_row_code_next) < 16 * (size_t)count + PORT_ROW_CODE_STEP * ((size_t)count + 1))
	{
		/* full: from nothing again (no code is running) */
		memset(port_row_kept_at, 0, sizeof(port_row_kept_at));
		port_row_kept_count = 0;
		port_row_code_next = port_row_code_memory;
		slot = hash & (PORT_ROW_CODE_SLOTS - 1);
	}
	port_program_plan_rows();
	port_row_steps_planned = 1;
	/* the pages it goes into may be written now, and run after it (only
	   this thread runs the code) */
	room = 16 * (size_t)count + PORT_ROW_CODE_STEP * ((size_t)count + 1);
	at = port_row_code_next;
	if (PORT_ROW_CODE_RUN(at, room, 0))
	{
		failed = 1;
		return 0;
	}
	kept = &port_row_kept[port_row_kept_count++];
	port_row_kept_at[slot] = (unsigned short)port_row_kept_count;
	kept->hash = hash;
	kept->count = count;
	kept->shape = port_row_shape;
	memcpy(port_row_code_next, words, 16 * (size_t)count);
	kept->words = (DWORD const *)(void const *)port_row_code_next;
	port_row_code_next += 16 * (size_t)count;
	{
		unsigned char *end;
#ifdef PORT_ROW_CODE_ARM64
		if (port_row_count == (int)count && port_row_code_write(port_row_code_next,
			(size_t)(at + room - port_row_code_next), port_row_count, &end))
#else
		if (port_row_count == (int)count && port_row_code_write(port_row_code_next, port_row_count, &end))
#endif
		{
			kept->code = (port_row_code_run *)(void *)port_row_code_next;
			port_row_code_next = (unsigned char *)(((uintptr_t)end + 63) & ~(uintptr_t)63);
			port_row_code_counted[1]++;
		}
		else
		{
			kept->code = NULL;
			port_row_code_counted[3]++;
		}
	}
	if (PORT_ROW_CODE_RUN(at, room, 1))
	{
		/* no page of it runs: the loops do, from now on */
		memset(port_row_kept_at, 0, sizeof(port_row_kept_at));
		failed = 1;
		return 0;
	}
	port_row_code = kept->code;
	return kept->code != NULL;
}
#else
static int port_row_code_find(void)
{
	return 0;
}
#endif

/* the selected program made ready for its blocks: its code found or made,
   and its plan where the loops run it or are compared with the code */
static void port_program_rows_begin(void)
{
	int const mode = port_row_code_on();
	port_row_code = NULL;
	port_row_steps_planned = 0;
	if (mode && port_program_wide)
		port_row_code_find();
	if (!port_row_steps_planned && (!port_row_code || mode == 2))
		port_program_plan_rows();
	port_row_count = (int)port_program_four_steps;
	port_row_at = port_program_start;
}

/* HALO2_PORT_VERTEX_ROWS, read at the first block: unset or 1 the rows,
   0 round 365's runner */
static int port_program_rows_asked(void)
{
	if (port_program_rows < 0)
	{
		char const *asked = getenv("HALO2_PORT_VERTEX_ROWS");
		port_program_rows = !(asked && !strcmp(asked, "0"));
	}
	return port_program_rows;
}

/* lane 7's round 348: the block by the program's own code; 0 where its
   result may not be the loops', which must then run it again.

   The code multiplies with the host's plain instruction, whose product of
   0 and an infinity or a NaN is a NaN where port_row_mul's is 0. Giving
   every product port_row_mul's look would cost the code more than the
   products themselves, for something a few vertices in ten million come
   to, so the processor's own flag is asked once a block instead: it is set
   by a product of 0 and an infinity, and by a compare, a minimum, a
   maximum or a conversion that takes a NaN in, and it stays set. A NaN
   that should have been 0 either sets it where it is made; or came in
   from an input or a constant, and then goes from operation to operation
   as a NaN until one of those takes it (the lane-by-lane operations say
   so themselves, port_row_code_scalar), or it reaches a result, which
   port_rc_look looks at; or nothing reads it. The flag set for another
   reason costs the block a second run and nothing else */
static unsigned long port_row_code_again;
static int port_row_code_run_whole(__m128 rows[PORT_ROWS][PORT_PROGRAM_GROUPS], int groups)
{
#ifdef PORT_ROW_CODE_ARM64
	/* the invalid-operation flag (bit 0 of FPSR) alone, without the control word's translation */
	unsigned long long flags;
	__asm__ __volatile__("mrs %0, fpsr" : "=r"(flags));
	if (flags & 1u)
		__asm__ __volatile__("msr fpsr, %0" : : "r"(flags & ~1ull));
	port_row_code(&rows[0][0], groups);
	__asm__ __volatile__("mrs %0, fpsr" : "=r"(flags));
	if (!(flags & 1u))
		return 1;
#else
	unsigned const flags = _mm_getcsr();
	if (flags & _MM_EXCEPT_INVALID)
		_mm_setcsr(flags & ~(unsigned)_MM_EXCEPT_INVALID);
	port_row_code(&rows[0][0], groups);
	if (!(_mm_getcsr() & _MM_EXCEPT_INVALID))
		return 1;
#endif
	port_row_code_again++;
	if (!port_row_steps_planned)
	{
		port_program_plan_rows();
		port_row_steps_planned = 1;
	}
	return 0;
}

unsigned long port_program_code_again_count(void)
{
	return port_row_code_again;
}

/* the code's check: the block's rows run by the loops too, and every part
   a vertex's result reads compared (where the code's result is the one
   taken) */
static __attribute__((noinline)) void port_row_code_check(__m128 rows[PORT_ROWS][PORT_PROGRAM_GROUPS],
	float address[PORT_PROGRAM_GROUPS][4], int groups)
{
	static __m128 again[PORT_ROWS][PORT_PROGRAM_GROUPS];
	int i, different = 0;
	memcpy(again, rows, sizeof(again));
	port_program_rows_steps(again, address, groups);
	if (!port_row_code_run_whole(rows, groups))
		memcpy(rows, again, sizeof(again));
	for (i = 0; i < 64; i++)
	{
		int const output = i / 4;
		if (output == 0 || ((port_row_shape.outputs & (1u << output)) && (output == 3 || output == 4 ||
			output == 7 || output == 8 ||
			(output >= 9 && output <= 12) || ((output == 5 || output == 6) && !(i & 3)))))
			different |= memcmp(rows[PORT_ROW_OUTPUT + i], again[PORT_ROW_OUTPUT + i], (size_t)groups * sizeof(__m128)) != 0;
	}
	port_row_code_counted[4]++;
	if (different)
	{
		port_row_code_counted[5]++;
		port_graphics_note("graphics: vertex code check: a block run by the program's code and by the loops differed");
	}
}

/* the rows as a block starts: the address register, the parts of the
   temporaries and outputs that something reads before the program writes
   them (the plan's; the temporaries' 0, the outputs' (0, 0, 0, 1), as in
   round 365's runner). Round 369: these fills cover every group of a row,
   whatever the block's count: a fill of a count the compiler knows is
   four stores in line, where one of the block's count was a call of the C
   library's fill (about 20 of them a block, 46,000 a frame of map C's
   opening). The groups past the block's count are run by nothing and read
   by nothing */
static inline void port_rows_start(__m128 rows[PORT_ROWS][PORT_PROGRAM_GROUPS], float address[PORT_PROGRAM_GROUPS][4])
{
	__m128 const zero = _mm_setzero_ps(), one = _mm_set1_ps(1.0f);
	int i, g;
	for (g = 0; g < PORT_PROGRAM_GROUPS; g++)
	{
		address[g][0] = address[g][1] = address[g][2] = address[g][3] = 0.0f;
		rows[PORT_ROW_ADDRESS][g] = zero;
		rows[PORT_ROW_WHOLE][g] = zero;
	}
	for (i = 0; i < port_row_shape.zero_count; i++)
		for (g = 0; g < PORT_PROGRAM_GROUPS; g++)
			rows[port_row_shape.zeros[i]][g] = zero;
	for (i = 0; i < port_row_shape.one_count; i++)
		for (g = 0; g < PORT_PROGRAM_GROUPS; g++)
			rows[port_row_shape.ones[i]][g] = one;
}

/* fill: round 368: where not NULL, it fills the input registers' rows
   itself (what: its own), and inputs is not read */
static void port_program_run_rows(float const (*const inputs[])[4], port_program_fill *fill, void const *what,
	struct port_vertex_out *const outs[], int groups, int *fog_out)
{
	__m128 rows[PORT_ROWS][PORT_PROGRAM_GROUPS];
	float address[PORT_PROGRAM_GROUPS][4];
	DWORD read = port_program_four_inputs;
	__m128 const zero = _mm_setzero_ps(), one = _mm_set1_ps(1.0f);
	int i, l, g;
	if (port_row_count < 0 || port_row_at != port_program_start)
		port_program_rows_begin();
	port_rows_start(rows, address);
	for (g = 0; g < PORT_PROGRAM_GROUPS; g++)
		for (i = 0; i < 4; i++)
			rows[PORT_ROW_ZERO + i][g] = zero;
	/* the input registers the program reads, lane by lane into parts */
	if (fill)
		fill(what, 4 * groups, read, (float *)rows[PORT_ROW_INPUT]);
	for (g = 0; !fill && g < groups; g++)
	{
		float const (*const *lanes)[4] = inputs + 4 * g;
		for (i = 0; i < PORT_VERTEX_REGISTERS; i++)
			if (read & (1u << i))
			{
				__m128 x = _mm_loadu_ps(lanes[0][i]), y = _mm_loadu_ps(lanes[1][i]);
				__m128 z = _mm_loadu_ps(lanes[2][i]), w = _mm_loadu_ps(lanes[3][i]);
				_MM_TRANSPOSE4_PS(x, y, z, w);
				rows[PORT_ROW_INPUT + 4 * i][g] = x;
				rows[PORT_ROW_INPUT + 4 * i + 1][g] = y;
				rows[PORT_ROW_INPUT + 4 * i + 2][g] = z;
				rows[PORT_ROW_INPUT + 4 * i + 3][g] = w;
			}
	}
	/* round 368: the program's own code (with its check, the loops too) */
	if (port_row_code)
	{
		if (port_row_code_mode == 2)
			port_row_code_check(rows, address, groups);
		else
		{
			if (port_row_code_run_whole(rows, groups))
			{
				port_program_wide_steps += (unsigned long)(port_row_shape.wide_steps * groups);
				port_program_lane_steps += (unsigned long)(port_row_shape.lane_steps * groups);
			}
			else
			{
				/* (the inputs' rows are as they were filled) */
				port_rows_start(rows, address);
				port_program_rows_steps(rows, address, groups);
			}
		}
		port_row_code_counted[0]++;
	}
	/* a full block's group count known to the compiler */
	else if (groups == PORT_PROGRAM_GROUPS)
		port_program_rows_steps(rows, address, PORT_PROGRAM_GROUPS);
	else
		port_program_rows_steps(rows, address, groups);
	/* each vertex's result from its lanes, as round 365's runner makes it */
	for (g = 0; g < groups; g++)
	{
		struct port_vertex_out *const *lanes = outs + 4 * g;
		float fog[4], size[4];
		int const parts = port_two_sided() ? 9 : 7;
		for (i = 0; i < parts; i++)
		{
			static unsigned char const from[9] = { 0, 3, 4, 9, 10, 11, 12, 7, 8 };
			static size_t const place[9] = { offsetof(struct port_vertex_out, x),
				offsetof(struct port_vertex_out, color), offsetof(struct port_vertex_out, specular),
				offsetof(struct port_vertex_out, texture[0]), offsetof(struct port_vertex_out, texture[1]),
				offsetof(struct port_vertex_out, texture[2]), offsetof(struct port_vertex_out, texture[3]),
				offsetof(struct port_vertex_out, back[0]), offsetof(struct port_vertex_out, back[1]) };
			int const first = PORT_ROW_OUTPUT + 4 * from[i];
			__m128 x, y, z, w;
			if (from[i] && !(port_row_shape.outputs & (1u << from[i])))
			{
				/* an output the program never writes: (0, 0, 0, 1) in
				   every lane, as the transpose of its first values gives
				   it (and the colours' clamp keeps) */
				__m128 const none = _mm_setr_ps(0.0f, 0.0f, 0.0f, 1.0f);
				_mm_storeu_ps((float *)((char *)lanes[0] + place[i]), none);
				_mm_storeu_ps((float *)((char *)lanes[1] + place[i]), none);
				_mm_storeu_ps((float *)((char *)lanes[2] + place[i]), none);
				_mm_storeu_ps((float *)((char *)lanes[3] + place[i]), none);
				continue;
			}
			x = rows[first][g], y = rows[first + 1][g], z = rows[first + 2][g], w = rows[first + 3][g];
			_MM_TRANSPOSE4_PS(x, y, z, w);
			if (i == 1 || i == 2 || i > 6)
			{
				__m128 v[4];
				int k;
				v[0] = x, v[1] = y, v[2] = z, v[3] = w;
				for (k = 0; k < 4; k++)
				{
					__m128 above = _mm_cmpgt_ps(v[k], one), below = _mm_cmplt_ps(v[k], zero);
					v[k] = _mm_andnot_ps(below, _mm_or_ps(_mm_and_ps(above, one), _mm_andnot_ps(above, v[k])));
				}
				x = v[0], y = v[1], z = v[2], w = v[3];
			}
			_mm_storeu_ps((float *)((char *)lanes[0] + place[i]), x);
			_mm_storeu_ps((float *)((char *)lanes[1] + place[i]), y);
			_mm_storeu_ps((float *)((char *)lanes[2] + place[i]), z);
			_mm_storeu_ps((float *)((char *)lanes[3] + place[i]), w);
		}
		_mm_storeu_ps(fog, port_row_shape.fog ? port_fog_ends(rows[PORT_ROW_OUTPUT + 20][g]) : one);
		_mm_storeu_ps(size, port_row_shape.size ? rows[PORT_ROW_OUTPUT + 24][g] : one);
		for (l = 0; l < 4; l++)
		{
			lanes[l]->fog = fog[l];
			lanes[l]->point_size = size[l];
		}
	}
	*fog_out = port_row_shape.fog;
}
#undef PORT_ROW_GROUPS
#undef PORT_ROW_PARTS

int port_program_run(float const inputs[PORT_VERTEX_REGISTERS][4], struct port_vertex_out *out)
{
	int fog_written = 0, mode = port_program_mode_asked();
	port_program_runs++;
	if (mode == 0)
		port_program_run_words(inputs, out, &fog_written);
	else
	{
		port_program_run_steps(inputs, out, &fog_written);
		if (mode == 2 && !port_program_writes_constants())
		{
			struct port_vertex_out words;
			int fog_words = 0;
			unsigned long faults = port_program_faults;
			memset(&words, 0, sizeof(words));
			port_program_run_words(inputs, &words, &fog_words);
			port_program_faults = faults;
			port_program_checked++;
			if (memcmp(&words, out, port_vertex_out_bytes()) != 0 || fog_words != fog_written)
			{
				port_program_different++;
				port_graphics_note("graphics: vertex plan check: a vertex the decoded program and the words' "
					"interpreter ran differently");
			}
		}
	}
	if (!fog_written)
		port_pixel_counts.fog_unwritten++;
	return 1;
}

/* round 365: n vertices (1 to PORT_PROGRAM_BLOCK) at once, in groups of
   four; the lanes past n up to the next multiple of four repeat lane 0
   and their results go nowhere. Round 368: with fill, the rows' inputs
   filled by it, and inputs NULL (port_program_run_filled) */
static int port_program_block(float const (*const inputs[])[4], port_program_fill *fill, void const *what,
	struct port_vertex_out *const outs[], int n)
{
	int fog_written = 0, l, groups = (n + 3) / 4, mode = port_program_mode_asked();
	if (port_program_rows < 0)
		port_program_rows_asked();
	if (port_program_rows)
	{
		port_program_run_rows(inputs, fill, what, outs, groups, &fog_written);
		port_program_row_blocks++;
	}
	else
	{
		port_program_run_steps_block(inputs, outs, groups, &fog_written);
		port_program_group_blocks++;
	}
	port_program_runs += (unsigned long)n;
	port_program_four_runs += (unsigned long)groups;
	port_program_four_lanes += (unsigned long)n;
	port_program_blocks++;
	for (l = 0; l < n; l++)
	{
		if (mode == 2)
		{
			struct port_vertex_out words;
			int fog_words = 0;
			unsigned long faults = port_program_faults;
			memset(&words, 0, sizeof(words));
			port_program_run_words(inputs[l], &words, &fog_words);
			port_program_faults = faults;
			port_program_checked++;
			if (memcmp(&words, outs[l], port_vertex_out_bytes()) != 0 || fog_words != fog_written)
			{
				port_program_different++;
				port_graphics_note("graphics: vertex plan check: a vertex the decoded program run four at once "
					"and the words' interpreter ran differently");
			}
		}
		if (!fog_written)
			port_pixel_counts.fog_unwritten++;
	}
	return 1;
}

int port_program_run_block(float const (*const inputs[])[4], struct port_vertex_out *const outs[], int n)
{
	return port_program_block(inputs, NULL, NULL, outs, n);
}

/* round 368: whether a block may be run with its inputs filled straight
   into the rows (port_program_run_filled): the rows are the blocks'
   runner, and no check wants each vertex's own registers */
int port_program_rows_ready(void)
{
	return port_program_rows_asked() && port_program_mode_asked() == 1;
}

int port_program_run_filled(port_program_fill *fill, void const *what, struct port_vertex_out *const outs[], int n)
{
	return port_program_block(NULL, fill, what, outs, n);
}

/* round 366: the block runner the next blocks take (1 the rows, 0 round
   365's runner, as HALO2_PORT_VERTEX_ROWS chooses at the first block),
   the one before returned (host/program_test.c runs both on the same
   blocks); the blocks each has run, and the plans made (one at the first
   block after a program is loaded or another selected) */
int port_program_rows_choose(int rows)
{
	int before = port_program_rows_asked();
	port_program_rows = rows ? 1 : 0;
	return before;
}

void port_program_row_counts(unsigned long *rows, unsigned long *groups, unsigned long *plans)
{
	*rows = port_program_row_blocks;
	*groups = port_program_group_blocks;
	*plans = port_program_row_plans;
}

/* round 357: n vertices (1 to 4) at once; the lanes past n repeat lane 0
   and their results go nowhere (round 365: a block of one group) */
int port_program_run_four(float const (*const inputs[4])[4], struct port_vertex_out *const outs[4], int n)
{
	return port_program_run_block(inputs, outs, n);
}

/* round 365: the vertices a stream draw gathers for one block:
   PORT_PROGRAM_BLOCK; HALO2_PORT_VERTEX_BLOCK=n, n of them (rounded down
   to a multiple of four, within 4 and PORT_PROGRAM_BLOCK); 0, four (one
   group, as rounds 357 to 364) */
int port_program_block_lanes(void)
{
	static int lanes;
	if (!lanes)
	{
		char const *block = getenv("HALO2_PORT_VERTEX_BLOCK");
		long asked = block && *block ? strtol(block, NULL, 10) : PORT_PROGRAM_BLOCK;
		if (asked < 4)
			asked = 4;
		if (asked > PORT_PROGRAM_BLOCK)
			asked = PORT_PROGRAM_BLOCK;
		lanes = (int)(asked & ~3L);
	}
	return lanes;
}

/* round 365: the blocks run (a block of one group counts as one) */
unsigned long port_program_block_count(void)
{
	return port_program_blocks;
}

void port_program_four_counts(unsigned long *runs, unsigned long *lanes)
{
	*runs = port_program_four_runs;
	*lanes = port_program_four_lanes;
}

/* round 358: the four-lane run's scalar steps done on all lanes at once
   and lane by lane */
void port_program_wide_counts(unsigned long *wide, unsigned long *lanes)
{
	*wide = port_program_wide_steps;
	*lanes = port_program_lane_steps;
}

void port_program_check_counts(unsigned long *checked, unsigned long *different)
{
	*checked = port_program_checked;
	*different = port_program_different;
}
