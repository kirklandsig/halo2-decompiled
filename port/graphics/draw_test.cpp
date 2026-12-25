/* port/graphics/draw_test.cpp: tests of the first geometry: immediate
   primitives (D3DDevice_Begin, the vertex data registers, D3DDevice_End)
   drawn through the game's own built-in vertex program (g_vertex_shader_builtin_code's words,
   which test.py copies out of the game's source into a header beside the
   test's objects) with the window registers render_view_set_constants gives it.
   port/graphics/test.py runs it as it runs frame_test.cpp: on the headless
   device (the software rasteriser into the back buffer's memory), with the
   Vulkan drawing backend on (its pipeline, the port's own SPIR-V, on an
   image), and with the backend's check (both, compared at every presented
   frame).

   The test keeps its own copy of what the frames must hold where the
   rules decide every pixel: rectangles whose corners are whole pixels of
   the game's window (the edges then pass through pixel centres, so the
   rule for a centre on an edge decides: left and top edges in, right and
   bottom out), each kind of primitive, the colour write mask, the
   viewport, the game's lock. Frame 4 is such a frame; test.py compares
   the frame file with the copy. Frame 5 holds triangles with corners
   anywhere and colours weighed between corners: no copy there; the test
   prints "drawn 5 <checksum>" of what the backend holds, test.py compares
   that line across the runs, and the run with the check compares the
   Vulkan pipeline's frame with the software rasteriser's pixel by pixel
   (the headless device is the reference: the same pixels, blended colours
   at most one step apart in a few). Frame 6 draws with the push words the
   game writes itself, in the forms push_buffer_draw_vertices, effect_sprite_draw_quad and
   immediate_primitive_end write them. Frame 7 draws from vertex streams the way
   the game sets them (vertex_stream_add's buffer word, stride and offset,
   vertex_shader_apply's call) with D3DDevice_DrawVertices and
   D3DDevice_DrawIndexedVertices, and a quad through a program of the
   test's own whose position needs a paired scalar result in temporary
   1, as the game's programs end. */

#include "test_drawing.h"
#include "game_program.h"   /* g_vertex_shader_builtin_code's words as game_program (test.py) */

static void *g_device;
static D3DSurface *g_back;
static D3DSurface *g_depth;
static DWORD g_width = 640, g_height = 480;
static DWORD *g_expected;
/* the copy of the front buffer (the device flips as the console does, so after
   a Swap the back buffer is the other memory and the frame presented is the
   front buffer's; the two copies change places at every Swap) */
static DWORD *g_shown;
static unsigned char *g_read;
static int g_frames;
static bool g_drawing;    /* the drawing backend is on, */
static bool g_checking;   /* and with its check, so the memory is kept alongside */

/* ---- the test's own copy ---- */

static void expect_rectangle(long x0, long y0, long x1, long y1, DWORD mask, DWORD color)
{
	for (long row = y0 < 0 ? 0 : y0; row < y1 && row < (long)g_height; row++)
		for (long column = x0 < 0 ? 0 : x0; column < x1 && column < (long)g_width; column++)
		{
			DWORD *pixel = &g_expected[row * g_width + column];
			*pixel = (*pixel & ~mask) | (color & mask);
		}
}

/* ---- what the game does ---- */

/* render_target_clear's clear of the viewport, all four channels */
static void clear_viewport(DWORD x, DWORD y, DWORD width, DWORD height, DWORD color)
{
	set_viewport(x, y, width, height);
	D3DDevice_Clear(0, NULL, 0xf0, color, 1.0f, 0);
	expect_rectangle(x, y, x + width, y + height, 0xffffffffu, color);
}

/* vertex_shader_load and vertex_shader_apply: the built-in program loaded at 0 and
   selected */
static void use_game_program(void)
{
	D3DDevice_LoadVertexShaderProgram(game_program, 0);
	D3DDevice_SelectVertexShaderDirect(NULL, 0);
}

/* render_view_set_constants's registers -86 and -85 for a window of that size at its
   corner, the scale 1 (half the width, minus half the height, the 24-bit
   depth; the centre plus a half), and interface_quad_set_material's five at 81 (the
   transform, here the identity, and register 85, the first texture
   coordinates' scale) */
static void set_window_registers(DWORD width, DWORD height)
{
	float constants[48];
	for (int i = 0; i < 48; i++)
		constants[i] = 0.0f;
	constants[40] = (float)width * 0.5f;
	constants[41] = (float)height * -0.5f;
	constants[42] = 16777215.0f;
	constants[44] = (float)width * 0.5f + 0.5f;
	constants[45] = (float)height * 0.5f + 0.5f;
	D3DDevice_SetVertexShaderConstant(-96, constants, 12);
	float rows[20];
	for (int i = 0; i < 20; i++)
		rows[i] = (i % 5 == 0 && i < 16) ? 1.0f : 0.0f;
	D3DDevice_SetVertexShaderConstant(81, rows, 5);
}

/* a vertex at a place in the game's window (pixels, a pixel's centre at
   its whole coordinates), as the program's input: the projected place
   from -1 to 1 */
static void vertex(float x, float y, DWORD color, bool whole_vertex = true)
{
	D3DDevice_SetVertexDataColor(9, color);
	D3DDevice_SetVertexData4f(whole_vertex ? D3DVSDE_VERTEX : D3DVSDE_POSITION, (x - 320.0f) / 320.0f,
		(240.0f - y) / 240.0f, 0.5f, 1.0f);
}

/* a rectangle as a list of quads, corner after corner (light_transfer_set_section_offsets's
   quads) */
static void quad(float x0, float y0, float x1, float y1, DWORD color)
{
	D3DDevice_Begin(D3DPT_QUADLIST);
	vertex(x0, y0, color);
	vertex(x1, y0, color);
	vertex(x1, y1, color);
	vertex(x0, y1, color);
	D3DDevice_End();
}

static void present(void)
{
	D3DDevice_Swap(0);
	g_frames++;
	printf("frame %d %lu %lu %08lx\n", g_frames, (unsigned long)g_width, (unsigned long)g_height,
		(unsigned long)checksum((unsigned char const *)g_expected, g_width * g_height * 4));
	DWORD *shown = g_shown;
	g_shown = g_expected;
	g_expected = shown;
}

/* ---- the comparisons ---- */

static bool backend_holds_expected(void)
{
	unsigned bytes = g_width * g_height * 4;
	if (port_backend_read_back_buffer(g_read, bytes) != bytes)
		return false;
	for (DWORD i = 0; i < g_width * g_height; i++)
		if (((DWORD const *)g_read)[i] != g_expected[i])
		{
			printf("at %lu, %lu: %08lx, not %08lx\n", (unsigned long)(i % g_width), (unsigned long)(i / g_width),
				(unsigned long)((DWORD const *)g_read)[i], (unsigned long)g_expected[i]);
			return false;
		}
	return true;
}

/* lines anywhere, of widths from an eighth of a pixel to 8, each in a
   place of its own 80 pixels square, against the rule of graphics_triangles.c's
   port_line_triangles worked out here in whole numbers: the ends' places in
   sixteenths of a pixel; a centre is the line's when it is between the two
   lines square to it through its ends and no further from its middle than
   half the width times (long + short / 2) / length. A centre nearer than a
   64th of a pixel to a side is left as it was drawn: the rasteriser puts a
   corner on a 256th */
