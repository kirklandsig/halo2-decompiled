/* port/graphics/graphics_program.c runs the game's vertex programs on
   the host processor for both drawing paths.
   Start at port_program_run for one vertex. For a block of vertices,
   start at port_program_four_ready and follow port_program_block.

   The game loads programs through D3DDevice_LoadVertexShaderProgram.
   vertex_shader_load selects the built-in program, g_vertex_shader_builtin_code,
   or a program from a shader tag. Each program reads the vertex registers
   and the constants the game sets through D3DDevice_SetVertexShaderConstant
   and its other forms. graphics_draw.c and graphics_streams.c pass the
   resulting window positions, colors and other vertex outputs to the
   active rasterizer.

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
     the depth; the center plus 0.5): g_vertex_shader_builtin_code's last instructions
     multiply the position by -86, by the reciprocal of its w, and add
     -85, so a program's position output is already in the window, its
     depth in 24-bit steps.
   - Immediate drawing writes input registers: 0 the position, 3 a
     texture coordinate, 9 a color (interface_quad_draw_corners), and the color is
     read back by the program as one input (g_vertex_shader_builtin_code moves input 9 to the
     first color output).

   The field layout follows the public, open-source descriptions of the
   graphics unit's vertex programs. The port describes it here in its own
   words. With this layout, g_vertex_shader_builtin_code does exactly what
   the constants from interface_quad_set_material and render_view_set_constants
   call for.

   Each operand has a source kind. 1 selects a temporary register,
   2 an input register and 3 a constant. A swizzle selects which source
   component supplies each of x, y, z and w. Each selection takes two
   bits, with x in the highest pair.

   Second word
     25 to 27  scalar operation
     21 to 24  vector operation
     13 to 20  constant index (96 is the game's address 0)
      9 to 12  input register
      8        negate A
      0 to 7   A's swizzle

   Third word
     28 to 31  A's temporary register
     26 to 27  A's source kind
     25        negate B
     17 to 24  B's swizzle
     13 to 16  B's temporary register
     11 to 12  B's source kind
     10        negate C
      2 to 9   C's swizzle
      0 to 1   high two bits of C's temporary register number

   Fourth word
     30 to 31  low two bits of C's temporary register number
     28 to 29  C's source kind
     24 to 27  mask for writing the vector result to a temporary
     20 to 23  result temporary register
     16 to 19  mask for writing the scalar result to a temporary
     12 to 15  output mask
     11        1 for an output register, 0 for a constant
      3 to 10  output address
      2        1 for the scalar result, 0 for the vector result
      1        add the address register's offset to the constant index (port_address_step)
      0        last instruction

   A mask selects x with 8, y with 4, z with 2 and w with 1.
   Temporary 12 is the position output itself. If an instruction has
   a vector operation, its scalar result uses temporary 1 for any
   temporary write. This holds even when the vector operation writes
   only an output.

   An instruction's fields are taken out of its words once,
   the first time its decoded fields are needed after loading (port_program_decode), and
   each vertex then runs the decoded instructions through the same
   single-precision steps in the same order as the words' own
   interpreter, which stays as the reference (port_program_run_words).
   HALO2_PORT_VERTEX_PLAN chooses: unset or 1 the decoded instructions, 0
   the words' interpreter alone, "check" both at every vertex, their
   results compared bit for bit (a program that writes a constant runs
   once, decoded: running it twice would write the constant twice), the
   vertices that differed counted and noted.

   A draw from the vertex streams can run its vertices in blocks of up to 16, one vertex a lane of the
   host's four-wide float registers. With the game's usual rounding, each lane gives the same
   results bit for bit as one vertex alone
   (graphics_program_rows.c); HALO2_PORT_VERTEX_FOUR=0 runs one at a time. */

#define _GNU_SOURCE
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_settings.h"
#include "graphics_program_internal.h"

/* ---- the program memory ---- */

DWORD port_program_memory[PORT_PROGRAM_SLOTS][4];
DWORD port_program_loaded;
DWORD port_program_start;
/* the instructions decoded, a slot each, until a program is loaded over the slot */
static struct port_program_step port_program_steps[PORT_PROGRAM_SLOTS];
static unsigned char port_program_decoded[PORT_PROGRAM_SLOTS];
/* whether the program at a start writes a constant (-1: not yet known) */
static struct { int writes; DWORD start; } port_program_constants = { -1, 0 };
struct port_program_blocks port_program_blocks = { -1, 0, 0, 0 };

