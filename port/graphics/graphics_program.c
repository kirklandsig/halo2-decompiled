/* port/graphics/graphics_program.c: the vertex stage, on the host's
   processor: the graphics unit's vertex programs, which the game loads
   itself (D3DDevice_LoadVertexShaderProgram: function_1c590 loads its
   built-in program, g_43f2b0, or a shader tag's), run one vertex at a time
   with the vertex registers as inputs and the constants the game sets
   (D3DDevice_SetVertexShaderConstant and its forms). The result of each
   vertex is its place in the window and its colour, which the device's
   drawing (graphics_draw.c) hands to the rasteriser of the backend that
   is on. A later step translates the programs for the host device
   instead; this file stays as the reference it is checked against.

   What the game's code shows:
   - A program is a word followed by instructions of four words each:
     function_1c2e0 gives the count as the program's bytes over 16
     (g_4670ec: 0x154 bytes, a header word and 21 instructions), and the
     header word holds that count in its bits 16 to 23 (g_43f2b0 starts
     with 0x00152078).
   - The constants are 192 four-float registers, the game's addresses -96
     to 95 (function_12fa0 writes twelve at -96; function_35b90 five at
     81). function_12fa0's registers -86 and -85 are the window's scale
     and offset (half the width and minus half the height, 16777215 for
     the depth; the centre plus 0.5): g_43f2b0's last instructions
     multiply the position by -86, by the reciprocal of its w, and add
     -85, so a program's position output is already in the window, its
     depth in 24-bit steps.
   - Immediate drawing writes input registers: 0 the position, 3 a
     texture coordinate, 9 a colour (function_363a0), and the colour is
     read back by the program as one input (g_43f2b0 moves input 9 to the
     first colour output).

   The instructions' fields follow the public, open-source descriptions of
   the graphics unit's vertex programs, said here in the port's own words
   (and they decode g_43f2b0 into a program that does exactly what
   function_35b90's and function_12fa0's constants are made for): in the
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
   the scalar one goes to temporary 1. */

#define _GNU_SOURCE
#include <math.h>
#include <string.h>

#include "graphics.h"

/* the program memory: 136 instructions (the public descriptions' size;
   the game's programs are loaded at address 0, function_1c590) */
#define PORT_PROGRAM_SLOTS 136
static DWORD port_program_memory[PORT_PROGRAM_SLOTS][4];
static DWORD port_program_loaded;     /* instructions loaded so far (the highest end) */
static DWORD port_program_start;      /* where the selected program starts */
static unsigned long port_program_runs, port_program_faults;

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
		memcpy(port_program_memory[address + i], program + 1 + 4 * i, 4 * sizeof(DWORD));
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

void port_program_counts(unsigned long *runs, unsigned long *faults)
{
	*runs = port_program_runs;
	*faults = port_program_faults;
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

int port_program_run(float const inputs[PORT_VERTEX_REGISTERS][4], struct port_vertex_out *out)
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
	port_program_runs++;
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
			constant_index += (long)floorf(address);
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
		case 2: for (i = 0; i < 4; i++) vector[i] = a[i] * b[i]; break;
		case 3: for (i = 0; i < 4; i++) vector[i] = a[i] + c[i]; break;
		case 4: for (i = 0; i < 4; i++) vector[i] = a[i] * b[i] + c[i]; break;
		case 5: vector[0] = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
			vector[1] = vector[2] = vector[3] = vector[0]; break;
		case 6: vector[0] = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + b[3];
			vector[1] = vector[2] = vector[3] = vector[0]; break;
		case 7: vector[0] = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
			vector[1] = vector[2] = vector[3] = vector[0]; break;
		case 8: vector[0] = 1.0f; vector[1] = a[1] * b[1]; vector[2] = a[2]; vector[3] = b[3]; break;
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
			scalar[0] = exp2f(floorf(s));
			scalar[1] = s - floorf(s);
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
				float e = floorf(log2f(fabsf(s)));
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
		/* a write to temporary 12 is a write to the position */
		if ((vector_op && vector_op != 13 && vector_mask && result_temporary == 12) ||
			(scalar_op && scalar_mask && !(vector_op && vector_mask) && result_temporary == 12))
			memcpy(outputs[0], temporaries[12], sizeof(outputs[0]));
		if (word[3] & 1)
			break;
		pc++;
	}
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
	   pixel as it is: a factor of 1 (the port's choice), counted */
	out->fog = fog_written ? outputs[5][0] : 1.0f;
	/* a point's size: output 6's first part (the point size output, in
	   the public descriptions' order; the weather's points pass their
	   size to the program in the position's fourth part,
	   unknown_02b400.cpp), in pixels; a program that writes none draws a
	   point one pixel square (the port's choice: the game names no point
	   size state) */
	out->point_size = size_written ? outputs[6][0] : 1.0f;
	if (!fog_written)
		port_pixel_counts.fog_unwritten++;
	return 1;
}