static void lines_by_rule(void)
{
	static struct { long x[2], y[2], eighths; } lines[48];
	unsigned long wrong = 0, wanted = 0, near_side = 0;
	DWORD seed = 0x1b873593u, lines_width, cull_mode;
	clear_viewport(0, 0, 640, 480, 0xff000000);
	D3DDevice_GetRenderState(D3DRS_LINEWIDTH, &lines_width);
	D3DDevice_GetRenderState(D3DRS_CULLMODE, &cull_mode);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0x901);
	for (int i = 0; i < 48; i++)
	{
		long part[5];
		for (int k = 0; k < 5; k++)
		{
			seed = seed * 1664525u + 1013904223u;
			part[k] = (long)(seed >> 8);
		}
		lines[i].x[0] = (i % 8 * 80 + 8) * 16 + part[0] % 1024;
		lines[i].y[0] = (i / 8 * 80 + 8) * 16 + part[1] % 1024;
		lines[i].x[1] = (i % 8 * 80 + 8) * 16 + part[2] % 1024;
		lines[i].y[1] = (i / 8 * 80 + 8) * 16 + part[3] % 1024;
		lines[i].eighths = i < 16 ? 8 : 1 + part[4] % 64;
		float width = (float)lines[i].eighths / 8.0f;
		D3DDevice_SetRenderState(D3DRS_LINEWIDTH, *(DWORD *)&width);
		D3DDevice_Begin(D3DPT_LINELIST);
		/* (half a sixteenth past the place, which the cut takes off; the
		   program adds half a pixel) */
		for (int k = 0; k < 2; k++)
			vertex((float)lines[i].x[k] / 16.0f - 0.46875f, (float)lines[i].y[k] / 16.0f - 0.46875f, 0xff80ff40);
		D3DDevice_End();
	}
	D3DDevice_SetRenderState(D3DRS_LINEWIDTH, lines_width);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, cull_mode);
	bool read = port_backend_read_back_buffer(g_read, 640 * 480 * 4) == 640 * 480 * 4;
	for (int i = 0; i < 48; i++)
	{
		double dx = (double)(lines[i].x[1] - lines[i].x[0]), dy = (double)(lines[i].y[1] - lines[i].y[0]);
		double across = dx < 0 ? -dx : dx, down = dy < 0 ? -dy : dy, square = dx * dx + dy * dy, length = __builtin_sqrt(square);
		double side = (double)lines[i].eighths * (across > down ? across + down / 2 : down + across / 2);
		for (long y = i / 8 * 80; y < i / 8 * 80 + 80; y++)
			for (long x = i % 8 * 80; x < i % 8 * 80 + 80; x++)
			{
				double u = (double)(x * 16 + 8 - lines[i].x[0]), v = (double)(y * 16 + 8 - lines[i].y[0]);
				double off = dx * v - dy * u, along = dx * u + dy * v;
				DWORD drawn = ((DWORD const *)g_read)[y * 640 + x], *expected = &g_expected[y * 640 + x];
				off = off < 0 ? -off : off;
				bool in = off < side && along > 0 && along < square;
				/* off, side and along are a distance in sixteenths times the length */
				bool on_side = off < side + length / 4 && along > -length / 4 && along < square + length / 4 &&
					(off > side - length / 4 || along < length / 4 || along > square - length / 4);
				near_side += on_side;
				wanted += in;
				if (in)
					*expected = 0xff80ff40;
				if (on_side)
					*expected = drawn;
				else if (drawn != *expected)
				{
					if (!wrong)
						printf("at line %d, %ld, %ld: %08lx, not %08lx\n", i, x, y, (unsigned long)drawn,
							(unsigned long)*expected);
					wrong++;
				}
			}
	}
	printf("lines by rule: %lu pixels, %lu on a side, %lu wrong\n", wanted, near_side, wrong);
	TEST_CHECK("draw", "48 lines anywhere, an eighth of a pixel to 8 wide, have the pixels of the console's rule",
		read && !wrong && wanted > 4000 && near_side < wanted / 10);
}

static bool memory_holds_expected(void)
{
	D3DLOCKED_RECT locked;
	bool same = true;
	D3DSurface_LockRect(g_back, &locked, NULL, 0);
	for (DWORD y = 0; y < g_height && same; y++)
		same = memcmp((BYTE *)locked.pBits + y * locked.Pitch, g_expected + y * g_width, g_width * 4) == 0;
	D3DSurface_UnlockRect(g_back);
	return same;
}

/* the front buffer's memory through a lock (the backend's image comes to
   it first) against the copy of the frame last presented */
static bool shown_holds_expected(void)
{
	D3DSurface *front = NULL;
	D3DLOCKED_RECT locked;
	bool same = true;
	D3DDevice_GetBackBuffer(-1, D3DBACKBUFFER_TYPE_MONO, &front);
	if (!front)
		return false;
	D3DSurface_LockRect(front, &locked, NULL, 0);
	for (DWORD y = 0; y < g_height && same; y++)
		same = memcmp((BYTE *)locked.pBits + y * locked.Pitch, g_shown + y * g_width, g_width * 4) == 0;
	D3DSurface_UnlockRect(front);
	D3DResource_Release(front);
	return same;
}

struct draw_counts
{
	unsigned long software, backend, undrawn, triangles, pixels, runs, faults, near, read, passed;
};

static draw_counts read_draw_counts(void)
{
	draw_counts c;
	port_backend_draw_counts((unsigned long *)&c);
	return c;
}

/* so many primitives drawn since, by the backend or in the memory, and none counted as not drawn */
static bool draws_made(draw_counts const &before, unsigned long draws)
{
	draw_counts const after = read_draw_counts();
	return after.undrawn == before.undrawn &&
		(g_drawing ? after.backend == before.backend + draws : after.software == before.software + draws);
}

/* vertex_shader_build_inputs's attribute table: 16 entries of 16 bytes (stream, offset, format, two flags) */
static struct attribute { long stream, offset, format; unsigned char flags[2]; short unused; } g_attributes[16];

/* every register of format 2 (no parts) but register 0, four floats (0x42), and register 9, a colour word (0x40) after
   them: vertex_element_get_device_type's codes */
static void attributes_place_and_colour(void)
{
	memset(g_attributes, 0, sizeof(g_attributes));
	for (int i = 0; i < 16; i++)
		g_attributes[i].format = 2;
	g_attributes[0].format = 0x42;
	g_attributes[9].format = 0x40;
	g_attributes[9].offset = 16;
}

/* the device's push pointer, with room before the limit, as the game's own writers take it */
static DWORD *push_space(void)
{
	DWORD **device = (DWORD **)D3D__pDevice;
	return device[0] >= device[1] ? D3DDevice_MakeSpace() : device[0];
}

static void push_end(DWORD *push)
{
	*(DWORD **)D3D__pDevice = push;
}

/* a method and its one word at the push pointer */
static void push_word(DWORD method, DWORD word)
{
	DWORD *push = push_space();
	push[0] = method;
	push[1] = word;
	push_end(push + 2);
}

/* a corner's place as inline floats */
static DWORD *push_place(DWORD *push, float const corner[2])
{
	float place[4] = { (corner[0] - 320.0f) / 320.0f, (240.0f - corner[1]) / 240.0f, 0.5f, 1.0f };
	for (int k = 0; k < 4; k++)
		*push++ = *(DWORD *)&place[k];
	return push;
}

static DWORD g_seed = 20261212;

static DWORD next_random(DWORD below)
{
	g_seed = g_seed * 1664525u + 1013904223u;
	return (g_seed >> 8) % below;
}

/* before any program: nothing to run the vertices through */
static void no_program_yet(void)
{
	draw_counts before = read_draw_counts();
	quad(10, 10, 50, 50, 0xffffffff);
	draw_counts after = read_draw_counts();
	TEST_CHECK("draw", "a primitive given before any vertex program is loaded draws nothing and is counted",
		after.undrawn == before.undrawn + 1 && after.runs == before.runs && backend_holds_expected());
}