/* the vertices run, and the operations the stage did not know; the groups of four run, their vertices, and the blocks
   they came in */
static unsigned long port_program_runs, port_program_faults;
static unsigned long port_program_four_runs, port_program_four_lanes, port_program_block_runs;
/* the plan's check: the vertices compared, and those that differed */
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
		memcpy(port_program_memory[address + i], program + 1 + 4 * i, sizeof(port_program_memory[0]));
		port_program_decoded[address + i] = 0;
	}
	port_program_constants.writes = -1;
	port_program_blocks.ready = -1;
	port_program_rows_forget();
	if (address + count > port_program_loaded)
		port_program_loaded = address + count;
	port_program_start = address;
}

void port_program_select(DWORD address)
{
	port_program_start = address < PORT_PROGRAM_SLOTS ? address : 0;
}

int port_program_ready(void)
{
	return port_program_loaded > port_program_start;
}

/* ---- the decoded instructions ---- */

static DWORD port_field(DWORD word, int bit, int bits)
{
	return (word >> bit) & ((1u << bits) - 1u);
}

/* the operands each vector operation reads (A 1, B 2, C 4): none for 0; A for the move and the address (13); A and C for
   the sum (3); all three for the multiply-add (4); A and B for the others; an operation not known reads none */
static unsigned char const port_vector_reads[16] = { 0, 1, 3, 5, 7, 3, 3, 3, 3, 3, 3, 3, 3, 1, 0, 0 };

/* takes an instruction's fields out of its words */
static void port_program_decode(DWORD slot)
{
	DWORD const *word = port_program_memory[slot];
	struct port_program_step *step = &port_program_steps[slot];
	/* two bits a part, x's the highest */
	DWORD const swizzle[3] = { port_field(word[1], 0, 8), port_field(word[2], 17, 8), port_field(word[2], 2, 8) };
	int i, k;
	memset(step, 0, sizeof(*step));
	step->scalar_op = (unsigned char)port_field(word[1], 25, 3);
	step->vector_op = (unsigned char)port_field(word[1], 21, 4);
	step->constant_index = (long)port_field(word[1], 13, 8);
	step->input = (unsigned char)port_field(word[1], 9, 4);
	step->operand[0].kind = (unsigned char)port_field(word[2], 26, 2);
	step->operand[0].temporary = (unsigned char)port_field(word[2], 28, 4);
	step->operand[0].negate = (unsigned char)port_field(word[1], 8, 1);
	step->operand[1].kind = (unsigned char)port_field(word[2], 11, 2);
	step->operand[1].temporary = (unsigned char)port_field(word[2], 13, 4);
	step->operand[1].negate = (unsigned char)port_field(word[2], 25, 1);
	step->operand[2].kind = (unsigned char)port_field(word[3], 28, 2);
	step->operand[2].temporary = (unsigned char)((port_field(word[2], 0, 2) << 2) | port_field(word[3], 30, 2));
	step->operand[2].negate = (unsigned char)port_field(word[2], 10, 1);
	for (k = 0; k < 3; k++)
		for (i = 0; i < 4; i++)
			step->operand[k].swizzle[i] = (unsigned char)((swizzle[k] >> (6 - 2 * i)) & 3);
	step->vector_mask = (unsigned char)port_field(word[3], 24, 4);
	step->result_temporary = (unsigned char)port_field(word[3], 20, 4);
	step->scalar_mask = (unsigned char)port_field(word[3], 16, 4);
	step->output_mask = (unsigned char)port_field(word[3], 12, 4);
	step->output_is_register = (unsigned char)port_field(word[3], 11, 1);
	step->output_address = port_field(word[3], 3, 8);
	step->output_from_scalar = (unsigned char)port_field(word[3], 2, 1);
	step->indexed = (unsigned char)port_field(word[3], 1, 1);
	step->last = (unsigned char)(word[3] & 1);
	step->reads = (unsigned char)(port_vector_reads[step->vector_op] | (step->scalar_op ? 4 : 0));
	/* the position's temporary mirrors output 0 (the words' interpreter copies the one into the other around each
	   instruction): needed where an operand reads it or a result is written into it */
	step->position = step->result_temporary == PORT_POSITION_TEMPORARY;
	for (k = 0; k < 3; k++)
		if (port_program_step_reads(step, k, PORT_OPERAND_TEMPORARY) &&
			step->operand[k].temporary == PORT_POSITION_TEMPORARY)
			step->position = 1;
	port_program_decoded[slot] = 1;
}

