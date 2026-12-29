/* port/graphics/graphics_draw.c handles immediate drawing. The game
   begins a primitive, writes vertex registers and ends the primitive.
   The loaded vertex program processes completed vertices one at a time
   or in blocks (graphics_program.c). For a normal draw, the target layer
   receives the primitive type and processed vertices and assembles the
   triangles (graphics_target_draw.c). The game reads no result from
   these calls. */

#define _GNU_SOURCE
#include <stdlib.h>
#include <string.h>

#include "graphics_draw_internal.h"
#include "graphics_target.h"
#include "graphics_frames.h"
#include "graphics_visibility.h"
#include "graphics_time.h"

/* the vertices of the primitive being given, after the vertex stage */
struct port_vertex_out *port_draw_vertices;
unsigned port_draw_room;
static unsigned port_draw_count;
/* A skipped draw must still run a vertex program that writes constants for later draws. */
static enum
{
	PORT_DRAW_NORMAL,
	PORT_DRAW_VERTICES_ONLY,
	PORT_DRAW_SKIP
} port_draw_mode;
/* the most one primitive keeps (more is a game that never ends one) */
#define PORT_DRAW_MOST (1u << 20)

/* room for count vertices, kept from draw to draw; 0 where there is none
   (the vertices kept so far stay as they are) */
int port_draw_room_for(unsigned count)
{
	if (count <= port_draw_room)
		return 1;
	if (count <= PORT_DRAW_MOST)
	{
		/* twice as many each time, for a primitive given a vertex at a
		   time */
		unsigned room = port_draw_room == 0 ? 256 : port_draw_room > PORT_DRAW_MOST / 2 ? PORT_DRAW_MOST :
			2 * port_draw_room;
		struct port_vertex_out *more;
		if (room < count)
			room = count;
		more = realloc(port_draw_vertices, (size_t)room * sizeof(*more));
		if (more)
		{
			port_draw_vertices = more;
			port_draw_room = room;
			return 1;
		}
	}
	port_graphics_note("graphics: more vertices in one primitive than the device has room for: those past it are not drawn");
	return 0;
}

/* the vertices a primitive is given one at a time, run in blocks: each
   one's registers are kept as it ends, and the program runs them a block
   at a time (port_program_run_block, as a stream draw's) when the block is
   full, when the primitive ends, and before anything the program reads may
   change (its constants, the program itself). The results are the ones a
   vertex by itself gives, bit for bit; a program that writes constants or
   has an operation the blocks do not know runs each vertex as it ends.
   HALO2_PORT_VERTEX_HELD=0 runs each vertex as it ends. Unset or any other
   value allows blocks if HALO2_PORT_VERTEX_FOUR permits them and
   HALO2_PORT_VERTEX_PLAN selects the decoded program without checks. */
static float port_draw_held[PORT_PROGRAM_BLOCK][PORT_VERTEX_REGISTERS][4];
static unsigned port_draw_held_count;          /* the last of the primitive's vertices, not run yet */
static int port_draw_held_mode = -1;

void port_draw_held_run(void)
{
	float const (*inputs[PORT_PROGRAM_BLOCK])[4];
	struct port_vertex_out *outs[PORT_PROGRAM_BLOCK];
	static struct port_vertex_out spare;
	unsigned const n = port_draw_held_count, lanes = (n + 3) & ~3u;
	unsigned l;
	if (!n)
		return;
	port_draw_held_count = 0;
	port_time_enter(PORT_TIME_VERTEX);
	/* Immediate vertices occupy the last n consecutive slots. Stream draws can scatter
	   results by index. Pad the last group of four with copies of lane 0 and discard their output. */
	for (l = 0; l < lanes; l++)
	{
		inputs[l] = (float const (*)[4])port_draw_held[l < n ? l : 0];
		outs[l] = l < n ? &port_draw_vertices[port_draw_count - n + l] : &spare;
	}
	port_program_run_block(inputs, outs, (int)n);
	port_time_leave();
}

static int port_draw_held_on(void)
{
	if (port_draw_held_mode < 0)
	{
		char const *v = getenv("HALO2_PORT_VERTEX_HELD");
		port_draw_held_mode = !(v && !strcmp(v, "0"));
	}
	return port_draw_held_mode && port_program_rows_ready() && port_program_four_ready();
}

void port_draw_begin(D3DPRIMITIVETYPE primitive)
{
	port_draw_held_count = 0;
	port_draw_count = 0;
	port_graphics.in_begin = 1;
	port_graphics.primitive = primitive;
	port_graphics.primitives_begun++;
	port_visibility_mark_water();
	if (port_frames_fewer && port_target_passed(0))
		port_draw_mode = port_program_writes_constants() ? PORT_DRAW_VERTICES_ONLY : PORT_DRAW_SKIP;
	else
		port_draw_mode = PORT_DRAW_NORMAL;
}

void port_draw_end(void)
{
	port_draw_held_run();
	if (port_graphics.in_begin && port_draw_mode == PORT_DRAW_NORMAL)
		port_target_draw(port_graphics.primitive, port_draw_vertices, port_draw_count, port_draw_room, NULL,
			port_draw_count);
	port_draw_count = 0;
	port_graphics.in_begin = 0;
}

