/* port/graphics/draw_test.cpp: seven frames that test drawing through
   immediate calls, the push buffer and vertex streams. Most draws use
   the game's built-in vertex program and render_view_set_constants's
   window registers. test.py copies the program from the game's source.

   Start at main at the end of the file. It sets up the device and calls
   first_frame through seventh_frame in order. test.py runs the test on
   the software rasterizer, on Vulkan and with both drawing each frame
   for comparison.

   Frames 1 to 4 test primitive coverage, color masks, clipping and writes
   through a lock. The test keeps its own copy of the expected pixels.
   test.py also checks the file of frame 4 against that copy.

   Frame 5 has triangles at arbitrary positions with flat and interpolated
   colors. There is no expected picture. Use "drawn 5 <checksum>" to
   compare the back buffer across runs. The "frame 5" line comes from
   the test's copy, which contains only the clear color for this frame.

   Frame 6 mixes device calls with words the game writes into the push buffer.
   Frame 7 tests vertex streams with and without indices, then a vertex
   program that needs a paired scalar result in temporary 1. */

#include "test_scenes.h"
#include "game_program.h"   /* g_vertex_shader_builtin_code's words as game_program (test.py) */

static void *g_device;
static D3DSurface *g_back;
static D3DSurface *g_depth;
static DWORD const g_width = 640, g_height = 480;
static DWORD const g_frame_pixels = g_width * g_height;
static unsigned const g_frame_bytes = g_frame_pixels * sizeof(DWORD);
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
	D3DDevice_Clear(0, NULL, CLEAR_COLOR, color, 1.0f, 0);
	expect_rectangle(x, y, x + width, y + height, 0xffffffffu, color);
}

static void vertex(float x, float y, DWORD color, bool whole_vertex = true)
{
	D3DDevice_SetVertexDataColor(TEST_COLOR_INPUT, color);
	send_position(whole_vertex ? D3DVSDE_VERTEX : D3DVSDE_POSITION, x, y);
}

/* a rectangle as a list of quads, corner after corner, as the game gives the quad
   it measures a water plane by (render_queue.cpp, submit_quad_vertices) */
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
		(unsigned long)checksum((unsigned char const *)g_expected, g_frame_bytes));
	DWORD *shown = g_shown;
	g_shown = g_expected;
	g_expected = shown;
}

/* ---- the comparisons ---- */

/* Read the back buffer into g_read and return true if the entire frame fits and is read.
   The read falls back to memory if Vulkan cannot supply the frame. */
static bool read_backend_frame(void)
{
	return port_backend_read_back_buffer(g_read, g_frame_bytes) == g_frame_bytes;
}

static bool backend_holds_expected(void)
{
	if (!read_backend_frame())
		return false;
	for (DWORD i = 0; i < g_frame_pixels; i++)
		if (((DWORD const *)g_read)[i] != g_expected[i])
		{
			printf("at %lu, %lu: %08lx, not %08lx\n", (unsigned long)(i % g_width), (unsigned long)(i / g_width),
				(unsigned long)((DWORD const *)g_read)[i], (unsigned long)g_expected[i]);
			return false;
		}
	return true;
}

/* Checks 48 random lines against the coverage rule of port_line_triangles, each in an 80 x 80 pixel square.
   Endpoints are in sixteenths of a pixel and widths in eighths. A covered pixel's center lies between the
   perpendiculars through the endpoints and within half the effective width of the line. For the longer and
   shorter axis spans, that width is width * (long + short / 2) / length.
   The rasterizer rounds corners to 1/256 of a pixel. Within 1/64 of a pixel
   of any edge, the test copies the drawn pixel into the expected frame
   without checking its value.

   In the pixel loop, u and v are the offset of the pixel's center from the line's first end, in sixteenths.
   off is the center's distance from the line, along its distance from that end in the line's direction, and
   side half the effective width. These three are multiplied by the line's length. */