struct port_program_step const *port_program_step_at(DWORD slot)
{
	if (!port_program_decoded[slot])
		port_program_decode(slot);
	return &port_program_steps[slot];
}

/* ---- the operations on one vertex ---- */

/* the parts of a register that the mask names */
static void port_write(float destination[4], float const value[4], DWORD mask)
{
	int i;
	for (i = 0; i < 4; i++)
		if (mask & (8u >> i))
			destination[i] = value[i];
}

/* Return the reciprocal with its magnitude limited to the range in the
   public descriptions, about 5.42e-20 to 1.88e19. Negate the magnitude
   only if the reciprocal compares less than zero. An input of negative
   zero gives the negative upper limit. If the reciprocal itself is
   negative zero, the result is the positive lower limit. */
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

/* Multiply two floats, and below add two, with the same bits at every
   level of optimization. The two runners of one vertex below use them (the
   words' interpreter and the steps'). A product of zero and an infinity or
   NaN is zero (see port_word_mul). Every other result is that of the one
   x86 instruction with the first operand in the result register.

   Where both operands are NaNs the host keeps the one its result register
   held. The compiler takes a product and a sum as commutative and picks
   that register itself, so plain C keeps one NaN at one level of
   optimization and the other at another. Written so, the NaN kept is the
   one named first at every level: a product keeps A's; a sum of A and C
   keeps A's; a product with C added the product's; a dot product's first
   sum the first product's over the second's, then the third product's over
   the sum so far, then the fourth product's over that, or (with B's fourth
   part added) the sum's over B's fourth part. */
