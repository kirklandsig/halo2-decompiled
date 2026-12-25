/* port/graphics/depth_test.cpp: passes that ask for an equal depth. The
   game draws a surface once with the depth written and then again, with
   other pixel programs, where the depth is equal (its light and texture
   passes). That holds only while every program, the clear and the copies
   from and to the game's memory make the same depth word of the same
   pixel, bit for bit. A graphics card need not round a division as the
   processor does, and two programs of one card may divide in two ways, so
   nothing a depth word passes through may depend on a card's division.

   The scenes, each a picture of counted colours (no picture of another
   run is needed to judge one):
   - drawn, then equal: slanted rectangles drawn white with the depth
     written, then again in red by a pixel program of another shape where
     the depth is equal. No white may be left. With the depth on z at
     several slopes and heights, and with the depth on w (floors and
     walls: w changing down the rows, along them, and both);
   - cleared, then equal: cells cleared each to a depth word of its own
     (in every range of the 24 bits, the largest among them), then a red
     rectangle at that very word where the depth is equal, and a blue one
     two steps away, which must draw nothing;
   - from the memory, then equal: the same words written into the depth
     buffer's memory through a lock;
   - drawn and read back: the depth buffer's words after the white pass,
     through a lock, as a sum the runs are compared by.
   - moved, on w: the same surfaces with the depth offset on at -200 and
     the slope 0, as the game draws what is laid on a surface (its marks,
     decal_layer_set_render_state, with the depth on w). The offset is of the depth
     word's own steps, so every pixel's word is 200 lower than without it.
     An offset added anywhere else (to one over w, to the fraction a depth
     buffer holds, to a corner's w) is another number at each depth and
     fails here. Drawn with no pixel program, which the software path draws
     a pixel at a time, and with one, which it draws eight side by side
     (graphics_raster.c): each loop adds the offset for itself.

   test.py runs it on the software path, on the backend with the card's
   24-bit depth and with the floating-point one
   (HALO2_PORT_VULKAN_DEPTH_FLOAT), and on each with every division of the
   shaders, or those of one program in two, made as a card with no divider
   makes them (HALO2_PORT_VULKAN_DIVISION): every run must leave no white
   and no blue, the same count of red and the same sums. */

#include "test_drawing.h"

enum
{
	WIDTH = 640, HEIGHT = 480,
	CELLS_ACROSS = 8, CELLS_DOWN = 4, CELL_WIDTH = WIDTH / CELLS_ACROSS, CELL_HEIGHT = HEIGHT / CELLS_DOWN,
	CELLS = CELLS_ACROSS * CELLS_DOWN
};
static DWORD const WHITE = 0xffffffffu, RED = 0xffff0000u, BLUE = 0xff0000ffu, GROUND = 0xff203040u;

/* a corner at a window place, its depth in steps (read with the depth on
   z) and its w (read with the depth on w) */
static void vertex(float x, float y, float z, float w, DWORD color)
{
	D3DDevice_SetVertexDataColor(9, color);
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (x - 320.5f) * w / 320.0f, (y - 240.5f) * w / -240.0f, z * w, w);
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

static DWORD sum_words(void)
{
	DWORD sum = 0x811c9dc5u;
	for (int y = 0; y < HEIGHT; y++)
		for (int x = 0; x < WIDTH; x++)
			sum = (sum ^ words[y][x]) * 0x01000193u;
	return sum;
}

static void whole_view(void)
{
	D3DVIEWPORT8 whole = { 0, 0, WIDTH, HEIGHT, 0.0f, 1.0f };
	D3DDevice_SetViewport(&whole);
}

/* the white pass: the depth written where it is less or equal; the pixel
   program of a draw with no alpha test */
static void white_pass(DWORD depth_mode)
{
	D3DDevice_SetRenderState(D3DRS_ZENABLE, depth_mode);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, 0x203);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
}

/* the pass where the depth is equal: nothing written to the depth, and a
   pixel program of another shape (an alpha test that every pixel passes) */
static void equal_pass(DWORD depth_mode)
{
	D3DDevice_SetRenderState(D3DRS_ZENABLE, depth_mode);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, 0x202);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_ALPHAFUNC, 0x204);
	D3DDevice_SetRenderState(D3DRS_ALPHAREF, 16);
}

/* the slanted rectangles. On z (mode 1) every corner has the w 1 and its
   z in steps: rectangles side by side, each from a depth of its own with a
   change along the rows and down them, from a third of a step a pixel to
   thousands. On w (mode 2) the corners' w are the depth in steps: floors
   (w falling down the rows), walls (w changing along the rows) and
   surfaces where it changes both ways, near and far */
enum { SLANTS = 12 };