static void lines_by_rule(void)
{
	static struct { long x[2], y[2], eighths; } lines[48];
	unsigned long wrong = 0, wanted = 0, near_side = 0;
	DWORD seed = 0x1b873593u, lines_width, cull_mode;
	clear_viewport(0, 0, g_width, g_height, 0xff000000);
	D3DDevice_GetRenderState(D3DRS_LINEWIDTH, &lines_width);
	D3DDevice_GetRenderState(D3DRS_CULLMODE, &cull_mode);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, D3DCULL_CCW);
	for (int i = 0; i < 48; i++)
	{
		long part[5];
		for (int k = 0; k < 5; k++)
			part[k] = (long)next_24_bits(seed);
		lines[i].x[0] = (i % 8 * 80 + 8) * 16 + part[0] % 1024;
		lines[i].y[0] = (i / 8 * 80 + 8) * 16 + part[1] % 1024;
		lines[i].x[1] = (i % 8 * 80 + 8) * 16 + part[2] % 1024;
		lines[i].y[1] = (i / 8 * 80 + 8) * 16 + part[3] % 1024;
		lines[i].eighths = i < 16 ? 8 : 1 + part[4] % 64;
		float width = (float)lines[i].eighths / 8.0f;
		D3DDevice_SetRenderState(D3DRS_LINEWIDTH, *(DWORD *)&width);
		D3DDevice_Begin(D3DPT_LINELIST);
		/* Subtract 1/2 pixel for the program's offset and add 1/32 so
		   rounding down to a sixteenth gives the intended endpoint. */
		for (int k = 0; k < 2; k++)
			vertex((float)lines[i].x[k] / 16.0f - 0.46875f, (float)lines[i].y[k] / 16.0f - 0.46875f, 0xff80ff40);
		D3DDevice_End();
	}
	D3DDevice_SetRenderState(D3DRS_LINEWIDTH, lines_width);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, cull_mode);
	bool const read = read_backend_frame();
	for (int i = 0; read && i < 48; i++)
	{
		double dx = (double)(lines[i].x[1] - lines[i].x[0]), dy = (double)(lines[i].y[1] - lines[i].y[0]);
		double across = dx < 0 ? -dx : dx, down = dy < 0 ? -dy : dy,
			square = dx * dx + dy * dy, length = __builtin_sqrt(square);
		double side = (double)lines[i].eighths * (across > down ? across + down / 2 : down + across / 2);
		for (long y = i / 8 * 80; y < i / 8 * 80 + 80; y++)
			for (long x = i % 8 * 80; x < i % 8 * 80 + 80; x++)
			{
				double u = (double)(x * 16 + 8 - lines[i].x[0]), v = (double)(y * 16 + 8 - lines[i].y[0]);
				double off = dx * v - dy * u, along = dx * u + dy * v;
				DWORD drawn = ((DWORD const *)g_read)[y * g_width + x], *expected = &g_expected[y * g_width + x];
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

/* Return true if the locked pixels match the expected frame, ignoring row padding. */
static bool surface_matches(D3DSurface *surface, DWORD const *expected)
{
	D3DLOCKED_RECT locked;
	bool same = true;
	D3DSurface_LockRect(surface, &locked, NULL, 0);
	for (DWORD y = 0; y < g_height && same; y++)
		same = memcmp((BYTE *)locked.pBits + y * locked.Pitch, expected + y * g_width, g_width * 4) == 0;
	D3DSurface_UnlockRect(surface);
	return same;
}

/* Returns true if the locked front buffer matches the expected copy of the
   last frame presented. Returns false if the front buffer is unavailable.
   Unless the backend check is on, the lock first brings any newer pixels
   from the backend into memory. */
static bool shown_holds_expected(void)
{
	D3DSurface *front = NULL;
	D3DDevice_GetBackBuffer(-1, D3DBACKBUFFER_TYPE_MONO, &front);
	if (!front)
		return false;
	bool const same = surface_matches(front, g_shown);
	D3DResource_Release(front);
	return same;
}

/* The ten counts of port_backend_draw_counts in its order, as read_draw_counts has them filled in as an array.
   runs counts the vertices through the vertex stage, faults the operations that stage did not know. */
struct draw_counts
{
	unsigned long software, backend, undrawn, triangles, pixels, runs, faults;
	unsigned long frames_one_step_off, push_words_read, push_words_skipped;
};

static draw_counts read_draw_counts(void)
{
	draw_counts c;
	port_backend_draw_counts((unsigned long *)&c);
	return c;
}

/* Returns true if exactly `draws` draw calls were drawn since `before` was read and none was counted as not drawn.
   With the backend on its own count is taken, else the software path's. */
static bool draws_made(draw_counts const &before, unsigned long draws)
{
	draw_counts const after = read_draw_counts();
	return after.undrawn == before.undrawn &&
		(g_drawing ? after.backend == before.backend + draws : after.software == before.software + draws);
}

/* vertex_shader_build_inputs's attribute table: 16 entries of 16 bytes (stream, offset, format, two flags) */
static port_attribute_entry g_attributes[PORT_VERTEX_REGISTERS];
static_assert(sizeof(port_attribute_entry) == 16, "The device reads 16 bytes per vertex attribute");

/* Pack the component count above the four-bit type as vertex_element_get_device_type does. */
static constexpr LONG attribute_format(LONG components, LONG type)
{
	return (components << 4) | type;
}

/* Read four floats for position, then a color word. The other registers have no components. */
static void attributes_place_and_color(void)
{
	memset(g_attributes, 0, sizeof(g_attributes));
	for (int i = 0; i < PORT_VERTEX_REGISTERS; i++)
		g_attributes[i].format = ATTRIBUTE_EMPTY;
	g_attributes[0].format = ATTRIBUTE_FLOAT4;
	g_attributes[TEST_COLOR_INPUT].format = ATTRIBUTE_PACKED_COLOR;
	g_attributes[TEST_COLOR_INPUT].offset = 16;
}

/* Returns the device's push pointer, with room before the limit, as the game's own writers take it.
   After writing, push_end stores the pointer past the last word. It does not write a primitive's end word. */
static DWORD *push_space(void)
{
	struct port_device_words const *device = (struct port_device_words const *)D3D__pDevice;
	DWORD *push = PORT_LOAD(DWORD *, device->push);
	return push >= PORT_LOAD(DWORD *, device->push_limit) ? D3DDevice_MakeSpace() : push;
}

static void push_end(DWORD *push)
{
	struct port_device_words *device = (struct port_device_words *)D3D__pDevice;
	device->push = PORT_STORE(push);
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
	float place[4];
	window_position(corner[0], corner[1], place);
	memcpy(push, place, sizeof(place));
	return push + 4;
}

static DWORD triangle_seed = 20261212;

static DWORD next_random(DWORD below)
{
	return next_24_bits(triangle_seed) % below;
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
	/* Draw neighbors along the right and bottom edges. The final colors
	   reveal gaps and wrong colors. A later write can hide an earlier one. */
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
	D3DPRIMITIVETYPE const QUAD_STRIP = (D3DPRIMITIVETYPE)9;
	draw_counts before = read_draw_counts();
	D3DDevice_Begin(QUAD_STRIP);
	vertex(520, 50, 0xff203040);
	vertex(560, 50, 0xff203040);
	vertex(520, 90, 0xff203040);
	vertex(560, 90, 0xff203040);
	D3DDevice_End();
	expect_rectangle(520, 50, 560, 90, 0xffffffffu, 0xff203040);
	D3DDevice_Begin(QUAD_STRIP);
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

/* the position register (0) ends a vertex as the whole vertex (-1) does; the color as four bytes is the color
   word */
static void register_0_and_bytes(void)
{
	D3DDevice_Begin(D3DPT_QUADLIST);
	vertex(460, 50, 0, false);
	vertex(500, 50, 0, false);
	D3DDevice_End();
	D3DDevice_Begin(D3DPT_QUADLIST);
	static float const corners[4][2] = { { 460, 50 }, { 500, 50 }, { 500, 90 }, { 460, 90 } };
	for (int i = 0; i < 4; i++)
	{
		D3DDevice_SetVertexData4ub(TEST_COLOR_INPUT, 0x12, 0x34, 0x56, 0xff);
		send_position(D3DVSDE_POSITION, corners[i][0], corners[i][1]);
	}
	D3DDevice_End();
	expect_rectangle(460, 50, 500, 90, 0xffffffffu, 0xff123456);
	TEST_CHECK("draw", "register 0 ends a vertex; four bytes in register 9 are red, green, blue and alpha; "
		"a quad of two vertices draws nothing", backend_holds_expected());
}

/* frame 1: rectangles on whole pixels drawn with quads and triangles */
static void first_frame(void)
{
	clear_viewport(0, 0, g_width, g_height, 0xff000000);
	quads_on_whole_pixels();
	triangle_kinds();
	strips_of_quads();
	register_0_and_bytes();
	present();
	TEST_CHECK("draw", "the first frame, byte for byte", shown_holds_expected());
}

/* The device takes one enable bit in each byte of the color word. */
enum { WRITE_BLUE = 1, WRITE_GREEN = 1 << 8, WRITE_RED = 1 << 16, WRITE_ALPHA = 1 << 24 };

/* the write mask, over the second frame */
static void write_mask(void)
{
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_RED | WRITE_GREEN | WRITE_BLUE);
	quad(100, 200, 200, 260, 0x11223344);
	expect_rectangle(100, 200, 200, 260, 0x00ffffffu, 0x11223344);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALPHA | WRITE_BLUE);
	quad(150, 230, 250, 280, 0xaabbccdd);
	expect_rectangle(150, 230, 250, 280, 0xff0000ffu, 0xaabbccdd);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
	TEST_CHECK("draw", "the write mask (0x10101 the colors without the alpha, one bit per byte) keeps the other bytes",
		backend_holds_expected());
}

/* the viewport cuts the draw, as it does the clear */
static void viewport_and_edges(void)
{
	set_viewport(300, 200, 100, 50);
	quad(280, 180, 420, 270, 0xff00ffff);
	expect_rectangle(300, 200, 400, 250, 0xffffffffu, 0xff00ffff);
	set_viewport(0, 0, g_width, g_height);
	/* past the target's edges */
	quad(600, 440, 700, 520, 0xffff00ff);
	expect_rectangle(600, 440, g_width, g_height, 0xffffffffu, 0xffff00ff);
	quad(-50, -30, 20, 10, 0xff0000ff);
	expect_rectangle(0, 0, 20, 10, 0xffffffffu, 0xff0000ff);
	TEST_CHECK("draw", "the viewport and the target's edges cut a draw", backend_holds_expected());
}

/* lines (immediate_primitive_begin's debug lines, the weather's streaks): each a rectangle about the line,
   whichever way it goes and whatever the cull mode. The game's program puts whole coordinates at pixels' centers,
   and a center right on the rectangle's left side is not drawn, on its right side it is (above and below: the top
   is, the bottom is not), so a line across from 10 to 100 has the columns 11 to 100 */
static void lines(void)
{
	draw_counts before = read_draw_counts();
	DWORD cull_mode;
	D3DDevice_GetRenderState(D3DRS_CULLMODE, &cull_mode);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, D3DCULL_CCW);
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
	TEST_CHECK("draw", "lines two pixels wide whose sides lie on pixels' centers: the right side's column and not the "
		"left's, the top's row and not the bottom's", backend_holds_expected());
	width = 1.0f;
	D3DDevice_SetRenderState(D3DRS_LINEWIDTH, *(DWORD *)&width);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, cull_mode);
	TEST_CHECK("draw", "the five line draws drawn, none counted as not drawn (the drawing backend's, or the memory's)",
		draws_made(before, 5));
}