static inline float port_word_mul(float a, float b)
{
	float product = a;
#if defined(__i386__) || defined(__x86_64__)
	__asm__("mulss %1, %0" : "+x"(product) : "x"(b));
#else
	product = port_mul_ordered(a, b);   /* port/compat/not_x86 */
#endif
	/* The graphics unit multiplies zero by infinity or NaN to give
	   zero, as the public descriptions of its vertex programs specify.
	   The host gives NaN instead. The game's programs multiply the
	   infinite reciprocal square root of a zero squared length by
	   the zero components that produced it. A NaN in the resulting
	   vertex color can turn triangles black. */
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

/* the vector operation on one vertex: the four parts of its result from A's, B's and C's (zeros where it has none), or
   the address register */
static void port_program_vector(DWORD vector_op, float const a[4], float const b[4], float const c[4], float vector[4],
	float *address)
{
	int i;
	memset(vector, 0, 4 * sizeof(float));
	switch (vector_op)
	{
	case PORT_VECTOR_NONE: break;
	case PORT_VECTOR_MOVE: memcpy(vector, a, 4 * sizeof(float)); break;
	/* the products and sums with their first operand named
	   (port_word_mul, port_word_add above) */
	case PORT_VECTOR_MULTIPLY: for (i = 0; i < 4; i++) vector[i] = port_word_mul(a[i], b[i]); break;
	case PORT_VECTOR_ADD: for (i = 0; i < 4; i++) vector[i] = port_word_add(a[i], c[i]); break;
	case PORT_VECTOR_MULTIPLY_ADD: for (i = 0; i < 4; i++) vector[i] = port_word_add(port_word_mul(a[i], b[i]), c[i]); break;
	case PORT_VECTOR_DOT3: vector[0] = port_word_dot3(a, b);
		vector[1] = vector[2] = vector[3] = vector[0]; break;
	case PORT_VECTOR_DOT_POINT: vector[0] = port_word_add(port_word_dot3(a, b), b[3]);
		vector[1] = vector[2] = vector[3] = vector[0]; break;
	case PORT_VECTOR_DOT4: vector[0] = port_word_add(port_word_mul(a[3], b[3]), port_word_dot3(a, b));
		vector[1] = vector[2] = vector[3] = vector[0]; break;
	case PORT_VECTOR_DISTANCE:
		vector[0] = 1.0f;
		vector[1] = port_word_mul(a[1], b[1]);
		vector[2] = a[2];
		vector[3] = b[3];
		break;
	case PORT_VECTOR_LEAST: for (i = 0; i < 4; i++) vector[i] = a[i] < b[i] ? a[i] : b[i]; break;
	case PORT_VECTOR_MOST: for (i = 0; i < 4; i++) vector[i] = a[i] >= b[i] ? a[i] : b[i]; break;
	case PORT_VECTOR_BELOW: for (i = 0; i < 4; i++) vector[i] = a[i] < b[i] ? 1.0f : 0.0f; break;
	case PORT_VECTOR_NOT_BELOW: for (i = 0; i < 4; i++) vector[i] = a[i] >= b[i] ? 1.0f : 0.0f; break;
	case PORT_VECTOR_ADDRESS: *address = a[0]; break;
	default:
		port_program_faults++;
		port_graphics_note("graphics: a vertex program operation the vertex stage does not know was skipped");
		break;
	}
}

void port_program_scalar(DWORD scalar_op, float const c[4], float scalar[4])
{
	float s;
	switch (scalar_op)
	{
	case PORT_SCALAR_MOVE: memcpy(scalar, c, 4 * sizeof(float)); break;
	case PORT_SCALAR_OVER: s = c[0]; scalar[0] = scalar[1] = scalar[2] = scalar[3] = 1.0f / s; break;
	case PORT_SCALAR_OVER_HELD: s = c[0]; scalar[0] = scalar[1] = scalar[2] = scalar[3] = port_rcc(s); break;
	case PORT_SCALAR_OVER_ROOT: s = c[0]; scalar[0] = scalar[1] = scalar[2] = scalar[3] = 1.0f / sqrtf(fabsf(s)); break;
	case PORT_SCALAR_POWER:
	{
		s = c[0];
		float const whole = port_floorf(s);
		scalar[0] = exp2f(whole);
		scalar[1] = s - whole;
		scalar[2] = exp2f(s);
		scalar[3] = 1.0f;
		break;
	}
	case PORT_SCALAR_LOGARITHM:
		s = c[0];
		if (s == 0.0f)
		{
			scalar[0] = scalar[2] = -INFINITY;
			scalar[1] = 1.0f;
		}
		else
		{
			float const logarithm = log2f(fabsf(s));
			float const e = port_floorf(logarithm);
			scalar[0] = e;
			scalar[1] = fabsf(s) / exp2f(e);
			scalar[2] = logarithm;
		}
		scalar[3] = 1.0f;
		break;
	case PORT_SCALAR_LIGHT:
	{
		float const max_exponent = 127.9961f;
		float power = c[3] < -max_exponent ? -max_exponent : c[3] > max_exponent ? max_exponent : c[3];
		scalar[0] = scalar[3] = 1.0f;
		scalar[1] = c[0] > 0.0f ? c[0] : 0.0f;
		scalar[2] = c[0] > 0.0f && c[1] > 0.0f ? powf(c[1], power) : 0.0f;
		break;
	}
	default: scalar[0] = scalar[1] = scalar[2] = scalar[3] = 0.0f; break;
	}
}

/* ---- one vertex through the program ---- */

/* the registers one vertex's run works in */
struct port_program_registers
{
	float temporaries[16][4], outputs[16][4];
	float address;                       /* the address register */
	int fog_written, size_written;       /* whether the program wrote the fog output, the point size output */
};

static void port_registers_begin(struct port_program_registers *r)
{
	int i;
	memset(r, 0, sizeof(*r));
	for (i = 0; i < 16; i++)
		r->outputs[i][3] = 1.0f;
}

/* an instruction's result to an output register, or to a constant */
static void port_registers_output(struct port_program_registers *r, int is_register, DWORD address, float const value[4],
	DWORD mask)
{
	if (is_register)
	{
		port_write(r->outputs[address & 15], value, mask);
		r->fog_written |= (address & 15) == PORT_OUTPUT_FOG;
		r->size_written |= (address & 15) == PORT_OUTPUT_POINT_SIZE;
	}
	else if (address < PORT_VERTEX_CONSTANTS)
		port_write(port_graphics.vertex_constants[address], value, mask);
}

/* Return a finite fog factor unchanged. Map positive infinity to 1
   and negative infinity or NaN to 0. The pixel stage limits the factor
   to the range from 0 to 1 when it uses it.
   Interpolating a nonfinite corner value across a triangle can give
   NaN at every pixel. The software path would draw black there and
   the backend would draw the fog color. */
static float port_fog_end(float fog)
{
	return fog - fog == 0.0f ? fog : fog > 0.0f ? 1.0f : 0.0f;
}

/* Clamp a color component to [0, 1], preserving NaNs and the sign of zero. */
static inline __attribute__((always_inline)) float port_vertex_channel(float value)
{
	return value < 0.0f ? 0.0f : value > 1.0f ? 1.0f : value;
}

/* the vertex's result from its outputs */
static void port_registers_result(struct port_program_registers const *r, struct port_vertex_out *out)
{
	float const (*outputs)[4] = r->outputs;
	int i;
	out->x = outputs[0][0];
	out->y = outputs[0][1];
	out->z = outputs[0][2];
	out->w = outputs[0][3];
	for (i = 0; i < 4; i++)
		out->color[i] = port_vertex_channel(outputs[3][i]);
	for (i = 0; i < 4; i++)
		out->specular[i] = port_vertex_channel(outputs[4][i]);
	/* the texture coordinates: outputs 9 to 12 for stages 0 to 3 */
	for (i = 0; i < 16; i++)
		out->texture[i / 4][i % 4] = outputs[9 + i / 4][i % 4];
	/* the fog factor: output 5's first part (the outputs in the order the
	   game's programs and the public descriptions of the vertex programs
	   give: the position 0, the two colors 3 and 4, the fog 5, the point
	   size 6, the two colors of a triangle's back 7 and 8, the
	   texture coordinates 9 to 12). A program that wrote none leaves the
	   pixel as it is: a factor of 1 (the port's choice), counted; one that
	   is no finite number is brought to an end (port_fog_end) */
	out->fog = r->fog_written ? port_fog_end(outputs[PORT_OUTPUT_FOG][0]) : 1.0f;
	/* a point's size: output 6's first part (the point size output, in
	   the public descriptions' order; the weather's points pass their
	   size to the program in the position's fourth part,
	   view_projection_and_weather.cpp), in pixels; a program that writes none draws a
	   point one pixel square (the port's choice: the game names no point
	   size state) */
	out->point_size = r->size_written ? outputs[PORT_OUTPUT_POINT_SIZE][0] : 1.0f;
	if (port_two_sided())
		for (i = 0; i < 8; i++)
			out->back[i / 4][i % 4] = port_vertex_channel(outputs[PORT_OUTPUT_BACK_COLOR + i / 4][i % 4]);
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
	case PORT_OPERAND_TEMPORARY: source = temporaries[temporary & 15]; break;
	case PORT_OPERAND_INPUT: source = input; break;
	case PORT_OPERAND_CONSTANT: source = constant; break;
	default: source = NULL; break;
	}
	for (i = 0; i < 4; i++)
		value[i] = source ? source[(swizzle >> (6 - 2 * i)) & 3] : 0.0f;
	for (i = 0; i < 4; i++)
		out[i] = negate ? -value[i] : value[i];
}

