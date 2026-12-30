/* port/graphics/depth_test.cpp: passes that ask for an equal depth. The
   game draws a surface once with the depth written and then again, with
   other pixel programs, where the depth is equal (its light and texture
   passes). That holds only while every program, the clear and the copies
   from and to the game's memory make the same depth word of the same
   pixel, bit for bit. A card need not round a division as the processor
   does, nor two programs of one card alike, so no depth word may depend on
   a card's division.

   Start at main for the order of the checks. In drawn_then_equal, the
   first frame shows how many pixels the second pass must cover.
   Each scene checks its own result.
   - Draw slanted rectangles in white, writing depth. Redraw them in red
     with a final combiner, an alpha test and equal depth. Every white pixel
     must turn red. Repeat with less or equal, for z and w. Pass "layers"
     to run just these checks, which also apply to the lighter shaders.
   - Clear each cell to a different depth. A red rectangle at that depth
     must appear. A blue rectangle two steps away must disappear.
   - Repeat with the same depths written through a lock. Pass "equal" to
     stop here. The lighter path interpolates offset w at the corners
     and does not promise the exact per-pixel offset checked below.
   - Apply the game's decal offset of -200 to each pixel's w, with zero
     slope scale (decal_layer_set_render_state). Check the change in depth
     steps, allowing for rounding at 2^23. Run with and without a pixel
     program to exercise both software loops.

   picture_tests.py compares the color counts and depth checksums with
   the software run. It tests both Vulkan depth formats and simulates
   a rounding error in all exact fragment shaders or only those with an alpha test.
   It also checks the software loops four and eight pixels at a time. */

#include "test_scenes.h"

enum
{
	WIDTH = 640, HEIGHT = 480,
	CELLS_ACROSS = 8, CELLS_DOWN = 4, CELL_WIDTH = WIDTH / CELLS_ACROSS, CELL_HEIGHT = HEIGHT / CELLS_DOWN,
	CELLS = CELLS_ACROSS * CELLS_DOWN,
	RED_WIDTH = 64, RED_HEIGHT = 54
};
static unsigned long const RED_PIXELS = CELLS * RED_WIDTH * RED_HEIGHT;
static DWORD const WHITE = 0xffffffffu, RED = 0xffff0000u, BLUE = 0xff0000ffu, GROUND = 0xff203040u;

/* what the depth test compares (D3DRS_ZENABLE): z over w, or w itself */
enum { ON_Z = 1, ON_W = D3DZB_USEW };

/* Sends a colored vertex at window coordinates x and y with depth z or w.
   Since z is already in depth steps, it sends z*w to cancel the vertex program's
   division by w. ON_W uses w itself. */
static void vertex(float x, float y, float z, float w, DWORD color)
{
	set_colored_window_vertex(x, y, z * w, w, color);
}

struct corner
{
	float x, y, z, w;
};

/* a rectangle of four corners as two triangles */
static void rectangle(corner const c[4], DWORD color)
{
	static int const order[6] = { 0, 1, 2, 0, 2, 3 };
	D3DDevice_Begin(D3DPT_TRIANGLELIST);
	for (int i = 0; i < 6; i++)
		vertex(c[order[i]].x, c[order[i]].y, c[order[i]].z, c[order[i]].w, color);
	D3DDevice_End();
}

static DWORD picture[HEIGHT][WIDTH], words[HEIGHT][WIDTH];

struct counts
{
	unsigned long white, red, blue;
};

static counts count_picture(void)
{
	counts c = { 0, 0, 0 };
	for (int y = 0; y < HEIGHT; y++)
		for (int x = 0; x < WIDTH; x++)
		{
			DWORD const p = picture[y][x], r = p >> 16 & 255, g = p >> 8 & 255, b = p & 255;
			c.white += r > 200 && g > 200 && b > 200;
			c.red += r > 200 && g < 60 && b < 60;
			c.blue += b > 200 && r < 60 && g < 60;
		}
	return c;
}

/* the white pass: the depth written where it is less or equal; the pixel
   program of a draw with no alpha test */
static void white_pass(DWORD depth_mode)
{
	D3DDevice_SetRenderState(D3DRS_ZENABLE, depth_mode);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
}

/* Test depth without writing it. The alpha test changes the pixel program
   but lets every pixel through. */
static void equal_pass(DWORD depth_mode, DWORD comparison = D3DCMP_EQUAL)
{
	D3DDevice_SetRenderState(D3DRS_ZENABLE, depth_mode);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, comparison);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATER);
	D3DDevice_SetRenderState(D3DRS_ALPHAREF, 16);
}

enum { SLANTS = 12, MIN_SLANTED_PIXELS = 150000 };

/* Draw a grid of slanted rectangles. ON_Z keeps w at 1 and varies z
   from a base depth by the listed steps per pixel across and down.
   ON_W varies w from far to near down the rows, across them or both. */