/* The first two lines round to 8 and 9 eighths. Both start at row 100,
   but only the second covers row 101. Add 1/32 pixel to allow for vertex
   rounding before the ends snap down to sixteenths. */
static void line_widths(void)
{
	DWORD const color = 0xff60a0ff;
	DWORD saved;
	D3DDevice_GetRenderState(D3DRS_LINEWIDTH, &saved);
	float const widths[] = { 1.03125f, 1.0625f, 100.0f, 0.0f };
	float const rows[] = { 100.5f, 100.5625f, 100.0f, 100.5f };
	int const left[] = { 360, 440, 520, 240 };
	for (int i = 0; i < 4; i++)
	{
		DWORD bits;
		memcpy(&bits, &widths[i], sizeof(bits));
		D3DDevice_SetRenderState(D3DRS_LINEWIDTH, bits);
		D3DDevice_Begin(i == 1 ? D3DPT_LINESTRIP : D3DPT_LINELIST);
		vertex(left[i], rows[i] + 0.03125f, color);
		vertex(left[i] + 64, rows[i] + 0.03125f, color);
		D3DDevice_End();
	}
	D3DDevice_SetRenderState(D3DRS_LINEWIDTH, saved);
	expect_rectangle(361, 100, 425, 101, 0xffffffffu, color);
	expect_rectangle(441, 100, 505, 102, 0xffffffffu, color);
	expect_rectangle(521, 69, 585, 132, 0xffffffffu, color);
	TEST_CHECK("draw", "line widths round to eighths up to 511, and zero draws nothing", backend_holds_expected());
}