/* one vertex by the words' interpreter (the reference): it takes every field out of every instruction's words at every
   vertex. Returns whether the program wrote the fog */
static int port_program_run_words(float const inputs[PORT_VERTEX_REGISTERS][4], struct port_vertex_out *out)
{
	struct port_program_registers r;
	DWORD pc;
	port_registers_begin(&r);
	for (pc = port_program_start; pc < port_program_loaded; pc++)
	{
		DWORD const *word = port_program_memory[pc];
		DWORD const scalar_op = port_field(word[1], 25, 3), vector_op = port_field(word[1], 21, 4);
		DWORD const c_temporary = (port_field(word[2], 0, 2) << 2) | port_field(word[3], 30, 2);
		DWORD const vector_mask = port_field(word[3], 24, 4), result_temporary = port_field(word[3], 20, 4);
		DWORD const scalar_mask = port_field(word[3], 16, 4), output_mask = port_field(word[3], 12, 4);
		DWORD const output_from_scalar = port_field(word[3], 2, 1), indexed = port_field(word[3], 1, 1);
		float const *input = inputs[port_field(word[1], 9, 4)];
		float const *constant = port_program_constant((long)port_field(word[1], 13, 8) +
			(indexed ? port_address_step(r.address) : 0));
		float const (*temporaries)[4] = (float const (*)[4])r.temporaries;
		float a[4], b[4], c[4], vector[4], scalar[4];
		/* the position's temporary is output 0 */
		memcpy(r.temporaries[PORT_POSITION_TEMPORARY], r.outputs[0], sizeof(r.outputs[0]));
		port_operand(a, port_field(word[2], 26, 2), port_field(word[2], 28, 4), port_field(word[1], 0, 8),
			port_field(word[1], 8, 1), temporaries, input, constant);
		port_operand(b, port_field(word[2], 11, 2), port_field(word[2], 13, 4), port_field(word[2], 17, 8),
			port_field(word[2], 25, 1), temporaries, input, constant);
		port_operand(c, port_field(word[3], 28, 2), c_temporary, port_field(word[2], 2, 8),
			port_field(word[2], 10, 1), temporaries, input, constant);
		port_program_vector(vector_op, a, b, c, vector, &r.address);
		port_program_scalar(scalar_op, c, scalar);
		/* the results: the vector one to its temporary, the scalar one to
		   its own, or to temporary 1 whenever the instruction has a vector
		   operation too, even one that writes only an output: the game's
		   own programs read it there (the window transform at the end of
		   the title scene's programs pairs the reciprocal of w with a
		   multiply into a texture output, and its last instruction reads
		   the reciprocal from temporary 1's w); one of them to an output
		   or a constant */
		if (vector_op && vector_op != PORT_VECTOR_ADDRESS)
			port_write(r.temporaries[result_temporary], vector, vector_mask);
		if (scalar_op)
			port_write(r.temporaries[vector_op ? 1 : result_temporary], scalar, scalar_mask);
		/* what was just written to the position's temporary is in output 0
		   before this instruction's own output is written, and an output 0
		   written by the same instruction stands */
		memcpy(r.outputs[0], r.temporaries[PORT_POSITION_TEMPORARY], sizeof(r.outputs[0]));
		if (output_mask && (output_from_scalar ? scalar_op : vector_op))
			port_registers_output(&r, (int)port_field(word[3], 11, 1), port_field(word[3], 3, 8),
				output_from_scalar ? scalar : vector, output_mask);
		if (word[3] & 1)
			break;
	}
	port_registers_result(&r, out);
	return r.fog_written;
}