static void slanted(DWORD depth_mode, DWORD color)
{
	static float const base[SLANTS] = { 16000000.0f, 13000000.5f, 12582912.0f, 9000000.25f, 7000000.0f, 6291456.0f,
		4100000.75f, 3000000.0f, 1500000.5f, 700000.0f, 90000.125f, 1200.0f };
	static float const along[SLANTS] = { 0.0f, 0.37f, -913.0f, 5.5f, 0.0f, 1731.25f, -0.61f, 44.0f, 0.0f, 3.0f, -17.5f, 0.11f };
	static float const down[SLANTS] = { 1.0f, 0.0f, 211.0f, -0.43f, 2999.0f, 0.0f, 7.25f, -1203.5f, 0.31f, 0.0f, 29.0f, -0.07f };
	static float const far_w[SLANTS] = { 16700000.0f, 15000000.0f, 12600000.0f, 11000000.0f, 8400000.0f, 8000000.0f,
		6300000.0f, 4000000.0f, 2100000.0f, 900000.0f, 250000.0f, 30000.0f };
	static float const near_w[SLANTS] = { 12500000.0f, 9000000.0f, 8300000.0f, 5000000.0f, 4100000.0f, 2500000.0f,
		1000000.0f, 800000.0f, 300000.0f, 100000.0f, 20000.0f, 900.0f };
	for (int k = 0; k < SLANTS; k++)
	{
		float const left = 12.0f + (float)(k % 4) * 156.0f, top = 10.0f + (float)(k / 4) * 156.0f;
		float const right = left + 148.5f, bottom = top + 147.25f;
		corner c[4] = { { left, top, 0, 1 }, { right, top + 3.0f, 0, 1 }, { right - 2.0f, bottom, 0, 1 }, { left + 5.0f, bottom - 1.0f, 0, 1 } };
		for (int i = 0; i < 4; i++)
			if (depth_mode == 1)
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

/* the words of the surfaces drawn with the offset against those drawn
   without it: how many are STEPS from it, how many the same, and how many
   anything else. (A depth of 2 to the 23 and more has no half steps and
   goes to an even word, one below it need not: where the offset carries a
   depth across that line the word may be one more or less.) */
struct moves
{
	unsigned long moved, still, other;
};

static DWORD plain[HEIGHT][WIDTH];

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

/* the depth words of the cells: in the highest range of the 24 bits (the
   even ones: a depth of 2 to the 23 and more is taken to the even word),
   the largest, and in each range below, on both sides of one and a half
   times the range's start */
static DWORD const cell_words[CELLS] = {
	0x800000, 0x900002, 0xa5a5a4, 0xbffffe, 0xc00000, 0xc00002, 0xd12346, 0xe00000,
	0xf0f0f0, 0xfffffe, 0xffffff, 0x400000, 0x48d159, 0x5fffff, 0x600001, 0x6abcde,
	0x7fffff, 0x200000, 0x2fffff, 0x300001, 0x3abcdf, 0x180000, 0x1c0001, 0x0c0001,
	0x0e1234, 0x012345, 0x01c000, 0x0000c0, 0x000007, 0x000003, 0x000002, 0x000001
};

static void cell_rectangles(void)
{
	for (int i = 0; i < CELLS; i++)
	{
		float const left = (float)(i % CELLS_ACROSS * CELL_WIDTH), top = (float)(i / CELLS_ACROSS * CELL_HEIGHT);
		float const z = (float)cell_words[i], apart = cell_words[i] >= 0x800000 ? -2.0f : 2.0f;
		corner const at[4] = { { left + 6.0f, top + 6.0f, z, 1 }, { left + 70.0f, top + 6.0f, z, 1 },
			{ left + 70.0f, top + 60.0f, z, 1 }, { left + 6.0f, top + 60.0f, z, 1 } };
		corner const away[4] = { { left + 6.0f, top + 66.0f, z + apart, 1 }, { left + 70.0f, top + 66.0f, z + apart, 1 },
			{ left + 70.0f, top + 110.0f, z + apart, 1 }, { left + 6.0f, top + 110.0f, z + apart, 1 } };
		rectangle(at, RED);
		rectangle(away, BLUE);
	}
}

/* a pixel program whose pixel is the corners' colour, as the game's draws
   have one; none: the device's own way without one */
static void use_colour_program(void)
{
	static D3DPIXELSHADERDEF program;
	unsigned char *bytes = (unsigned char *)&program;
	for (unsigned i = 0; i < sizeof(program); i++)
		bytes[i] = 0;
	program.PSCombinerCount = 0x11100;
	program.PSFinalCombinerInputsABCD = 0x04;
	program.PSFinalCombinerInputsEFG = 0x14 << 8;
	D3DDevice_SetPixelShaderProgram(&program);
}

/* a frame begun on the next back buffer */
static D3DSurface *begin_frame(D3DSurface *depth)
{
	D3DSurface *back = NULL;
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
	D3DDevice_SetRenderTarget(back, depth);
	whole_view();
	D3DDevice_Clear(0, NULL, 0xf3, GROUND, 1.0f, 0);
	load_own_program(NULL, 0);
	set_window_constants(WIDTH, HEIGHT, 1.0f);
	return back;
}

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

/* surfaces drawn, then drawn again where the depth is equal, on z (1) or on w (2); and the words read back */
static void drawn_then_equal(DWORD mode)
{
	D3DSurface *back;
	char const *const name = mode == 1 ? "z" : "w";
	counts alone, both;
	DWORD sum;
	back = begin_frame(g_depth);
	white_pass(mode);
	slanted(mode, WHITE);
	keep(g_depth, words[0], WIDTH, HEIGHT);
	sum = sum_words();
	alone = end_frame(back);
	back = begin_frame(g_depth);
	white_pass(mode);
	slanted(mode, WHITE);
	equal_pass(mode);
	slanted(mode, RED);
	both = end_frame(back);
	printf("depth drawn on %s: %lu pixels white alone; with the equal pass %lu white left, %lu red; words %08lx\n", name,
		alone.white, both.white, both.red, (unsigned long)sum);
	TEST_CHECK("depth", mode == 1 ? "drawn on z, then equal: every pixel drawn again" :
		"drawn on w, then equal: every pixel drawn again", alone.white > 150000 && both.white == 0 && both.red == alone.white);
}

/* cleared, then equal */
static void cleared_then_equal(void)
{
	D3DSurface *back;
	counts c;
	back = begin_frame(g_depth);
	for (int i = 0; i < CELLS; i++)
	{
		D3DVIEWPORT8 cell = { (DWORD)(i % CELLS_ACROSS * CELL_WIDTH), (DWORD)(i / CELLS_ACROSS * CELL_HEIGHT), CELL_WIDTH,
			CELL_HEIGHT, 0.0f, 1.0f };
		D3DDevice_SetViewport(&cell);
		D3DDevice_Clear(0, NULL, 1, 0, (float)((double)cell_words[i] / 16777215.0), 0);
	}
	whole_view();
	equal_pass(1);
	cell_rectangles();
	keep(g_depth, words[0], WIDTH, HEIGHT);
	printf("depth cleared words %08lx\n", (unsigned long)sum_words());
	c = end_frame(back);
	printf("depth cleared: %lu red of %lu, %lu blue\n", c.red, (unsigned long)CELLS * 64 * 54, c.blue);
	TEST_CHECK("depth", "cleared, then equal: every cell's own word drawn, none two steps away",
		c.red == (unsigned long)CELLS * 64 * 54 && c.blue == 0);
}

/* from the memory, then equal */
static void written_then_equal(void)
{
	D3DSurface *back;
	counts c;
	D3DLOCKED_RECT locked;
	back = begin_frame(g_depth);
	D3DSurface_LockRect(g_depth, &locked, NULL, 0);
	for (int y = 0; y < HEIGHT; y++)
		for (int x = 0; x < WIDTH; x++)
			*(DWORD *)((BYTE *)locked.pBits + y * locked.Pitch + 4 * x) =
				cell_words[y / CELL_HEIGHT * CELLS_ACROSS + x / CELL_WIDTH] << 8 | 0x5a;
	D3DSurface_UnlockRect(g_depth);
	equal_pass(1);
	cell_rectangles();
	c = end_frame(back);
	printf("depth from the memory: %lu red of %lu, %lu blue\n", c.red, (unsigned long)CELLS * 64 * 54, c.blue);
	TEST_CHECK("depth", "from the memory, then equal: every cell's own word drawn, none two steps away",
		c.red == (unsigned long)CELLS * 64 * 54 && c.blue == 0);
}

/* moved by the offset on w, with no pixel program and with one */
static void moved_by_the_offset(int with)
{
	D3DSurface *back;
	moves m;
	unsigned long drawn;
	if (with)
		use_colour_program();
	back = begin_frame(g_depth);
	white_pass(2);
	slanted(2, WHITE);
	keep(g_depth, plain[0], WIDTH, HEIGHT);
	end_frame(back);
	back = begin_frame(g_depth);
	white_pass(2);
	offset_on(-200.0f);
	slanted(2, WHITE);
	offset_on(0.0f);
	keep(g_depth, words[0], WIDTH, HEIGHT);
	drawn = end_frame(back).white;
	m = count_moves(-200);
	printf("depth offset -200 on w%s: %lu pixels, %lu words moved by it, %lu left as they were, %lu anything else; words %08lx\n",
		with ? ", with a pixel program" : "", drawn, m.moved, m.still, m.other, (unsigned long)sum_words());
	TEST_CHECK("depth", with ? "the offset on w, with a pixel program: every word 200 of its own steps lower" :
		"the offset on w: every word 200 of its own steps lower", drawn > 150000 && m.moved == drawn && m.still == 0 && m.other == 0);
}

int main()
{
	D3DPRESENT_PARAMETERS parameters = present_parameters(WIDTH, HEIGHT);
	void *device = NULL;
	unsigned long counted[8];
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

	drawn_then_equal(1);
	drawn_then_equal(2);
	cleared_then_equal();
	written_then_equal();
	moved_by_the_offset(0);
	moved_by_the_offset(1);
	port_backend_counts(counted);
	printf("frames checked %lu, different %lu\n", counted[6], counted[7]);
	D3DResource_Release(g_depth);
	printf("done %d failures\n", test_failures);
	return test_end();
}