/* a program of the test's own that writes the point size output (6) from input 3, the color from input 9 and the
   position from input 0 as it is (already in the window, a pixel's center at its half), in the fields graphics_program.c
   decodes */
static void load_point_size_program(void)
{
	static DWORD sized[1 + 3 * 4];
	sized[0] = 3u << 16;
	own_program_move(sized + 1, TEST_COLOR_INPUT, 3);
	own_program_move(sized + 5, 3, 6);
	own_program_move(sized + 9, 0, 0);
	sized[9 + 3] |= 1u;  /* last instruction */
	load_and_select_program(sized);
}

/* Send one point to the point size program. Give its position in window
   coordinates and its size in pixels. Pixel centers lie at half integers. */
static void sized_point(float x, float y, float size, DWORD color)
{
	D3DDevice_SetVertexDataColor(TEST_COLOR_INPUT, color);
	D3DDevice_SetVertexData4f(3, size, 0.0f, 0.0f, 1.0f);
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, x, y, 0.5f, 1.0f);
}

/* a size above the console's largest (63.875 pixels, the 511 eighths its point size word holds) is drawn at the
   largest: 63 pixels square around a pixel's center, for 100 pixels as for 100,000 (the weather's program gives a flake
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

/* Checks the width and height of points centered at a pixel corner against
   public pictures of the console's points. A point includes pixel centers
   on its edges. A one-pixel point excludes those on its right and bottom edges. */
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
   point size, so one pixel each, the one whose center the point holds */
static void points(void)
{
	draw_counts const before = read_draw_counts();
	DWORD cull_mode;
	D3DDevice_GetRenderState(D3DRS_CULLMODE, &cull_mode);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, D3DCULL_CCW);
	D3DDevice_Begin(D3DPT_POINTLIST);
	vertex(10, 400, 0xff10e0e0);
	vertex(20, 401, 0xff10e0e0);
	vertex(30.4f, 402.3f, 0xff10e0e0);
	D3DDevice_End();
	expect_rectangle(10, 400, 11, 401, 0xffffffffu, 0xff10e0e0);
	expect_rectangle(20, 401, 21, 402, 0xffffffffu, 0xff10e0e0);
	expect_rectangle(30, 402, 31, 403, 0xffffffffu, 0xff10e0e0);
	TEST_CHECK("draw", "points with no point size from the program: one pixel each, the one whose center the point "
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
	load_and_select_program(game_program);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, cull_mode);
}

/* frame 2: the write mask, the viewport, the target's edges, lines and points */
static void second_frame(void)
{
	write_mask();
	viewport_and_edges();
	lines();
	points();
	line_widths();
	present();
	TEST_CHECK("draw", "the second frame, byte for byte", shown_holds_expected());
}

/* Frame 3 checks that a lock exposes the first frame's pixels and that a
   later draw preserves the game's writes outside the quad. Then lines_by_rule
   clears the back buffer and checks line coverage. The test presents the lines. */
static void third_frame(void)
{
	TEST_CHECK("draw", "the back buffer's memory holds what was drawn into it (since the flip, the first frame's), "
		"through a lock", surface_matches(g_back, g_expected));
	D3DLOCKED_RECT locked;
	D3DSurface_LockRect(g_back, &locked, NULL, 0);
	for (DWORD y = 300; y < 340; y++)
		for (DWORD x = 0; x < g_width; x++)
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

/* frame 4 (the frame file): a grid of 192 quads of 40 x 40 with corners on whole pixels and a color each, over a
   clear */
static void fourth_frame(void)
{
	clear_viewport(0, 0, g_width, g_height, 0xff202020);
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
	   before the present, where the earlier frames have one). For a numbered
	   capture port_frame_file waits for the queued draws itself. A periodic
	   capture can queue the copy instead. Read the frame after the present
	   through the front buffer. */
	present();
	TEST_CHECK("draw", "the fourth frame: 192 quads on whole pixels, byte for byte (read after the present, "
		"from the front buffer)", shown_holds_expected());
}

/* Checks that no pixel along a shared edge of the fan is drawn twice.
   Neighboring triangles write different RGB channels, so two nonzero channels reveal an overlap. */