static void slanted(DWORD depth_mode, DWORD color)
{
	static float const base[SLANTS] = { 16000000.0f, 13000000.5f, 12582912.0f, 9000000.25f, 7000000.0f, 6291456.0f,
		4100000.75f, 3000000.0f, 1500000.5f, 700000.0f, 90000.125f, 1200.0f };
	static float const along[SLANTS] = { 0.0f, 0.37f, -913.0f, 5.5f, 0.0f, 1731.25f,
		-0.61f, 44.0f, 0.0f, 3.0f, -17.5f, 0.11f };
	static float const down[SLANTS] = { 1.0f, 0.0f, 211.0f, -0.43f, 2999.0f, 0.0f,
		7.25f, -1203.5f, 0.31f, 0.0f, 29.0f, -0.07f };
	static float const far_w[SLANTS] = { 16700000.0f, 15000000.0f, 12600000.0f, 11000000.0f, 8400000.0f, 8000000.0f,
		6300000.0f, 4000000.0f, 2100000.0f, 900000.0f, 250000.0f, 30000.0f };
	static float const near_w[SLANTS] = { 12500000.0f, 9000000.0f, 8300000.0f, 5000000.0f, 4100000.0f, 2500000.0f,
		1000000.0f, 800000.0f, 300000.0f, 100000.0f, 20000.0f, 900.0f };
	for (int k = 0; k < SLANTS; k++)
	{
		float const left = 12.0f + (float)(k % 4) * 156.0f, top = 10.0f + (float)(k / 4) * 156.0f;
		float const right = left + 148.5f, bottom = top + 147.25f;
		corner c[4] = { { left, top, 0, 1 }, { right, top + 3.0f, 0, 1 },
			{ right - 2.0f, bottom, 0, 1 }, { left + 5.0f, bottom - 1.0f, 0, 1 } };
		for (int i = 0; i < 4; i++)
			if (depth_mode == ON_Z)
				c[i].z = base[k] + along[k] * (c[i].x - left) + down[k] * (c[i].y - top);
			else
			{
				/* a floor, a wall, or both ways: the far and the near w */
				float const s = (c[i].x - left) / (right - left), t = (c[i].y - top) / (bottom - top);
				float const part = k % 3 == 0 ? t : k % 3 == 1 ? s : 0.5f * (s + t);
				c[i].w = far_w[k] + (near_w[k] - far_w[k]) * part;
				c[i].z = 0.5f;
			}
		rectangle(c, color);
	}
}

/* the depth offset as the game sets it for what it lays on a surface: so
   many steps of the depth word, whatever the surface's slope (0: off) */
static void offset_on(float steps)
{
	DWORD word;
	memcpy(&word, &steps, sizeof(word));
	D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, steps != 0.0f);
	D3DDevice_SetRenderState(D3DRS_POLYGONOFFSETZOFFSET, word);
	D3DDevice_SetRenderState(D3DRS_POLYGONOFFSETZSLOPESCALE, 0);
}

/* How many drawn pixels moved by the requested steps, stayed put or moved by another amount. */
struct moves
{
	unsigned long moved, still, other;
};

enum { DECAL_OFFSET = -200 };
static DWORD plain[HEIGHT][WIDTH];

/* Compares the depth words drawn without the offset (plain) and with it (words)
   and counts the drawn pixels by how far they moved.
   At 2^23 the float spacing reaches one step. Rounding with d + 0.5f
   favors even words there, so crossing below 2^23 can change the result
   by one step. An untouched background pixel counts only if it changes. */
static moves count_moves(long steps)
{
	moves m = { 0, 0, 0 };
	for (int y = 0; y < HEIGHT; y++)
		for (int x = 0; x < WIDTH; x++)
		{
			long const before = (long)(plain[y][x] >> 8), after = (long)(words[y][x] >> 8), apart = after - before - steps;
			int const crosses = before >= 0x800000 && before + steps < 0x800000;
			if (before == 0xffffff)
				m.other += after != before;      /* nothing is drawn here */
			else if (after == before)
				m.still++;
			else if (apart == 0 || (crosses && (apart == 1 || apart == -1)))
				m.moved++;
			else
				m.other++;
		}
	return m;
}

/* Depths shared by the clear and lock tests. Above 2^23 use even words
   plus the maximum, 0xffffff. Lower values include pairs on either side
   of 0x600000 and 0x300000, and the first three words. */