/* an operand, as port_operand reads it (one from nowhere reads zeros, negated to minus zero as there) */
static void port_program_fetch(float out[4], struct port_program_operand const *operand,
	struct port_program_registers const *r, float const *input, float const *constant)
{
	static float const zero[4];
	float const *source = operand->kind == PORT_OPERAND_TEMPORARY ? r->temporaries[operand->temporary] :
		operand->kind == PORT_OPERAND_INPUT ? input : operand->kind == PORT_OPERAND_CONSTANT ? constant : zero;
	int i;
	for (i = 0; i < 4; i++)
	{
		float const value = source[operand->swizzle[i]];
		out[i] = operand->negate ? -value : value;
	}
}

/* one vertex through the decoded instructions: the words' interpreter's steps, in its order. Returns whether the
   program wrote the fog */
static int port_program_run_steps(float const inputs[PORT_VERTEX_REGISTERS][4], struct port_vertex_out *out)
{
	struct port_program_registers r;
	DWORD pc;
	port_registers_begin(&r);
	for (pc = port_program_start; pc < port_program_loaded; pc++)
	{
		struct port_program_step const *step = port_program_step_at(pc);
		float const *constant = port_program_constant(step->constant_index +
			(step->indexed ? port_address_step(r.address) : 0));
		float operand[3][4], vector[4], scalar[4];
		int k;
		if (step->position)
			memcpy(r.temporaries[PORT_POSITION_TEMPORARY], r.outputs[0], sizeof(r.outputs[0]));
		for (k = 0; k < 3; k++)
			port_program_fetch(operand[k], &step->operand[k], &r, inputs[step->input], constant);
		port_program_vector(step->vector_op, operand[0], operand[1], operand[2], vector, &r.address);
		port_program_scalar(step->scalar_op, operand[2], scalar);
		if (step->vector_op && step->vector_op != PORT_VECTOR_ADDRESS)
			port_write(r.temporaries[step->result_temporary], vector, step->vector_mask);
		if (step->scalar_op)
			port_write(r.temporaries[step->vector_op ? 1 : step->result_temporary], scalar, step->scalar_mask);
		if (step->result_temporary == PORT_POSITION_TEMPORARY)
			memcpy(r.outputs[0], r.temporaries[PORT_POSITION_TEMPORARY], sizeof(r.outputs[0]));
		if (port_program_step_outputs(step))
			port_registers_output(&r, step->output_is_register, step->output_address,
				step->output_from_scalar ? scalar : vector, step->output_mask);
		if (step->last)
			break;
	}
	port_registers_result(&r, out);
	return r.fog_written;
}