static void fan_drawn_once(void)
{
	bool none_twice = true;
	DWORD const masks[3] = { WRITE_RED, WRITE_GREEN, WRITE_BLUE };
	float center_x = 160.37f, center_y = 120.81f;
	for (int i = 0; i < 12; i++)
	{
		static float const ring[13][2] = {
			{ 100, 120 }, { 108.5f, 90.25f }, { 130, 68.125f }, { 160, 60 }, { 190.75f, 68 }, { 212, 90 },
			{ 220, 120.5f }, { 212.0625f, 150 }, { 190, 172.33f }, { 160, 180 }, { 130.2f, 172 }, { 108, 150 },
			{ 100, 120 } };
		D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, masks[i % 3] | WRITE_ALPHA);
		D3DDevice_Begin(D3DPT_TRIANGLELIST);
		vertex(center_x, center_y, 0xffffffff);
		vertex(ring[i][0], ring[i][1], 0xffffffff);
		vertex(ring[i + 1][0], ring[i + 1][1], 0xffffffff);
		D3DDevice_End();
	}
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
	unsigned long covered = 0;
	if (read_backend_frame())
		for (DWORD i = 0; i < g_frame_pixels; i++)
		{
			DWORD word = ((DWORD *)g_read)[i];
			int channels = ((word >> 16) & 0xff ? 1 : 0) + ((word >> 8) & 0xff ? 1 : 0) + (word & 0xff ? 1 : 0);
			if (channels > 1)
				none_twice = false;
			if (channels)
				covered++;
		}
	/* the polygon's area is about 10,800 pixels */
	TEST_CHECK("draw", "a fan of 12 triangles around a center between pixels: no pixel drawn twice",
		none_twice && covered > 10300 && covered < 11300);
}

/* Draws triangles with corners anywhere and checks that the vertex stage knew every operation of the program.
   test.py compares the picture across the runs. */
static void triangles_anywhere(void)
{
	/* 300 triangles anywhere, flat colors */
	for (int i = 0; i < 300; i++)
	{
		DWORD color = 0xff000000u | next_24_bits(triangle_seed);
		D3DDevice_Begin(D3DPT_TRIANGLELIST);
		for (int k = 0; k < 3; k++)
			vertex(240.0f + (float)next_random(400 * 256) / 256.0f + (float)next_random(1000) / 1000000.0f,
				(float)next_random(g_height * 16) / 16.0f, color);
		D3DDevice_End();
	}
	/* weighed colors: a quad with four corner colors, and fans */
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
				0xff000000u | next_24_bits(triangle_seed));
		D3DDevice_End();
	}
	draw_counts counts = read_draw_counts();
	TEST_CHECK("draw", "every vertex ran through the program with no operation it did not know", counts.faults == 0);
}

/* Compares the pixels from read_backend_frame byte for byte with the locked back buffer before Swap changes it.
   With the Vulkan check on, the lock gives the software rasterizer's frame.
   If Vulkan cannot supply the frame, the comparison reads both copies from memory. */