/* one quad, and two that share an edge with it */
static void quads_on_whole_pixels(void)
{
	draw_counts before = read_draw_counts();
	quad(100, 50, 200, 150, 0xff336699);
	expect_rectangle(100, 50, 200, 150, 0xffffffffu, 0xff336699);
	draw_counts after = read_draw_counts();
	TEST_CHECK("draw", "the game's program puts a quad's corners in the window: a quad on whole pixels fills them, "
		"its left and top edges in, its right and bottom out", backend_holds_expected());
	TEST_CHECK("draw", "four vertices through the vertex stage, two triangles, drawn where the backend keeps its pixels",
		after.runs == before.runs + 4 && after.faults == 0 && after.triangles == before.triangles + 2 &&
		after.backend == before.backend + (g_drawing ? 1 : 0) &&
		after.software == before.software + (!g_drawing || g_checking ? 1 : 0));
	/* a neighbour sharing the right edge, and one sharing the bottom
	   edge: no pixel drawn twice, none left out */
	quad(200, 50, 260, 150, 0xffaa0000);
	quad(100, 150, 260, 170, 0xff00aa00);
	expect_rectangle(200, 50, 260, 150, 0xffffffffu, 0xffaa0000);
	expect_rectangle(100, 150, 260, 170, 0xffffffffu, 0xff00aa00);
	TEST_CHECK("draw", "quads sharing an edge meet exactly", backend_holds_expected());
}

/* a list of triangles, a strip and a fan, each a rectangle */
static void triangle_kinds(void)
{
	D3DDevice_Begin(D3DPT_TRIANGLELIST);
	vertex(300, 50, 0xff102030);
	vertex(340, 50, 0xff102030);
	vertex(340, 90, 0xff102030);
	vertex(300, 50, 0xff102030);
	vertex(340, 90, 0xff102030);
	vertex(300, 90, 0xff102030);
	D3DDevice_End();
	expect_rectangle(300, 50, 340, 90, 0xffffffffu, 0xff102030);
	D3DDevice_Begin(D3DPT_TRIANGLESTRIP);
	vertex(350, 50, 0xff405060);
	vertex(390, 50, 0xff405060);
	vertex(350, 90, 0xff405060);
	vertex(390, 90, 0xff405060);
	vertex(350, 130, 0xff405060);
	vertex(390, 130, 0xff405060);
	D3DDevice_End();
	expect_rectangle(350, 50, 390, 130, 0xffffffffu, 0xff405060);
	D3DDevice_Begin(D3DPT_TRIANGLEFAN);
	vertex(420, 90, 0xff708090);
	vertex(400, 50, 0xff708090);
	vertex(440, 50, 0xff708090);
	vertex(440, 130, 0xff708090);
	vertex(400, 130, 0xff708090);
	vertex(400, 50, 0xff708090);
	D3DDevice_End();
	expect_rectangle(400, 50, 440, 130, 0xffffffffu, 0xff708090);
	TEST_CHECK("draw", "a triangle list, a strip and a fan fill their rectangles exactly", backend_holds_expected());
}

/* a strip of quads: one quad of four corners, then two quads of six, the corners two by two as weather_layer_draw
   gives them; a corner too few for a third quad draws nothing more */
static void strips_of_quads(void)
{
	{
		draw_counts before = read_draw_counts();
		D3DDevice_Begin((D3DPRIMITIVETYPE)9);
		vertex(520, 50, 0xff203040);
		vertex(560, 50, 0xff203040);
		vertex(520, 90, 0xff203040);
		vertex(560, 90, 0xff203040);
		D3DDevice_End();
		expect_rectangle(520, 50, 560, 90, 0xffffffffu, 0xff203040);
		D3DDevice_Begin((D3DPRIMITIVETYPE)9);
		vertex(570, 50, 0xff304050);
		vertex(610, 50, 0xff304050);
		vertex(570, 70, 0xff304050);
		vertex(610, 70, 0xff304050);
		vertex(570, 130, 0xff304050);
		vertex(610, 130, 0xff304050);
		vertex(570, 170, 0xff304050);
		D3DDevice_End();
		expect_rectangle(570, 50, 610, 130, 0xffffffffu, 0xff304050);
		draw_counts after = read_draw_counts();
		TEST_CHECK("draw", "strips of quads of 4 and of 7 vertices fill one quad and two, no pixel drawn twice",
			backend_holds_expected() && after.undrawn == before.undrawn);
	}
}

/* the position register (0) ends a vertex as the whole vertex (-1) does; the colour as four bytes is the colour
   word */
static void register_0_and_bytes(void)
{
	D3DDevice_Begin(D3DPT_QUADLIST);
	D3DDevice_SetVertexData4ub(9, 0x12, 0x34, 0x56, 0xff);
	vertex(460, 50, 0, false);
	D3DDevice_SetVertexData4ub(9, 0x12, 0x34, 0x56, 0xff);
	vertex(500, 50, 0, false);
	D3DDevice_End();
	D3DDevice_Begin(D3DPT_QUADLIST);
	static float const corners[4][2] = { { 460, 50 }, { 500, 50 }, { 500, 90 }, { 460, 90 } };
	for (int i = 0; i < 4; i++)
	{
		D3DDevice_SetVertexData4ub(9, 0x12, 0x34, 0x56, 0xff);
		D3DDevice_SetVertexData4f(D3DVSDE_POSITION, (corners[i][0] - 320.0f) / 320.0f,
			(240.0f - corners[i][1]) / 240.0f, 0.5f, 1.0f);
	}
	D3DDevice_End();
	expect_rectangle(460, 50, 500, 90, 0xffffffffu, 0xff123456);
	TEST_CHECK("draw", "register 0 ends a vertex; four bytes in register 9 are red, green, blue and alpha; "
		"a quad of two vertices draws nothing", backend_holds_expected());
}

/* frame 1: rectangles on whole pixels, each kind of primitive */
static void first_frame(void)
{
	clear_viewport(0, 0, 640, 480, 0xff000000);
	quads_on_whole_pixels();
	triangle_kinds();
	strips_of_quads();
	register_0_and_bytes();
	present();
	TEST_CHECK("draw", "the first frame, byte for byte", shown_holds_expected());
}

/* the write mask, over the second frame */
static void write_mask(void)
{
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x10101);
	quad(100, 200, 200, 260, 0x11223344);
	expect_rectangle(100, 200, 200, 260, 0x00ffffffu, 0x11223344);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1000001);
	quad(150, 230, 250, 280, 0xaabbccdd);
	expect_rectangle(150, 230, 250, 280, 0xff0000ffu, 0xaabbccdd);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
	TEST_CHECK("draw", "the write mask (0x10101 the colours without the alpha, one bit per byte) keeps the other bytes",
		backend_holds_expected());
}

/* the viewport cuts the draw, as it does the clear */
static void viewport_and_edges(void)
{
	set_viewport(300, 200, 100, 50);
	quad(280, 180, 420, 270, 0xff00ffff);
	expect_rectangle(300, 200, 400, 250, 0xffffffffu, 0xff00ffff);
	set_viewport(0, 0, 640, 480);
	/* past the target's edges */
	quad(600, 440, 700, 520, 0xffff00ff);
	expect_rectangle(600, 440, 640, 480, 0xffffffffu, 0xffff00ff);
	quad(-50, -30, 20, 10, 0xff0000ff);
	expect_rectangle(0, 0, 20, 10, 0xffffffffu, 0xff0000ff);
	TEST_CHECK("draw", "the viewport and the target's edges cut a draw", backend_holds_expected());
}