/* ---- what the selected program is like ---- */

/* Return 1 if the selected program sends a result to a constant.
   Check instructions from the selected start through the last instruction.
   A constant write can change what the next vertex reads. Running the
   program again for a check would repeat the write. Reusing an earlier
   vertex result would skip the write. */
int port_program_writes_constants(void)
{
	DWORD pc;
	if (port_program_constants.writes >= 0 && port_program_constants.start == port_program_start)
		return port_program_constants.writes;
	port_program_constants.writes = 0;
	port_program_constants.start = port_program_start;
	for (pc = port_program_start; pc < port_program_loaded; pc++)
	{
		struct port_program_step const *step = port_program_step_at(pc);
		if (port_program_step_outputs(step) && !step->output_is_register)
			port_program_constants.writes = 1;
		if (step->last)
			break;
	}
	return port_program_constants.writes;
}

/* HALO2_PORT_VERTEX_PLAN: 1 the decoded instructions (unset too), 0 the words, 2 ("check") both */
static int port_program_mode(void)
{
	static int mode = -1;
	if (mode < 0)
		mode = port_graphics_check_mode(getenv("HALO2_PORT_VERTEX_PLAN"));
	return mode;
}

/* whether the setting lets vertices run in blocks */
static int port_program_blocks_on(void)
{
	static int on = -1;
	if (on < 0)
	{
		char const *four = getenv("HALO2_PORT_VERTEX_FOUR");
		on = !(four && !strcmp(four, "0"));
	}
	return on && port_program_mode() != 0;
}

/* Returns 1 if the selected vertex program can run in blocks. Returns 0 if its vertices must run one at
   a time: the program writes constants or uses an unknown operation, or a setting turns blocks off.
   Call this before running a block. When it returns 1, port_program_blocks
   holds the program's step count and a mask of the input registers it reads.

   Each lane of a block matches port_program_run_steps bit for bit. HALO2_PORT_VERTEX_PLAN=check compares
   each lane with the words' interpreter (port_program_check). The reuse check in graphics_streams.c also
   runs each reused vertex by itself and compares the results bit for bit. port_row_exponent in
   graphics_program_internal.h provides a shortcut for powers and logarithms that do not need the z component. */
int port_program_four_ready(void)
{
	struct port_program_blocks *found = &port_program_blocks;
	DWORD pc;
	if (!port_program_blocks_on())
		return 0;
	if (found->ready >= 0 && found->start == port_program_start)
		return found->ready;
	found->ready = !port_program_writes_constants();
	found->start = port_program_start;
	found->steps = found->inputs = 0;
	for (pc = port_program_start; found->ready && pc < port_program_loaded; pc++)
	{
		struct port_program_step const *step = port_program_step_at(pc);
		int k;
		found->steps++;
		if (step->vector_op > PORT_VECTOR_ADDRESS)
			found->ready = 0;
		for (k = 0; k < 3; k++)
			if (port_program_step_reads(step, k, PORT_OPERAND_INPUT))
				found->inputs |= 1u << step->input;
		if (step->last)
			break;
	}
	return found->ready;
}

/* ---- running it ---- */

/* HALO2_PORT_VERTEX_PLAN=check: a vertex that the decoded program ran, run by
   the words' interpreter too, and compared */