static void memory_holds_the_draws(void)
{
	unsigned long apart = 0;
	int most = 0;
	if (read_backend_frame())
	{
		printf("drawn %d %08lx\n", g_frames + 1, (unsigned long)checksum(g_read, g_frame_bytes));
		D3DLOCKED_RECT locked;
		D3DSurface_LockRect(g_back, &locked, NULL, 0);
		for (DWORD y = 0; y < g_height; y++)
			for (DWORD x = 0; x < g_width; x++)
			{
				DWORD const locked_pixel = ((DWORD *)((BYTE *)locked.pBits + y * locked.Pitch))[x];
				DWORD const backend_pixel = ((DWORD *)g_read)[y * g_width + x];
				if (locked_pixel == backend_pixel)
					continue;
				apart++;
				for (int shift = 0; shift < 32; shift += 8)
				{
					int d = (int)((locked_pixel >> shift) & 0xff) - (int)((backend_pixel >> shift) & 0xff);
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
	/* with the check on, the backend's pixel stage weighs the colors in the
	   software path's steps, so the two frames are the same, byte for byte */
	TEST_CHECK("draw", "the back buffer's memory holds the frame the backend drew, through a lock (with the check: "
		"the software rasterizer's frame, the same)",
		apart == 0);
}

/* frame 5: triangles with whole and fractional pixel coordinates, flat and weighed
   colors. No expected copy. test.py compares the frame across the runs. */
static void fifth_frame(void)
{
	clear_viewport(0, 0, g_width, g_height, 0xff000000);
	fan_drawn_once();
	triangles_anywhere();
	memory_holds_the_draws();
	present();
}

/* Push methods for a vertex register, spaced by the size of one attribute. */
enum { PUSH_VERTEX_4UB = 0x1940, PUSH_VERTEX_4F = 0x1a00 };

/* immediate_draw_line_strip's form: the primitive begun by a call, its color written through the device's pointer
   (register 9 as four bytes, red the lowest), its corners given by calls; the register held another color before, and
   words written after the last corner change it once more before the end */
static void push_color_between_calls(void)
{
	D3DDevice_SetVertexData4f(TEST_COLOR_INPUT, 1.0f, 0.0f, 1.0f, 1.0f);
	D3DDevice_Begin(D3DPT_QUADLIST);
	DWORD const vertex_color_command = D3DPUSH_ENCODE(PUSH_VERTEX_4UB + TEST_COLOR_INPUT * 4, 1);
	push_word(vertex_color_command, 0xff30a050);
	static float const corners[4][2] = { { 440, 300 }, { 520, 300 }, { 520, 360 }, { 440, 360 } };
	for (int i = 0; i < 4; i++)
		send_position(D3DVSDE_POSITION, corners[i][0], corners[i][1]);
	push_word(vertex_color_command, 0xffffffff);
	D3DDevice_End();
	expect_rectangle(440, 300, 520, 360, 0xffffffffu, 0xff50a030);
	TEST_CHECK("draw", "immediate_draw_line_strip's words (a color written into the push buffer inside a primitive given by "
		"calls) color the vertices given after them", backend_holds_expected());
}

/* push_buffer_draw_vertices: a quad list of two rectangles in one block */
static void push_two_quads(void)
{
	static float const corners[8][2] = {
		{ 40, 40 }, { 140, 40 }, { 140, 100 }, { 40, 100 },
		{ 140, 40 }, { 200, 40 }, { 200, 100 }, { 140, 100 } };
	DWORD const colors[2] = { 0xff4488cc, 0xffcc8844 };
	enum
	{
		WORDS_PER_VERTEX = 4 + 1,         /* position and packed color */
		PUSH_OVERHEAD_WORDS = 2 + 1 + 2   /* begin, array header and end */
	};
	DWORD const words = 8 * WORDS_PER_VERTEX;
	DWORD *push = D3DDevice_BeginPush(words + PUSH_OVERHEAD_WORDS);
	*push++ = D3DPUSH_ENCODE(D3DPUSH_SET_BEGIN_END, 1);
	*push++ = D3DPT_QUADLIST;   /* g_push_buffer_primitive_code_table[3] */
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

/* Like effect_sprite_draw_quad, push a constant color and inline corners. Here they form a triangle strip.
   The end word goes through the device's pointer too and runs at the next device call. */
static void push_constant_color(void)
{
	static float const strip[4][2] = { { 300, 300 }, { 380, 300 }, { 300, 360 }, { 380, 360 } };
	float const color[4] = { 0.2f, 0.6f, 1.0f, 1.0f };
	DWORD *push = push_space();
	*push++ = D3DPUSH_ENCODE(D3DPUSH_SET_BEGIN_END, 1);
	*push++ = D3DPT_TRIANGLESTRIP;   /* g_push_buffer_primitive_code_table[4] */
	*push++ = D3DPUSH_ENCODE(PUSH_VERTEX_4F + TEST_COLOR_INPUT * 16, 4);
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
	clear_viewport(0, 0, g_width, g_height, 0xff000000);
	push_color_between_calls();
	attributes_place_and_color();
	D3DDevice_SelectVertexShaderDirect((D3DVERTEXATTRIBUTEFORMAT *)g_attributes, 0);
	draw_counts const before = read_draw_counts();
	push_two_quads();
	g_attributes[TEST_COLOR_INPUT].format = ATTRIBUTE_EMPTY;
	D3DDevice_SelectVertexShaderDirect((D3DVERTEXATTRIBUTEFORMAT *)g_attributes, 0);
	push_constant_color();
	present();
	TEST_CHECK("draw", "effect_sprite_draw_quad's constant color and inline positions, immediate_primitive_end's end word: drawn by the "
		"frame's end", shown_holds_expected());
	draw_counts const after = read_draw_counts();
	TEST_CHECK("draw", "the push words were all read and run (none passed over), 12 vertices",
		after.push_words_read > before.push_words_read && after.push_words_skipped == before.push_words_skipped &&
		after.runs == before.runs + 12);
	printf("push words read %lu passed over %lu\n", after.push_words_read, after.push_words_skipped);
}

/* ---- frame 7: draws from vertex streams ---- */

static DWORD const g_quad_color = 0xff20c040, g_strip_color = 0xffe0a020, g_list_color = 0xff4060f0;
static D3DResource g_stream_header;
/* s_shader_cache's streams (vertex_stream_add): buffer, stride, offset */
static DWORD g_streams[2][PORT_STREAM_WORDS];

/* the vertices in a block of the console's memory: 16 of 20 bytes (the place, four floats, then a color word), and in
   stream 1 a single 4-byte gap followed by consecutive color words */
static void make_streams(void)
{
	struct stream_vertex { float place[4]; DWORD color; };
	stream_vertex *vertices = (stream_vertex *)port_video_alloc(PORT_VIDEO_PAGE, PORT_VIDEO_PAGE);
	DWORD *colors = (DWORD *)(vertices + 16);
	static float const corners[16][2] = {
		{ 20, 20 }, { 60, 20 }, { 60, 60 }, { 20, 60 },          /* 0-3: not drawn */
		{ 100, 120 }, { 220, 120 }, { 220, 200 }, { 100, 200 },  /* 4-7: a quad */
		{ 300, 120 }, { 420, 120 }, { 300, 220 }, { 420, 220 },  /* 8-11: a strip's corners */
		{ 480, 300 }, { 600, 300 }, { 600, 400 }, { 480, 400 } };/* 12-15: a list through indices */
	for (int i = 0; i < 16; i++)
	{
		window_position(corners[i][0], corners[i][1], vertices[i].place);
		vertices[i].color = i < 4 ? 0xffffffff : i < 8 ? g_quad_color : i < 12 ? g_strip_color : 0xff808080;
		colors[1 + i] = g_list_color;
	}
	/* decal_vertex_cache_initialize's header: the data word is the physical address */
	g_stream_header.Common = 1;
	g_stream_header.Data = (DWORD)port_video_physical(vertices);
	g_stream_header.Lock = 0;
	g_streams[0][PORT_STREAM_BUFFER] = g_streams[1][PORT_STREAM_BUFFER] = (DWORD)&g_stream_header;
	g_streams[0][PORT_STREAM_STRIDE] = sizeof(stream_vertex);
	g_streams[0][PORT_STREAM_OFFSET] = 0;
	g_streams[1][PORT_STREAM_STRIDE] = sizeof(DWORD);
	g_streams[1][PORT_STREAM_OFFSET] = 16 * sizeof(stream_vertex) + sizeof(DWORD);
}

/* Draws indexed triangles with positions from one stream and colors from another.
   Registers the program ignores let the stream plan's check compare reads of the same bytes
   in several formats with reads one vertex at a time, without changing the picture. */
static void draw_two_streams(void)
{
	static struct { LONG format, byte_offset; } const kinds[6] = {
		{ attribute_format(4, PORT_ATTRIBUTE_SIGNED), 12 },
		{ attribute_format(3, PORT_ATTRIBUTE_SHORTS), 2 },
		{ attribute_format(2, PORT_ATTRIBUTE_BYTES), 5 },
		{ attribute_format(1, PORT_ATTRIBUTE_PACKED), 16 },
		{ attribute_format(1, PORT_ATTRIBUTE_SIGNED), 18 },
		{ attribute_format(3, PORT_ATTRIBUTE_BYTES), 9 }
	};
	static WORD const list[6] = { 0, 1, 2, 0, 2, 3 };
	g_attributes[TEST_COLOR_INPUT].stream = 1;
	g_attributes[TEST_COLOR_INPUT].offset = 0;
	for (int i = 0; i < 6; i++)
	{
		g_attributes[10 + i].format = kinds[i].format;
		g_attributes[10 + i].offset = kinds[i].byte_offset;
	}
	D3DDevice_SetVertexShaderInputDirect((D3DVERTEXATTRIBUTEFORMAT *)g_attributes, 2, (D3DSTREAM_INPUT *)g_streams);
	/* Add the base of 12 once to each index. The six indices select vertices
	   12, 13, 14, 12, 14 and 15, so two vertices occur twice. */
	D3DDevice_SetIndices(NULL, 12);
	D3DDevice_DrawIndexedVertices(D3DPT_TRIANGLELIST, 6, list);
	D3DDevice_SetIndices(NULL, 0);
	expect_rectangle(480, 300, 600, 400, 0xffffffffu, g_list_color);
	for (int i = 10; i < PORT_VERTEX_REGISTERS; i++)
	{
		g_attributes[i].format = ATTRIBUTE_EMPTY;
		g_attributes[i].offset = 0;
	}
}

/* Draws a quad from a starting vertex, then an indexed strip and an indexed triangle list.
   The strip uses four different indices. The list's fourth and fifth indices repeat its
   first and third. The device normally reuses those two vertex results.
   HALO2_PORT_VERTEX_PLAN=check runs the reused vertices again and compares the results.
   HALO2_PORT_VERTEX_REUSE=0 runs every vertex and reuses no results. */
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

/* Tests where a paired scalar result goes when the vector operation writes only an output.
   The pairing sends the reciprocal of v0.w to temporary 1 regardless of the temporary named
   in the instruction. The last instruction reads it there to divide the position by w. */
static void draw_by_a_paired_result(void)
{
	static DWORD own[1 + 3 * 4];
	own[0] = 3u << 16;
	/* 0: move v9 to the color output (3) */
	own_program_move(own + 1, TEST_COLOR_INPUT, 3);
	/* Instruction fields as read by port_program_decode. Operand A is v0 in both multiplies. */
	enum
	{
		MULTIPLY = 2u << 21, CLAMPED_RECIPROCAL = 3u << 25,
		INPUT = 2, TEMPORARY = 1,
		INPUT_A = INPUT << 26, INPUT_B = INPUT << 11, INPUT_C = INPUT << 28,
		TEMPORARY_1_B = (TEMPORARY << 11) | (1u << 13),
		SCALAR_W = 1u << 16, OUTPUT_XY = 0xcu << 12, OUTPUT_XYZW = WRITE_XYZW << 12,
		OUTPUT_REGISTER = 1u << 11, LAST = 1
	};
	/* 4: write v0 * v0 to output 9's x and y. The paired reciprocal
	   of v0.w goes to temporary 1's w despite the encoded 10. */
	own[5 + 0] = 0;
	own[5 + 1] = CLAMPED_RECIPROCAL | MULTIPLY | SELECT_XYZW;
	own[5 + 2] = INPUT_A | INPUT_B | (SELECT_XYZW << 17) | (SELECT_WWWW << 2);
	own[5 + 3] = INPUT_C | (10u << 20) | SCALAR_W | OUTPUT_XY | OUTPUT_REGISTER | (9u << 3);
	/* 8: multiply v0 by temporary 1's w and write the position (output 0). */
	own[9 + 0] = 0;
	own[9 + 1] = MULTIPLY | SELECT_XYZW;
	own[9 + 2] = INPUT_A | TEMPORARY_1_B | (SELECT_WWWW << 17);
	own[9 + 3] = OUTPUT_XYZW | OUTPUT_REGISTER | LAST;
	load_and_select_program(own);
	DWORD const own_color = 0xffc040a0;
	static float const own_corners[4][2] = { { 480, 40 }, { 600, 40 }, { 600, 100 }, { 480, 100 } };
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
	{
		D3DDevice_SetVertexDataColor(TEST_COLOR_INPUT, own_color);
		D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, own_corners[i][0] * 4.0f, own_corners[i][1] * 4.0f, 2.0f, 4.0f);
	}
	D3DDevice_End();
	expect_rectangle(480, 40, 600, 100, 0xffffffffu, own_color);
	load_and_select_program(game_program);
}

/* a draw from a header whose data word cannot be the game's memory: not drawn */
static void draw_from_no_memory(void)
{
	static D3DResource empty;
	empty.Common = 1;
	g_streams[1][PORT_STREAM_BUFFER] = (DWORD)&empty;
	D3DDevice_SetVertexShaderInputDirect((D3DVERTEXATTRIBUTEFORMAT *)g_attributes, 2, (D3DSTREAM_INPUT *)g_streams);
	D3DDevice_DrawVertices(D3DPT_QUADLIST, 0, 4);
}

/* the counts of the vertex stage, which test.py compares across the runs */
static void print_vertex_counts(void)
{
	unsigned long four_runs = 0, four_lanes = 0, wide = 0, lanes = 0, planned = 0, plan_checked = 0, plan_different = 0;
	unsigned long row_blocks = 0, rows_checked = 0, rows_different = 0, code[6];
	/* the stream draws' and immediate draws' vertices run four at once */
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
	/* the blocks run by their program's own code; the programs made into code, found again, and refused; the blocks
	   compared by the check, and those that differed */
	port_program_code_counts(code);
	printf("vertex code %lu %lu %lu %lu %lu %lu\n", code[0], code[1], code[2], code[3], code[4], code[5]);
}

static void seventh_frame(void)
{
	unsigned long drawn[2], vertices_submitted[2], undrawn[2];
	clear_viewport(0, 0, g_width, g_height, 0xff000000);
	make_streams();
	attributes_place_and_color();
	port_stream_counts(&drawn[0], &vertices_submitted[0], &undrawn[0]);
	draw_streams();
	draw_by_a_paired_result();
	draw_from_no_memory();
	present();
	port_stream_counts(&drawn[1], &vertices_submitted[1], &undrawn[1]);
	/* The stream and paired-result checks describe different parts of the same presented frame. */
	bool const frame_matches = shown_holds_expected();
	TEST_CHECK("draw", "D3DDevice_DrawVertices and D3DDevice_DrawIndexedVertices read the vertices from the streams "
		"(the buffer word's data, the stride, the offset, the table's stream and place) and draw a quad from a "
		"first vertex, a strip and a list through indices", frame_matches);
	/* The count includes all six indices in the list, even when two reuse earlier results. */
	TEST_CHECK("draw", "three stream draws drawn (14 vertices read), the one whose buffer the device cannot read "
		"counted and not drawn", drawn[1] == drawn[0] + 3 && vertices_submitted[1] == vertices_submitted[0] + 14 &&
		undrawn[1] == undrawn[0] + 1);
	TEST_CHECK("draw", "a scalar result paired with a vector operation that writes only an output goes to "
		"temporary 1 (the test's own program places its quad through it)", frame_matches);
	printf("stream draws %lu vertices %lu undrawn %lu\n", drawn[1], vertices_submitted[1], undrawn[1]);
	print_vertex_counts();
}

/* Prints and checks the totals, then releases the device.
   PORT_BACKEND_FRAMES_DIFFERENT counts frames where at least one byte differs by more than one step. */
static void totals_and_release(void)
{
	draw_counts total = read_draw_counts();
	printf("draws software %lu backend %lu undrawn %lu triangles %lu pixels %lu vertices %lu faults %lu near %lu\n",
		total.software, total.backend, total.undrawn, total.triangles, total.pixels, total.runs, total.faults,
		total.frames_one_step_off);
	TEST_CHECK("draw", "the drawing backend drew the primitives (it is on), or the memory did (headless)",
		g_drawing ? total.backend > 300 && total.software == (g_checking ? total.backend : 0)
			: total.backend == 0 && total.software > 300 && total.pixels > 300000);
	unsigned long counts[PORT_BACKEND_COUNTS];
	port_backend_counts(counts);
	TEST_CHECK("draw", "with the check, every presented frame's image was compared with the memory: none differed",
		counts[PORT_BACKEND_FRAMES_CHECKED] == (g_checking ? (unsigned long)g_frames : 0) &&
		counts[PORT_BACKEND_FRAMES_DIFFERENT] == 0 && total.frames_one_step_off == 0);
	D3DResource_Release(g_back);
	D3DResource_Release(g_depth);
	D3DDevice_Release();
}

int main()
{
	D3DPRESENT_PARAMETERS parameters = present_parameters(g_width, g_height);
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
	g_expected = (DWORD *)malloc(g_frame_bytes);
	g_shown = (DWORD *)malloc(g_frame_bytes);
	g_read = (unsigned char *)malloc(g_frame_bytes);
	for (DWORD i = 0; i < g_frame_pixels; i++)
		g_expected[i] = g_shown[i] = 0;
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &g_back);
	D3DDevice_GetDepthStencilSurface(&g_depth);
	D3DDevice_SetRenderTarget(g_back, g_depth);
	set_viewport(0, 0, g_width, g_height);

	no_program_yet();
	load_and_select_program(game_program);
	set_window_registers(g_width, g_height);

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