/* lines (immediate_primitive_begin's debug lines, the weather's streaks): each a rectangle about the line,
   whichever way it goes and whatever the cull mode. The game's program puts whole coordinates at pixels' centres,
   and a centre right on the rectangle's left side is not drawn, on its right side it is (above and below: the top
   is, the bottom is not), so a line across from 10 to 100 has the columns 11 to 100 */
static void lines(void)
{
	draw_counts before = read_draw_counts();
	DWORD cull_mode;
	D3DDevice_GetRenderState(D3DRS_CULLMODE, &cull_mode);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0x901);
	float width = 1.0f;
	D3DDevice_SetRenderState(D3DRS_LINEWIDTH, *(DWORD *)&width);
	D3DDevice_Begin(D3DPT_LINELIST);
	vertex(10, 300.25f, 0xff40c080);
	vertex(100, 300.25f, 0xff40c080);
	vertex(130.25f, 280, 0xff40c080);
	vertex(130.25f, 330, 0xff40c080);
	vertex(220, 290.25f, 0xffc04080);
	vertex(160, 290.25f, 0xffc04080);
	D3DDevice_End();
	expect_rectangle(11, 300, 101, 301, 0xffffffffu, 0xff40c080);
	expect_rectangle(130, 280, 131, 330, 0xffffffffu, 0xff40c080);
	expect_rectangle(161, 290, 221, 291, 0xffffffffu, 0xffc04080);
	TEST_CHECK("draw", "a list of lines one pixel wide: across, down and right to left (the cull mode leaves them), "
		"without the pixel at the left end and with the one at the right", backend_holds_expected());
	D3DDevice_Begin(D3DPT_LINESTRIP);
	vertex(320, 300.25f, 0xff8080ff);
	vertex(360, 300.25f, 0xff8080ff);
	vertex(360, 340.25f, 0xff8080ff);
	D3DDevice_End();
	expect_rectangle(321, 300, 361, 301, 0xffffffffu, 0xff8080ff);
	expect_rectangle(360, 301, 361, 341, 0xffffffffu, 0xff8080ff);
	D3DDevice_Begin(D3DPT_LINELIST);
	vertex(400, 300.25f, 0xff2050f0);
	vertex(440, 320.25f, 0xff2050f0);
	D3DDevice_End();
	for (long k = 1; k < 41; k++)
		expect_rectangle(400 + k, 300 + (k + 1) / 2, 401 + k, 301 + (k + 1) / 2, 0xffffffffu, 0xff2050f0);
	TEST_CHECK("draw", "a strip of lines turning a corner, and a slanting line: one pixel a column", backend_holds_expected());
	width = 4.0f;
	D3DDevice_SetRenderState(D3DRS_LINEWIDTH, *(DWORD *)&width);
	D3DDevice_Begin(D3DPT_LINELIST);
	vertex(240, 320.25f, 0xffffff00);
	vertex(300, 320.25f, 0xffffff00);
	D3DDevice_End();
	expect_rectangle(241, 319, 301, 323, 0xffffffffu, 0xffffff00);
	TEST_CHECK("draw", "a line four pixels wide (immediate_primitive_end's width state): four rows", backend_holds_expected());
	width = 2.0f;
	D3DDevice_SetRenderState(D3DRS_LINEWIDTH, *(DWORD *)&width);
	D3DDevice_Begin(D3DPT_LINELIST);
	vertex(500, 300, 0xff00ffc0);
	vertex(500, 340, 0xff00ffc0);
	vertex(520, 300, 0xff00ffc0);
	vertex(560, 300, 0xff00ffc0);
	D3DDevice_End();
	expect_rectangle(500, 300, 502, 340, 0xffffffffu, 0xff00ffc0);
	expect_rectangle(521, 299, 561, 301, 0xffffffffu, 0xff00ffc0);
	TEST_CHECK("draw", "lines two pixels wide whose sides lie on pixels' centres: the right side's column and not the "
		"left's, the top's row and not the bottom's", backend_holds_expected());
	width = 1.0f;
	D3DDevice_SetRenderState(D3DRS_LINEWIDTH, *(DWORD *)&width);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, cull_mode);
	TEST_CHECK("draw", "the five line draws drawn, none counted as not drawn (the drawing backend's, or the memory's)",
		draws_made(before, 5));
}

/* a program of the test's own that writes the point size output (6) from input 3, the colour from input 9 and the
   position from input 0 as it is (already in the window, a pixel's centre at its half), in the fields graphics_program.c
   decodes */
static void load_point_size_program(void)
{
	static DWORD sized[1 + 3 * 4];
	sized[0] = 3u << 16;
	sized[1 + 0] = 0;
	sized[1 + 1] = (1u << 21) | (9u << 9) | 0x1bu;
	sized[1 + 2] = 2u << 26;
	sized[1 + 3] = (0xfu << 12) | (1u << 11) | (3u << 3);
	sized[5 + 0] = 0;
	sized[5 + 1] = (1u << 21) | (3u << 9) | 0x1bu;
	sized[5 + 2] = 2u << 26;
	sized[5 + 3] = (0xfu << 12) | (1u << 11) | (6u << 3);
	sized[9 + 0] = 0;
	sized[9 + 1] = (1u << 21) | (0u << 9) | 0x1bu;
	sized[9 + 2] = 2u << 26;
	sized[9 + 3] = (0xfu << 12) | (1u << 11) | (0u << 3) | 1u;
	D3DDevice_LoadVertexShaderProgram(sized, 0);
	D3DDevice_SelectVertexShaderDirect(NULL, 0);
}

/* a point of that program */
static void sized_point(float x, float y, float size, DWORD color)
{
	D3DDevice_SetVertexDataColor(9, color);
	D3DDevice_SetVertexData4f(3, size, 0.0f, 0.0f, 1.0f);
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, x, y, 0.5f, 1.0f);
}

/* a size above the console's largest (63.875 pixels, the 511 eighths its point size word holds) is drawn at the
   largest: 63 pixels square around a pixel's centre, for 100 pixels as for 100,000 (the weather's program gives a flake
   before the eye its size over its distance, so sizes without a bound), and 62 pixels stay 62 */
static void points_above_the_largest(void)
{
	draw_counts const before = read_draw_counts();
	D3DDevice_Begin(D3DPT_POINTLIST);
	sized_point(500.5f, 400.5f, 100.0f, 0xff10c0f0);
	sized_point(580.5f, 400.5f, 100000.0f, 0xff10c0f0);
	sized_point(400.0f, 400.0f, 62.0f, 0xff10c0f0);
	D3DDevice_End();
	expect_rectangle(469, 369, 532, 432, 0xffffffffu, 0xff10c0f0);
	expect_rectangle(549, 369, 612, 432, 0xffffffffu, 0xff10c0f0);
	expect_rectangle(369, 369, 431, 431, 0xffffffffu, 0xff10c0f0);
	TEST_CHECK("draw", "points of a size above the console's largest (100 pixels and 100,000) drawn at the largest, "
		"63 pixels square, and one of 62 pixels at its own", backend_holds_expected() && draws_made(before, 1));
}

/* the widths and heights public pictures of the console's points have at a whole pixel's corner: an edge that lies on
   pixels' centres keeps them, but the right and the bottom one of a point one pixel large */