/* D3DDevice_Begin starts a primitive. Its matching D3DDevice_End finishes
   the pending vertices and submits a normal draw to the target layer.
   Ten game files call Begin and nine call End. Examples include
   immediate_primitive_begin's lines and the menus' quads.

   The game can mix push buffer commands with vertex data calls between
   Begin and End. Each vertex data call and End must process earlier
   commands first. For example, immediate_draw_line_strip outlines a
   rectangle by starting a line strip, writing four color bytes to
   register 9 through the push buffer and supplying the corners through
   vertex data calls. */

PORT_GFX_CALL(D3DDevice_Begin);
void WINAPI port_D3DDevice_Begin(D3DPRIMITIVETYPE primitive)
{
	port_push_run();
	port_draw_begin(primitive);
}

PORT_GFX_CALL(D3DDevice_End);
void WINAPI port_D3DDevice_End(void)
{
	port_push_catch_up();
	port_draw_end();
}

/* a vertex ends between begin and end: it goes through the vertex program
   with the registers as they are, at once or kept with those after it until a
   block of them is there */
void port_vertex_end(void)
{
	if (!port_graphics.in_begin || port_draw_mode == PORT_DRAW_SKIP)
		return;
	if (!port_program_ready())
	{
		port_graphics_note("graphics: a vertex was given with no vertex program loaded: not drawn");
		return;
	}
	if (!port_draw_room_for(port_draw_count + 1))
		return;
	if (port_draw_held_count || port_draw_held_on())
	{
		memcpy(port_draw_held[port_draw_held_count++], port_graphics.vertex_registers, sizeof(port_draw_held[0]));
		port_draw_count++;
		if (port_draw_held_count == PORT_PROGRAM_BLOCK)
			port_draw_held_run();
		return;
	}
	/* the vertex stage's time */
	port_time_enter(PORT_TIME_VERTEX);
	if (port_program_run((float const (*)[4])port_graphics.vertex_registers, &port_draw_vertices[port_draw_count]))
		port_draw_count++;
	port_time_leave();
}

/* Writes a vertex data register and ends the vertex when given the position or the vertex itself.
   Both write the position register. screen_grid_draw passes -1 for attribute 0. */
static void port_vertex_data(int index, float a, float b, float c, float d)
{
	int slot = index < 0 ? 0 : index;
	port_push_catch_up();
	if (slot < PORT_VERTEX_REGISTERS)
	{
		port_graphics.vertex_registers[slot][0] = a;
		port_graphics.vertex_registers[slot][1] = b;
		port_graphics.vertex_registers[slot][2] = c;
		port_graphics.vertex_registers[slot][3] = d;
	}
	if (index == D3DVSDE_POSITION || index == D3DVSDE_VERTEX)
	{
		port_graphics.vertices++;
		port_vertex_end();
	}
}

/* D3DDevice_SetVertexData2f/2s/4f/4ub/Color(index, ...) sets two or four values in a register.
   The game mixes these calls with push words between Begin and End. It also sets registers
   before stream draws outside Begin and End. The two-value forms fill the
   other two with 0 and 1. The colour and byte forms give each byte as a fraction of 255:
   interface_quad_draw_corners gives its colour in register 9 as a colour word, and the
   game's built-in program (g_vertex_shader_builtin_code) moves register 9 straight to the
   colour output, whose parts run from 0 to 1. */
PORT_GFX_CALL(D3DDevice_SetVertexData2f);
void WINAPI port_D3DDevice_SetVertexData2f(int index, float a, float b)
{
	port_vertex_data(index, a, b, 0.0f, 1.0f);
}

PORT_GFX_CALL(D3DDevice_SetVertexData2s);
void WINAPI port_D3DDevice_SetVertexData2s(int index, short a, short b)
{
	port_vertex_data(index, (float)a, (float)b, 0.0f, 1.0f);
}

PORT_GFX_CALL(D3DDevice_SetVertexData4f);
void WINAPI port_D3DDevice_SetVertexData4f(int index, float a, float b, float c, float d)
{
	port_vertex_data(index, a, b, c, d);
}

/* Sets a register from four bytes, each as a fraction of 255. It divides here, under the draw's
   current rounding mode. The texel table (port_over_255 in graphics_texel_reads.c) holds the same
   fractions, but under the rounding mode at startup. */
static inline __attribute__((always_inline)) void port_vertex_bytes(int index, BYTE a, BYTE b, BYTE c, BYTE d)
{
	port_vertex_data(index, (float)a / 255.0f, (float)b / 255.0f, (float)c / 255.0f, (float)d / 255.0f);
}

PORT_GFX_CALL(D3DDevice_SetVertexData4ub);
void WINAPI port_D3DDevice_SetVertexData4ub(int index, BYTE a, BYTE b, BYTE c, BYTE d)
{
	port_vertex_bytes(index, a, b, c, d);
}

/* a colour word: red, green, blue and alpha (the word has alpha in its
   top byte, then red, green and blue: graphics_target.c) */
PORT_GFX_CALL(D3DDevice_SetVertexDataColor);
void WINAPI port_D3DDevice_SetVertexDataColor(int index, D3DCOLOR color)
{
	port_vertex_bytes(index, (BYTE)(color >> 16), (BYTE)(color >> 8), (BYTE)color, (BYTE)(color >> 24));
}