static void port_program_check(float const inputs[PORT_VERTEX_REGISTERS][4], struct port_vertex_out const *out,
	int fog_written)
{
	struct port_vertex_out words;
	int fog_words;
	unsigned long const faults = port_program_faults;
	memset(&words, 0, sizeof(words));
	fog_words = port_program_run_words(inputs, &words);
	port_program_faults = faults;
	port_program_checked++;
	if (memcmp(&words, out, port_vertex_out_bytes()) != 0 || fog_words != fog_written)
	{
		port_program_different++;
		port_graphics_note("graphics: vertex plan check: a vertex the decoded program and the words' "
			"interpreter ran differently");
	}
}

int port_program_run(float const inputs[PORT_VERTEX_REGISTERS][4], struct port_vertex_out *out)
{
	int const mode = port_program_mode();
	int const fog_written = mode == 0 ? port_program_run_words(inputs, out) : port_program_run_steps(inputs, out);
	port_program_runs++;
	if (mode == 2 && !port_program_writes_constants())
		port_program_check(inputs, out, fog_written);
	if (!fog_written)
		port_pixel_counts.fog_unwritten++;
	return 1;
}

/* Run n vertices through the selected program or a part of it, in groups
   of four, with n from 1 to PORT_PROGRAM_BLOCK. Always return 1.
   The caller supplies inputs and output places through the next multiple
   of four. If port_program_rows_ready returns 1, the caller may instead
   pass NULL for inputs and supply a fill callback. The callback writes
   the inputs directly into the rows. The output padding still applies.
   A vertex run in two parts counts as run twice. PORT_PROGRAM_PLACE has
   no fog among its results, so it counts no vertex as lacking it. */
static int port_program_block(enum port_program_part part, float const (*const inputs[])[4], port_program_fill *fill,
	void const *what, struct port_vertex_out *const outs[], int n)
{
	int const groups = (n + 3) / 4, fog_written = port_program_run_rows(part, inputs, fill, what, outs, groups);
	int l;
	port_program_runs += (unsigned long)n;
	port_program_four_runs += (unsigned long)groups;
	port_program_four_lanes += (unsigned long)n;
	port_program_block_runs++;
	if (port_program_mode() == 2)
		for (l = 0; l < n; l++)
			port_program_check(inputs[l], outs[l], fog_written);
	if (!fog_written && part != PORT_PROGRAM_PLACE)
		port_pixel_counts.fog_unwritten += (unsigned)n;
	return 1;
}

int port_program_run_block(float const (*const inputs[])[4], struct port_vertex_out *const outs[], int n)
{
	return port_program_block(PORT_PROGRAM_WHOLE, inputs, NULL, NULL, outs, n);
}

/* whether a block may be run with its inputs filled straight into the rows
   (port_program_run_part): no check wants each vertex's own registers */
int port_program_rows_ready(void)
{
	return port_program_mode() == 1;
}

int port_program_run_part(enum port_program_part part, port_program_fill *fill, void const *what,
	struct port_vertex_out *const outs[], int n)
{
	return port_program_block(part, NULL, fill, what, outs, n);
}

/* n vertices (1 to 4) at once; the caller supplies inputs and output
   places for all four lanes (a block of one group) */
int port_program_run_four(float const (*const inputs[4])[4], struct port_vertex_out *const outs[4], int n)
{
	return port_program_run_block(inputs, outs, n);
}

/* the vertices a stream draw gathers for one block:
   PORT_PROGRAM_BLOCK; HALO2_PORT_VERTEX_BLOCK=n, n of them (rounded down
   to a multiple of four, within 4 and PORT_PROGRAM_BLOCK); 0, four (one
   group) */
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

/* ---- the counts ---- */

void port_program_counts(unsigned long *runs, unsigned long *faults)
{
	*runs = port_program_runs;
	*faults = port_program_faults;
}

/* the blocks run (a block of one group counts as one) */
unsigned long port_program_block_count(void)
{
	return port_program_block_runs;
}

void port_program_four_counts(unsigned long *runs, unsigned long *lanes)
{
	*runs = port_program_four_runs;
	*lanes = port_program_four_lanes;
}

void port_program_check_counts(unsigned long *checked, unsigned long *different)
{
	*checked = port_program_checked;
	*different = port_program_different;
}