static void points_at_a_corner(void)
{
	static struct { float size; long before, after; } const edges[5] =
		{ { 1.0f, 1, 0 }, { 2.0f, 1, 1 }, { 3.0f, 2, 2 }, { 4.5f, 2, 2 }, { 5.0f, 3, 3 } };
	D3DDevice_Begin(D3DPT_POINTLIST);
	for (int i = 0; i < 5; i++)
	{
		sized_point(20.0f + 20.0f * i, 460.0f, edges[i].size, 0xff60a0ff);
		expect_rectangle(20 + 20 * i - edges[i].before, 460 - edges[i].before, 20 + 20 * i + edges[i].after,
			460 + edges[i].after, 0xffffffffu, 0xff60a0ff);
	}
	D3DDevice_End();
	TEST_CHECK("draw", "points at a whole pixel's corner, 1, 2, 3, 4.5 and 5 pixels large: 1, 2, 4, 4 and 6 pixels a side",
		backend_holds_expected());
}

/* points: each a square of its size around its place, whatever the cull mode; the game's built-in program writes no
   point size, so one pixel each, the one whose centre the point holds */
static void points(void)
{
	draw_counts const before = read_draw_counts();
	DWORD cull_mode;
	D3DDevice_GetRenderState(D3DRS_CULLMODE, &cull_mode);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0x901);
	D3DDevice_Begin(D3DPT_POINTLIST);
	vertex(10, 400, 0xff10e0e0);
	vertex(20, 401, 0xff10e0e0);
	vertex(30.4f, 402.3f, 0xff10e0e0);
	D3DDevice_End();
	expect_rectangle(10, 400, 11, 401, 0xffffffffu, 0xff10e0e0);
	expect_rectangle(20, 401, 21, 402, 0xffffffffu, 0xff10e0e0);
	expect_rectangle(30, 402, 31, 403, 0xffffffffu, 0xff10e0e0);
	TEST_CHECK("draw", "points with no point size from the program: one pixel each, the one whose centre the point "
		"holds", backend_holds_expected());
	load_point_size_program();
	D3DDevice_Begin(D3DPT_POINTLIST);
	sized_point(100.5f, 420.5f, 3.0f, 0xffe07010);
	sized_point(200.0f, 420.0f, 2.0f, 0xffe07010);
	sized_point(300.5f, 430.5f, 9.0f, 0xffe07010);
	D3DDevice_End();
	expect_rectangle(99, 419, 102, 422, 0xffffffffu, 0xffe07010);
	expect_rectangle(199, 419, 201, 421, 0xffffffffu, 0xffe07010);
	expect_rectangle(296, 426, 305, 435, 0xffffffffu, 0xffe07010);
	TEST_CHECK("draw", "points of the program's point size (3, 2 and 9 pixels square), whatever the cull mode",
		backend_holds_expected() && draws_made(before, 2));
	points_above_the_largest();
	points_at_a_corner();
	use_game_program();
	D3DDevice_SetRenderState(D3DRS_CULLMODE, cull_mode);
}

/* frame 2: the write mask, the viewport, the target's edges, lines and points */
static void second_frame(void)
{
	write_mask();
	viewport_and_edges();
	lines();
	points();
	present();
	TEST_CHECK("draw", "the second frame, byte for byte", shown_holds_expected());
}

/* frame 3: the game reads what was drawn (a lock) and writes into it; a draw after that keeps the game's pixels */
static void third_frame(void)
{
	TEST_CHECK("draw", "the back buffer's memory holds what was drawn into it (since the flip, the first frame's), "
		"through a lock", memory_holds_expected());
	D3DLOCKED_RECT locked;
	D3DSurface_LockRect(g_back, &locked, NULL, 0);
	for (DWORD y = 300; y < 340; y++)
		for (DWORD x = 0; x < 640; x++)
		{
			DWORD word = 0xff000000u | ((x * 3) << 8) | y;
			((DWORD *)((BYTE *)locked.pBits + y * locked.Pitch))[x] = word;
			g_expected[y * g_width + x] = word;
		}
	D3DSurface_UnlockRect(g_back);
	quad(200, 320, 260, 360, 0xff808080);
	expect_rectangle(200, 320, 260, 360, 0xffffffffu, 0xff808080);
	TEST_CHECK("draw", "a draw after the game's own pixels keeps them around it", backend_holds_expected());
	lines_by_rule();
	present();
	TEST_CHECK("draw", "the third frame, byte for byte", shown_holds_expected());
}

/* frame 4 (the frame file): a grid of 192 quads of 40 x 40 with corners on whole pixels and a colour each, over a
   clear */
static void fourth_frame(void)
{
	clear_viewport(0, 0, 640, 480, 0xff202020);
	for (int row = 0; row < 12; row++)
		for (int column = 0; column < 16; column++)
		{
			DWORD color = 0xff000000u | ((DWORD)(column * 16) << 16) | ((DWORD)(row * 21) << 8) | (DWORD)((row ^ column) * 15);
			float x = (float)(column * 40), y = (float)(row * 40);
			quad(x, y, x + 40, y + 40, color);
			expect_rectangle(column * 40, row * 40, column * 40 + 40, row * 40 + 40, 0xffffffffu, color);
		}
	/* presented straight after its draws, with nothing that waits for the
	   software path's queued draws between (no read of the back buffer
	   before the present, where the earlier frames have one): the frame
	   file takes this frame, so it must wait for the queued draws itself
	   (port_frame_file); the frame is read after the present, through the
	   front buffer */
	present();
	TEST_CHECK("draw", "the fourth frame: 192 quads on whole pixels, byte for byte (read after the present, "
		"from the front buffer)", shown_holds_expected());
}

/* a fan of 12 triangles around a centre between pixels, each writing one channel alone, the next another: no pixel
   along a shared edge gets two */
static void fan_drawn_once(void)
{
	bool none_twice = true;
	/* a fan of 12 triangles around a centre between pixels, each
	   writing one channel alone, the next another: no pixel along a
	   shared edge gets two */
	DWORD masks[3] = { 0x10000, 0x100, 0x1 };
	float centre_x = 160.37f, centre_y = 120.81f;
	for (int i = 0; i < 12; i++)
	{
		static float const ring[13][2] = {
			{ 100, 120 }, { 108.5f, 90.25f }, { 130, 68.125f }, { 160, 60 }, { 190.75f, 68 }, { 212, 90 },
			{ 220, 120.5f }, { 212.0625f, 150 }, { 190, 172.33f }, { 160, 180 }, { 130.2f, 172 }, { 108, 150 },
			{ 100, 120 } };
		D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, masks[i % 3] | 0x1000000);
		D3DDevice_Begin(D3DPT_TRIANGLELIST);
		vertex(centre_x, centre_y, 0xffffffff);
		vertex(ring[i][0], ring[i][1], 0xffffffff);
		vertex(ring[i + 1][0], ring[i + 1][1], 0xffffffff);
		D3DDevice_End();
	}
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
	unsigned bytes = g_width * g_height * 4;
	unsigned long covered = 0;
	if (port_backend_read_back_buffer(g_read, bytes) == bytes)
		for (DWORD i = 0; i < 640 * 480; i++)
		{
			DWORD word = ((DWORD *)g_read)[i];
			int channels = ((word >> 16) & 0xff ? 1 : 0) + ((word >> 8) & 0xff ? 1 : 0) + (word & 0xff ? 1 : 0);
			if (channels > 1)
				none_twice = false;
			if (channels)
				covered++;
		}
	/* the polygon's area is about 10,800 pixels */
	TEST_CHECK("draw", "a fan of 12 triangles around a centre between pixels: no pixel drawn twice",
		none_twice && covered > 10300 && covered < 11300);
}

