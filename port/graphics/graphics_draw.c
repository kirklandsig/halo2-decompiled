/* port/graphics/graphics_draw.c: the immediate drawing calls: begin, the vertex data registers, end.
   Each vertex goes through the loaded vertex program once it ends, or a block of them together
   (graphics_program.c), and at the end the vertices go to the target layer as triangles
   (graphics_target_draw.c). Each call says above it what its callers rely on: none reads a result. */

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
/* the primitive begun is one of a frame left out
   (graphics_frames.c) and is not drawn: 2 its vertices are not run
   either, 1 they are, as the program writes constants a later draw may
   read */
static int port_draw_passed;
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
		unsigned room = port_draw_room < 128 ? 256 : port_draw_room > PORT_DRAW_MOST / 2 ? PORT_DRAW_MOST :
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
   HALO2_PORT_VERTEX_HELD: unset or 1, so; 0, each vertex as it ends */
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
	/* (the lanes past n up to the next four repeat lane 0) */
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
	port_visibility_drawing();
	port_draw_passed = port_frames_fewer && port_target_passed(0) ? 1 + !port_program_writes_constants() : 0;
}

void port_draw_end(void)
{
	port_draw_held_run();
	if (port_graphics.in_begin && !port_draw_passed)
		port_target_draw_named(port_graphics.primitive, port_draw_vertices, port_draw_count, port_draw_room, NULL,
			port_draw_count);
	port_draw_count = 0;
	port_graphics.in_begin = 0;
}

/* D3DDevice_Begin(primitive) and D3DDevice_End(): ten and nine game files wrap
   vertex data calls in them (immediate_primitive_begin's lines, the menus' quads);
   begin and end pair up.

   The game may write words of its own between the two, which the graphics unit
   takes in their place: immediate_draw_line_strip, the outline of a rectangle,
   begins a strip of lines, writes its colour into the push buffer (register 9 as
   four bytes) and gives the corners by vertex data calls. So a vertex data call and
   the end read what the buffer holds first. */

PORT_GFX_EXPORT(D3DDevice_Begin, "_D3DDevice_Begin@4");
void WINAPI port_D3DDevice_Begin(D3DPRIMITIVETYPE primitive)
{
	port_push_run();
	port_draw_begin(primitive);
}

PORT_GFX_EXPORT(D3DDevice_End, "_D3DDevice_End@0");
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
	if (!port_graphics.in_begin || port_draw_passed == 2)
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

/* a vertex data register: the position is register 0 and -1 is the
   vertex itself (screen_grid_draw tests for -1); writing the position or
   the vertex ends a vertex */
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

/* D3DDevice_SetVertexData2f/2s/4f/4ub/Color(index, ...): between begin and end (and the
   game's own push words), a register's two or four values. The two-value forms fill the
   other two with 0 and 1. The colour and byte forms give each byte as a fraction of 255:
   interface_quad_draw_corners gives its colour in register 9 as a colour word, and the
   game's built-in program (g_vertex_shader_builtin_code) moves register 9 straight to the
   colour output, whose parts run from 0 to 1. */
PORT_GFX_EXPORT(D3DDevice_SetVertexData2f, "_D3DDevice_SetVertexData2f@12");
void WINAPI port_D3DDevice_SetVertexData2f(int index, float a, float b)
{
	port_vertex_data(index, a, b, 0.0f, 1.0f);
}

PORT_GFX_EXPORT(D3DDevice_SetVertexData2s, "_D3DDevice_SetVertexData2s@12");
void WINAPI port_D3DDevice_SetVertexData2s(int index, short a, short b)
{
	port_vertex_data(index, (float)a, (float)b, 0.0f, 1.0f);
}

PORT_GFX_EXPORT(D3DDevice_SetVertexData4f, "_D3DDevice_SetVertexData4f@20");
void WINAPI port_D3DDevice_SetVertexData4f(int index, float a, float b, float c, float d)
{
	port_vertex_data(index, a, b, c, d);
}

PORT_GFX_EXPORT(D3DDevice_SetVertexData4ub, "_D3DDevice_SetVertexData4ub@20");
void WINAPI port_D3DDevice_SetVertexData4ub(int index, BYTE a, BYTE b, BYTE c, BYTE d)
{
	port_vertex_data(index, (float)a / 255.0f, (float)b / 255.0f, (float)c / 255.0f, (float)d / 255.0f);
}

/* a colour word: red, green, blue and alpha (the word has alpha in its
   top byte, then red, green and blue: graphics_target.c) */
PORT_GFX_EXPORT(D3DDevice_SetVertexDataColor, "_D3DDevice_SetVertexDataColor@8");
void WINAPI port_D3DDevice_SetVertexDataColor(int index, D3DCOLOR color)
{
	port_vertex_data(index, (float)((color >> 16) & 0xff) / 255.0f, (float)((color >> 8) & 0xff) / 255.0f,
		(float)(color & 0xff) / 255.0f, (float)(color >> 24) / 255.0f);
}