static DWORD const cell_words[CELLS] = {
	0x800000, 0x900002, 0xa5a5a4, 0xbffffe, 0xc00000, 0xc00002, 0xd12346, 0xe00000,
	0xf0f0f0, 0xfffffe, 0xffffff, 0x400000, 0x48d159, 0x5fffff, 0x600001, 0x6abcde,
	0x7fffff, 0x200000, 0x2fffff, 0x300001, 0x3abcdf, 0x180000, 0x1c0001, 0x0c0001,
	0x0e1234, 0x012345, 0x01c000, 0x0000c0, 0x000007, 0x000002, 0x000001, 0x000000
};

/* Draw red at each cell's depth and blue two steps away. Neither draw writes depth. */
static void draw_equal_cells(void)
{
	equal_pass(ON_Z);
	for (int i = 0; i < CELLS; i++)
	{
		float const left = (float)(i % CELLS_ACROSS * CELL_WIDTH) + 6.0f, right = left + RED_WIDTH;
		float const top = (float)(i / CELLS_ACROSS * CELL_HEIGHT) + 6.0f, bottom = top + RED_HEIGHT;
		float const blue_top = bottom + 6.0f, blue_bottom = blue_top + 44.0f;
		float const z = (float)cell_words[i], other_z = z + (cell_words[i] >= 0x800000 ? -2.0f : 2.0f);
		corner const at[4] = { { left, top, z, 1 }, { right, top, z, 1 },
			{ right, bottom, z, 1 }, { left, bottom, z, 1 } };
		corner const away[4] = { { left, blue_top, other_z, 1 }, { right, blue_top, other_z, 1 },
			{ right, blue_bottom, other_z, 1 }, { left, blue_bottom, other_z, 1 } };
		rectangle(at, RED);
		rectangle(away, BLUE);
	}
}

/* a frame begun on the next back buffer */
static D3DSurface *begin_frame(D3DSurface *depth)
{
	D3DSurface *back = NULL;
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
	D3DDevice_SetRenderTarget(back, depth);
	set_viewport(0, 0, WIDTH, HEIGHT);
	D3DDevice_Clear(0, NULL, CLEAR_ALL, GROUND, 1.0f, 0);
	load_own_program(NULL, 0);
	set_window_constants(WIDTH, HEIGHT, 1.0f);
	return back;
}

/* Count the colors, swap and release the back buffer. */
static counts end_frame(D3DSurface *back)
{
	counts c;
	keep(back, picture[0], WIDTH, HEIGHT);
	c = count_picture();
	D3DDevice_Swap(0);
	D3DResource_Release(back);
	return c;
}

static D3DSurface *g_depth;

/* Draw the slanted rectangles in white and return the back buffer for the next pass or readback. */
static D3DSurface *begin_white_frame(DWORD mode)
{
	D3DSurface *back = begin_frame(g_depth);
	white_pass(mode);
	slanted(mode, WHITE);
	return back;
}

/* Draw the white base and red overlay, then return the white, red and blue
   pixel counts. The caller forces zero offset to test the comparison itself.
   As in play, there is no readback between layers to synchronize the draws. */
static counts redraw(DWORD mode, DWORD comparison)
{
	static D3DPIXELSHADERDEF program;
	D3DSurface *back = begin_white_frame(mode);
	equal_pass(mode, comparison);
	show_register(&program, 0, VERTEX_COLOR_REGISTER);
	slanted(mode, RED);
	D3DDevice_SetPixelShaderProgram(NULL);
	return end_frame(back);
}

static void drawn_then_equal(DWORD mode)
{
	char const *const name = mode == ON_Z ? "z" : "w";
	D3DSurface *back = begin_white_frame(mode);
	DWORD const sum = checksum(g_depth, WIDTH, HEIGHT);
	counts const alone = end_frame(back);
	float const before = port_pixel_layers_nearer_choose(0.0f);
	counts const equal = redraw(mode, D3DCMP_EQUAL);
	counts const less_equal = redraw(mode, D3DCMP_LESSEQUAL);
	port_pixel_layers_nearer_choose(before);
	printf("depth drawn on %s: %lu pixels white alone; with the equal pass %lu white left, %lu red; words %08lx\n", name,
		alone.white, equal.white, equal.red, (unsigned long)sum);
	printf("depth less or equal on %s: %lu white left, %lu red\n", name, less_equal.white, less_equal.red);
	TEST_CHECK("depth", mode == ON_Z ? "drawn on z, then equal and less or equal: every pixel drawn again" :
		"drawn on w, then equal and less or equal: every pixel drawn again",
		alone.white > MIN_SLANTED_PIXELS && equal.white == 0 && equal.red == alone.white &&
		less_equal.white == 0 && less_equal.red == alone.white);
}

/* Read back the cells and check that every red rectangle and no blue one passed. */
static void check_cell_colors(D3DSurface *back, char const *source, char const *check)
{
	counts const c = end_frame(back);
	printf("depth %s: %lu red of %lu, %lu blue\n", source, c.red, RED_PIXELS, c.blue);
	TEST_CHECK("depth", check, c.red == RED_PIXELS && c.blue == 0);
}