/* 300 triangles of flat colours, then colours weighed between corners: a quad with four corner colours, and fans */
static void triangles_anywhere(void)
{
	/* 300 triangles anywhere, flat colours */
	for (int i = 0; i < 300; i++)
	{
		DWORD color = 0xff000000u | next_random(0x1000000);
		D3DDevice_Begin(D3DPT_TRIANGLELIST);
		for (int k = 0; k < 3; k++)
			vertex(240.0f + (float)next_random(400 * 256) / 256.0f + (float)next_random(1000) / 1000000.0f,
				(float)next_random(480 * 16) / 16.0f, color);
		D3DDevice_End();
	}
	/* weighed colours: a quad with four corner colours, and fans */
	D3DDevice_Begin(D3DPT_QUADLIST);
	vertex(20, 300, 0xffff0000);
	vertex(220, 300, 0xff00ff00);
	vertex(220, 460, 0xff0000ff);
	vertex(20, 460, 0x80ffffff);
	D3DDevice_End();
	for (int i = 0; i < 20; i++)
	{
		D3DDevice_Begin(D3DPT_TRIANGLEFAN);
		float x = (float)next_random(600), y = (float)next_random(440);
		for (int k = 0; k < 5; k++)
			vertex(x + (float)next_random(80 * 64) / 64.0f, y + (float)next_random(60 * 64) / 64.0f,
				0xff000000u | next_random(0x1000000));
		D3DDevice_End();
	}
	draw_counts counts = read_draw_counts();
	TEST_CHECK("draw", "every vertex ran through the program with no operation it did not know", counts.faults == 0);
}

/* what the backend holds against the memory, through a lock, right before the frame is presented (after the Swap
   the back buffer is the other memory): the same frame; with the check the memory is the software rasteriser's,
   and the two weigh blended colours each in its own way */
static void memory_holds_the_draws(void)
{
	unsigned const bytes = g_width * g_height * 4;
	unsigned long apart = 0;
	int most = 0;
	if (port_backend_read_back_buffer(g_read, bytes) == bytes)
	{
		printf("drawn %d %08lx\n", g_frames + 1, (unsigned long)checksum(g_read, bytes));
		D3DLOCKED_RECT locked;
		D3DSurface_LockRect(g_back, &locked, NULL, 0);
		for (DWORD y = 0; y < 480; y++)
			for (DWORD x = 0; x < 640; x++)
			{
				DWORD a = ((DWORD *)((BYTE *)locked.pBits + y * locked.Pitch))[x], b = ((DWORD *)g_read)[y * 640 + x];
				if (a == b)
					continue;
				apart++;
				for (int shift = 0; shift < 32; shift += 8)
				{
					int d = (int)((a >> shift) & 0xff) - (int)((b >> shift) & 0xff);
					if (d < 0)
						d = -d;
					if (d > most)
						most = d;
				}
			}
		D3DSurface_UnlockRect(g_back);
	}
	else
		apart = ~0ul;
	printf("apart %d %lu pixels, by at most %d\n", g_frames + 1, apart, most);
	/* every draw goes through the backend's pixel stage, which weighs the colours in the
	   software path's steps, so the two frames are the same, byte for byte */
	TEST_CHECK("draw", "the back buffer's memory holds the frame the backend drew, through a lock (with the check: "
		"the software rasteriser's frame, the same)",
		apart == 0);
}

/* frame 5: triangles with corners anywhere (whole, half and 1/256 pixels, and any float), flat and weighed
   colours; no copy: test.py compares the frame across the runs */
static void fifth_frame(void)
{
	clear_viewport(0, 0, 640, 480, 0xff000000);
	fan_drawn_once();
	triangles_anywhere();
	memory_holds_the_draws();
	present();
}

/* immediate_draw_line_strip's form: the primitive begun by a call, its colour written through the device's pointer
   (register 9 as four bytes, red the lowest), its corners given by calls; the register held another colour before, and
   words written after the last corner change it once more before the end */
static void push_colour_between_calls(void)
{
	D3DDevice_SetVertexData4f(9, 1.0f, 0.0f, 1.0f, 1.0f);
	D3DDevice_Begin(D3DPT_QUADLIST);
	push_word(0x41964, 0xff30a050);
	static float const corners[4][2] = { { 440, 300 }, { 520, 300 }, { 520, 360 }, { 440, 360 } };
	for (int i = 0; i < 4; i++)
		D3DDevice_SetVertexData4f(0, (corners[i][0] - 320.0f) / 320.0f, (240.0f - corners[i][1]) / 240.0f, 0.5f, 1.0f);
	push_word(0x41964, 0xffffffff);
	D3DDevice_End();
	expect_rectangle(440, 300, 520, 360, 0xffffffffu, 0xff50a030);
	TEST_CHECK("draw", "immediate_draw_line_strip's words (a colour written into the push buffer inside a primitive given by "
		"calls) colour the vertices given after them", backend_holds_expected());
}

/* push_buffer_draw_vertices: a quad list of two rectangles in one block */
static void push_two_quads(void)
{
	static float const corners[8][2] = {
		{ 40, 40 }, { 140, 40 }, { 140, 100 }, { 40, 100 },
		{ 140, 40 }, { 200, 40 }, { 200, 100 }, { 140, 100 } };
	DWORD const colors[2] = { 0xff4488cc, 0xffcc8844 }, words = 8 * 5;
	DWORD *push = D3DDevice_BeginPush(words + 5);
	*push++ = D3DPUSH_ENCODE(D3DPUSH_SET_BEGIN_END, 1);
	*push++ = 8;   /* g_push_buffer_primitive_code_table[3] */
	*push++ = D3DPUSH_ENCODE(D3DPUSH_INLINE_ARRAY | D3DPUSH_NOINCREMENT_FLAG, words);
	for (int i = 0; i < 8; i++)
	{
		push = push_place(push, corners[i]);
		*push++ = colors[i / 4];
	}
	*push++ = D3DPUSH_ENCODE(D3DPUSH_SET_BEGIN_END, 1);
	*push++ = 0;
	D3DDevice_EndPush(push);
	expect_rectangle(40, 40, 140, 100, 0xffffffffu, colors[0]);
	expect_rectangle(140, 40, 200, 100, 0xffffffffu, colors[1]);
	TEST_CHECK("draw", "push_buffer_draw_vertices's words (begin, an inline array of two quads, end) draw when it ends its block",
		backend_holds_expected());
}

/* effect_sprite_draw_quad's form: the colour as a constant input (0x1a00 + register 9 * 16, four floats), then an
   inline array of positions alone (the table with register 9 off), written through the device's pointer;
   immediate_primitive_end's end word the same way, run at the next call that reaches the device */
static void push_constant_colour(void)
{
	static float const strip[4][2] = { { 300, 300 }, { 380, 300 }, { 300, 360 }, { 380, 360 } };
	float const color[4] = { 0.2f, 0.6f, 1.0f, 1.0f };
	DWORD *push = push_space();
	*push++ = D3DPUSH_ENCODE(D3DPUSH_SET_BEGIN_END, 1);
	*push++ = 6;   /* g_push_buffer_primitive_code_table[4], a strip */
	*push++ = D3DPUSH_ENCODE(0x1a00 + 9 * 16, 4);
	for (int k = 0; k < 4; k++)
		*push++ = *(DWORD const *)&color[k];
	*push++ = D3DPUSH_ENCODE(D3DPUSH_INLINE_ARRAY | D3DPUSH_NOINCREMENT_FLAG, 16);
	for (int i = 0; i < 4; i++)
		push = push_place(push, strip[i]);
	push_end(push);
	push_word(D3DPUSH_ENCODE(D3DPUSH_SET_BEGIN_END, 1), 0);
	/* 0.2, 0.6 and 1.0 of 255: 51, 153 and 255 */
	expect_rectangle(300, 300, 380, 360, 0xffffffffu, 0xff3399ff);
}

/* frame 6: the push words the game writes itself */
static void sixth_frame(void)
{
	clear_viewport(0, 0, 640, 480, 0xff000000);
	push_colour_between_calls();
	attributes_place_and_colour();
	D3DDevice_SelectVertexShaderDirect((D3DVERTEXATTRIBUTEFORMAT *)g_attributes, 0);
	draw_counts const before = read_draw_counts();
	push_two_quads();
	g_attributes[9].format = 2;
	D3DDevice_SelectVertexShaderDirect((D3DVERTEXATTRIBUTEFORMAT *)g_attributes, 0);
	push_constant_colour();
	present();
	TEST_CHECK("draw", "effect_sprite_draw_quad's constant colour and inline positions, immediate_primitive_end's end word: drawn by the "
		"frame's end", shown_holds_expected());
	draw_counts const after = read_draw_counts();
	TEST_CHECK("draw", "the push words were all read and run (none passed over), 12 vertices",
		after.read > before.read && after.passed == before.passed && after.runs == before.runs + 12);
	printf("push words read %lu passed over %lu\n", after.read, after.passed);
}

/* ---- frame 7: draws from vertex streams ---- */

static DWORD const g_quad_color = 0xff20c040, g_strip_color = 0xffe0a020, g_list_color = 0xff4060f0;
static D3DResource g_stream_header;
/* s_shader_cache's streams (vertex_stream_add): buffer, stride, offset */
static DWORD g_streams[2][3];

/* the vertices in a block of the console's memory: 16 of 20 bytes (the place, four floats, then a colour word), and in
   stream 1 a colour word each after a 4-byte gap */
static void make_streams(void)
{
	struct stream_vertex { float place[4]; DWORD color; };
	stream_vertex *vertices = (stream_vertex *)port_video_alloc(4096, 4096);
	DWORD *colors = (DWORD *)(vertices + 16);
	static float const corners[16][2] = {
		{ 20, 20 }, { 60, 20 }, { 60, 60 }, { 20, 60 },          /* 0-3: not drawn */
		{ 100, 120 }, { 220, 120 }, { 220, 200 }, { 100, 200 },  /* 4-7: a quad */
		{ 300, 120 }, { 420, 120 }, { 300, 220 }, { 420, 220 },  /* 8-11: a strip's corners */
		{ 480, 300 }, { 600, 300 }, { 600, 400 }, { 480, 400 } };/* 12-15: a list through indices */
	for (int i = 0; i < 16; i++)
	{
		vertices[i].place[0] = (corners[i][0] - 320.0f) / 320.0f;
		vertices[i].place[1] = (240.0f - corners[i][1]) / 240.0f;
		vertices[i].place[2] = 0.5f;
		vertices[i].place[3] = 1.0f;
		vertices[i].color = i < 4 ? 0xffffffff : i < 8 ? g_quad_color : i < 12 ? g_strip_color : 0xff808080;
		colors[1 + i] = g_list_color;
	}
	/* decal_vertex_cache_initialize's header: the data word is the physical address */
	g_stream_header.Common = 1;
	g_stream_header.Data = (DWORD)port_video_physical(vertices);
	g_stream_header.Lock = 0;
	g_streams[0][0] = g_streams[1][0] = (DWORD)&g_stream_header;
	g_streams[0][1] = sizeof(stream_vertex);
	g_streams[0][2] = 0;
	g_streams[1][1] = 4;
	g_streams[1][2] = 16 * sizeof(stream_vertex) + 4;
}

/* a list through indices with its colour from stream 1: two streams, one with an offset. Registers the game's program
   does not read are given every other kind of part from stream 0's bytes (the places' floats and the colour word read
   as shorts over 32767 and plain, as bytes and as three packed parts, with each count; the colour word's packed parts
   128, 16 and -2), so that the stream plan's check compares each kind's reads with the reads at every vertex */
static void draw_two_streams(void)
{
	static long const kinds[6][2] = { { 0x41, 12 }, { 0x35, 2 }, { 0x24, 5 }, { 0x16, 16 }, { 0x11, 18 }, { 0x34, 9 } };
	static WORD const list[6] = { 0, 1, 2, 0, 2, 3 };
	g_attributes[9].stream = 1;
	g_attributes[9].offset = 0;
	for (int i = 0; i < 6; i++)
	{
		g_attributes[10 + i].format = kinds[i][0];
		g_attributes[10 + i].offset = kinds[i][1];
	}
	D3DDevice_SetVertexShaderInputDirect((D3DVERTEXATTRIBUTEFORMAT *)g_attributes, 2, (D3DSTREAM_INPUT *)g_streams);
	/* The base belongs to each different vertex, once. */
	D3DDevice_SetIndices(NULL, 12);
	D3DDevice_DrawIndexedVertices(D3DPT_TRIANGLELIST, 6, list);
	D3DDevice_SetIndices(NULL, 0);
	expect_rectangle(480, 300, 600, 400, 0xffffffffu, g_list_color);
	for (int i = 10; i < 16; i++)
	{
		g_attributes[i].format = 2;
		g_attributes[i].offset = 0;
	}
}

/* a quad from a first vertex, a strip and a list through indices. The strip's four indices are all different; the
   list's six name four vertices: its fourth and fifth are taken from the draw's runs of its first and third (each run
   again, and compared, with the vertex plan's check), unless HALO2_PORT_VERTEX_REUSE=0 runs every one */
static void draw_streams(void)
{
	static WORD const strip[4] = { 8, 9, 10, 11 };
	char const *reuse = getenv("HALO2_PORT_VERTEX_REUSE"), *plan = getenv("HALO2_PORT_VERTEX_PLAN");
	bool const on = !(reuse && !strcmp(reuse, "0")), check = plan && !strcmp(plan, "check");
	unsigned long reused[2], rerun[2], apart[2];
	port_stream_reuse_counts(&reused[0], &rerun[0], &apart[0]);
	D3DDevice_SetVertexShaderInputDirect((D3DVERTEXATTRIBUTEFORMAT *)g_attributes, 1, (D3DSTREAM_INPUT *)g_streams);
	D3DDevice_SetIndices(NULL, 0);
	D3DDevice_DrawVertices(D3DPT_QUADLIST, 4, 4);
	expect_rectangle(100, 120, 220, 200, 0xffffffffu, g_quad_color);
	D3DDevice_DrawIndexedVertices(D3DPT_TRIANGLESTRIP, 4, strip);
	expect_rectangle(300, 120, 420, 220, 0xffffffffu, g_strip_color);
	draw_two_streams();
	port_stream_reuse_counts(&reused[1], &rerun[1], &apart[1]);
	TEST_CHECK("draw", "a draw through indices runs each index's vertex once: of a list's six indices naming "
		"four vertices two are the draw's earlier runs, the strip's four all run (none reused with "
		"HALO2_PORT_VERTEX_REUSE=0; each reused vertex run again and the same with the vertex plan's check)",
		reused[1] - reused[0] == (on ? 2u : 0u) && rerun[1] - rerun[0] == (on && check ? 2u : 0u) && apart[1] == apart[0]);
}

/* a program of the test's own, in the instruction fields graphics_program.c decodes: a vector operation that writes
   only an output, paired with the reciprocal of v0.w into temporary 10, then the position as v0 times temporary 1's w.
   The game's programs end so (their window transform reads the reciprocal from temporary 1): the vertices land where
   the test puts them only when the paired scalar result goes to temporary 1 */