/* Clears each cell to a depth of its own. Red drawn at that depth must appear
   in every cell, and blue drawn two steps away in none. */
static void cleared_then_equal(void)
{
	D3DSurface *back = begin_frame(g_depth);
	for (int i = 0; i < CELLS; i++)
	{
		set_viewport(i % CELLS_ACROSS * CELL_WIDTH, i / CELLS_ACROSS * CELL_HEIGHT, CELL_WIDTH, CELL_HEIGHT);
		D3DDevice_Clear(0, NULL, CLEAR_DEPTH, 0, (float)((double)cell_words[i] / DEPTH_STEPS), 0);
	}
	set_viewport(0, 0, WIDTH, HEIGHT);
	draw_equal_cells();
	printf("depth cleared words %08lx\n", (unsigned long)checksum(g_depth, WIDTH, HEIGHT));
	check_cell_colors(back, "cleared", "cleared, then equal: every cell's own word drawn, none two steps away");
}

/* Writes each cell's depth through a lock, then makes the same check as
   cleared_then_equal. The low byte of each word, 0x5a, is the stencil. */
static void written_then_equal(void)
{
	D3DSurface *back = begin_frame(g_depth);
	D3DLOCKED_RECT locked;
	D3DSurface_LockRect(g_depth, &locked, NULL, 0);
	for (int y = 0; y < HEIGHT; y++)
		for (int x = 0; x < WIDTH; x++)
			*(DWORD *)((BYTE *)locked.pBits + y * locked.Pitch + 4 * x) =
				cell_words[y / CELL_HEIGHT * CELLS_ACROSS + x / CELL_WIDTH] << 8 | 0x5a;
	D3DSurface_UnlockRect(g_depth);
	draw_equal_cells();
	check_cell_colors(back, "from the memory", "from the memory, then equal: every cell's own word drawn, none two steps away");
}

/* moved by the offset on w, with no pixel program or with one that shows the corners' color, as the game's draws have
   (it stays set, so the scenes without one come first) */
static void moved_by_the_offset(bool with_program)
{
	static D3DPIXELSHADERDEF program;
	D3DSurface *back;
	moves m;
	unsigned long drawn;
	DWORD sum;
	if (with_program)
		show_register(&program, 0, VERTEX_COLOR_REGISTER);
	back = begin_white_frame(ON_W);
	keep(g_depth, plain[0], WIDTH, HEIGHT);
	end_frame(back);
	back = begin_frame(g_depth);
	white_pass(ON_W);
	offset_on(DECAL_OFFSET);
	slanted(ON_W, WHITE);
	offset_on(0.0f);
	keep(g_depth, words[0], WIDTH, HEIGHT);
	sum = checksum(g_depth, WIDTH, HEIGHT);
	drawn = end_frame(back).white;
	m = count_moves(DECAL_OFFSET);
	printf("depth offset -200 on w%s: %lu pixels, %lu words moved by it, %lu left as they were, %lu anything else; words %08lx\n",
		with_program ? ", with a pixel program" : "", drawn, m.moved, m.still, m.other, (unsigned long)sum);
	TEST_CHECK("depth", with_program ? "the offset on w, with a pixel program: every word 200 of its own steps lower" :
		"the offset on w: every word 200 of its own steps lower",
		drawn > MIN_SLANTED_PIXELS && m.moved == drawn && m.still == 0 && m.other == 0);
}

int main(int argc, char **argv)
{
	D3DPRESENT_PARAMETERS parameters = present_parameters(WIDTH, HEIGHT);
	void *device = NULL;
	unsigned long counted[PORT_BACKEND_COUNTS];
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters,
		(D3DDevice **)&device);
	if (!device)
	{
		printf("FAIL depth no device\n");
		return 1;
	}
	printf("backend %s\n", port_backend_name());
	D3DDevice_GetDepthStencilSurface(&g_depth);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 0);

	drawn_then_equal(ON_Z);
	drawn_then_equal(ON_W);
	if (argc != 2 || strcmp(argv[1], "layers"))
	{
		/* Partial clears keep the preceding w draw's reciprocal encoding on the
		   lighter path. The lock lets the next z draw use fractions instead. */
		cleared_then_equal();
		written_then_equal();
		if (argc != 2 || strcmp(argv[1], "equal"))
		{
			moved_by_the_offset(false);
			moved_by_the_offset(true);
		}
	}
	port_backend_counts(counted);
	printf("frames checked %lu, different %lu\n",
		counted[PORT_BACKEND_FRAMES_CHECKED], counted[PORT_BACKEND_FRAMES_DIFFERENT]);
	D3DResource_Release(g_depth);
	printf("done %d failures\n", test_failures);
	return test_end();
}