static void draw_by_a_paired_result(void)
{
	static DWORD own[1 + 3 * 4];
	own[0] = 3u << 16;
	/* 0: move v9 to the colour output (3) */
	own[1 + 0] = 0;
	own[1 + 1] = (1u << 21) | (9u << 9) | 0x1bu;
	own[1 + 2] = 2u << 26;
	own[1 + 3] = (0xfu << 12) | (1u << 11) | (3u << 3);
	/* 4: multiply v0 by v0 into output 9's x and y alone; with it the reciprocal of v0.w (operand C, wwww) into
	   temporary 10's w */
	own[5 + 0] = 0;
	own[5 + 1] = (3u << 25) | (2u << 21) | (0u << 9) | 0x1bu;
	own[5 + 2] = (2u << 26) | (2u << 11) | (0x1bu << 17) | (0xffu << 2);
	own[5 + 3] = (2u << 28) | (10u << 20) | (1u << 16) | (0xcu << 12) | (1u << 11) | (9u << 3);
	/* 8: the position: v0 times temporary 1, wwww; the last one */
	own[9 + 0] = 0;
	own[9 + 1] = (2u << 21) | (0u << 9) | 0x1bu;
	own[9 + 2] = (2u << 26) | (1u << 11) | (1u << 13) | (0xffu << 17);
	own[9 + 3] = (0xfu << 12) | (1u << 11) | (0u << 3) | 1u;
	D3DDevice_LoadVertexShaderProgram(own, 0);
	D3DDevice_SelectVertexShaderDirect(NULL, 0);
	DWORD const own_color = 0xffc040a0;
	static float const own_corners[4][2] = { { 480, 40 }, { 600, 40 }, { 600, 100 }, { 480, 100 } };
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
	{
		D3DDevice_SetVertexDataColor(9, own_color);
		D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, own_corners[i][0] * 4.0f, own_corners[i][1] * 4.0f, 2.0f, 4.0f);
	}
	D3DDevice_End();
	expect_rectangle(480, 40, 600, 100, 0xffffffffu, own_color);
	use_game_program();
}

/* a draw from a header whose data word cannot be the game's memory: not drawn */
static void draw_from_no_memory(void)
{
	static D3DResource empty;
	empty.Common = 1;
	g_streams[1][0] = (DWORD)&empty;
	D3DDevice_SetVertexShaderInputDirect((D3DVERTEXATTRIBUTEFORMAT *)g_attributes, 2, (D3DSTREAM_INPUT *)g_streams);
	D3DDevice_DrawVertices(D3DPT_QUADLIST, 0, 4);
}

/* the counts of the vertex stage, which test.py compares across the runs */
static void print_vertex_counts(void)
{
	unsigned long four_runs = 0, four_lanes = 0, wide = 0, lanes = 0, planned = 0, plan_checked = 0, plan_different = 0;
	unsigned long row_blocks = 0, rows_checked = 0, rows_different = 0, code[6];
	/* the stream draws' vertices run four at once */
	port_program_four_counts(&four_runs, &four_lanes);
	printf("vertices four at once %lu %lu\n", four_runs, four_lanes);
	/* the scalar steps of those runs (the game's program takes the clamped reciprocal of w) on all lanes at once, and
	   the stream draws whose reads were worked out once */
	port_program_wide_counts(&wide, &lanes);
	port_stream_plan_counts(&planned, &plan_checked, &plan_different);
	printf("scalar steps wide %lu %lu\n", wide, lanes);
	printf("stream plan %lu %lu %lu\n", planned, plan_checked, plan_different);
	/* the blocks whose attributes were read straight into the vertex stage's rows */
	port_stream_rows_counts(&row_blocks, &rows_checked, &rows_different);
	printf("stream rows %lu %lu %lu\n", row_blocks, rows_checked, rows_different);
	/* the blocks run by their program's own code */
	port_program_code_counts(code);
	printf("vertex code %lu %lu %lu %lu %lu %lu\n", code[0], code[1], code[2], code[3], code[4], code[5]);
}

static void seventh_frame(void)
{
	unsigned long drawn[2], read[2], undrawn[2];
	clear_viewport(0, 0, 640, 480, 0xff000000);
	make_streams();
	attributes_place_and_colour();
	port_stream_counts(&drawn[0], &read[0], &undrawn[0]);
	draw_streams();
	draw_by_a_paired_result();
	draw_from_no_memory();
	present();
	port_stream_counts(&drawn[1], &read[1], &undrawn[1]);
	TEST_CHECK("draw", "D3DDevice_DrawVertices and D3DDevice_DrawIndexedVertices read the vertices from the streams "
		"(the buffer word's data, the stride, the offset, the table's stream and place) and draw a quad from a "
		"first vertex, a strip and a list through indices", shown_holds_expected());
	TEST_CHECK("draw", "three stream draws drawn (14 vertices read), the one whose buffer the device cannot read "
		"counted and not drawn", drawn[1] == drawn[0] + 3 && read[1] == read[0] + 14 && undrawn[1] == undrawn[0] + 1);
	TEST_CHECK("draw", "a scalar result paired with a vector operation that writes only an output goes to "
		"temporary 1 (the test's own program places its quad through it)", shown_holds_expected());
	printf("stream draws %lu vertices %lu undrawn %lu\n", drawn[1], read[1], undrawn[1]);
	print_vertex_counts();
}

/* the totals, and the device's release */
static void totals_and_release(void)
{
	draw_counts total = read_draw_counts();
	printf("draws software %lu backend %lu undrawn %lu triangles %lu pixels %lu vertices %lu faults %lu near %lu\n",
		total.software, total.backend, total.undrawn, total.triangles, total.pixels, total.runs, total.faults,
		total.near);
	TEST_CHECK("draw", "the drawing backend drew the primitives (it is on), or the memory did (headless)",
		g_drawing ? total.backend > 300 && total.software == (g_checking ? total.backend : 0)
			: total.backend == 0 && total.software > 300 && total.pixels > 300000);
	unsigned long counts[8];
	port_backend_counts(counts);
	TEST_CHECK("draw", "with the check, every presented frame's image was compared with the memory: none differed, "
		"at most the frame of triangles anywhere by one step in a few blended pixels",
		counts[6] == (g_checking ? (unsigned long)g_frames : 0) && counts[7] == 0 && total.near <= (g_checking ? 1u : 0u));
	D3DResource_Release(g_back);
	D3DResource_Release(g_depth);
	D3DDevice_Release();
}

int main()
{
	D3DPRESENT_PARAMETERS parameters = present_parameters(640, 480);
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters,
		(D3DDevice **)&g_device);
	if (!g_device)
	{
		printf("FAIL draw no device\n");
		return 1;
	}
	char const *backend = port_backend_name();
	g_drawing = strncmp(backend, "vulkan", 6) == 0;
	g_checking = g_drawing && strstr(backend, "checked") != NULL;
	printf("backend %s\n", backend);
	g_expected = (DWORD *)malloc(640 * 480 * 4);
	g_shown = (DWORD *)malloc(640 * 480 * 4);
	g_read = (unsigned char *)malloc(640 * 480 * 4);
	for (DWORD i = 0; i < 640 * 480; i++)
		g_expected[i] = g_shown[i] = 0;
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &g_back);
	D3DDevice_GetDepthStencilSurface(&g_depth);
	D3DDevice_SetRenderTarget(g_back, g_depth);
	set_viewport(0, 0, 640, 480);

	no_program_yet();
	use_game_program();
	set_window_registers(640, 480);

	first_frame();
	second_frame();
	third_frame();
	fourth_frame();
	fifth_frame();
	sixth_frame();
	seventh_frame();
	totals_and_release();
	test_window_line();
	printf("done %d failures\n", test_failures);
	return test_end();
}
