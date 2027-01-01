/* port/graphics/stipple_test.cpp tests how the stipple pattern affects color, depth, stencil and visibility
   counts on the drawing paths run by picture_tests.py. The game
   fades an object in or out with a pattern of holes: it turns the stipple
   on (D3DRS_STIPPLEENABLE) and hands the device 32 rows of 32 bits
   (D3DDevice_SetStipple). As in a console's pictures (docs/picture_rules.md),
   target pixel (x, y) uses word 31 - (y % 32) and bit (x % 32) ^ 7: the
   first word is the lowest row, and the highest bit of each byte is its
   leftmost pixel. The pattern starts at the target's origin,
   regardless of the viewport. A zero bit leaves a hole.

   Draw the same overlapping triangles twice on a cleared target, first
   without stipple and then with it. At a set bit the color, depth and
   stencil must match the first draw. At a hole they must stay clear.
   Each triangle that passes the tests increments the stencil. Summing
   those increments at the kept pixels gives the expected visibility count.

   Start at scene_checked for the comparison. scene draws the triangles
   and pattern_of builds the pattern. The scenes vary the depth test
   (off, z or w), blending and alpha testing. A separate scene without
   a pixel stage checks the pattern without using stencil counts.
   picture_tests.py runs both paths and the backend's check. */

#include "test_drawing.h"

enum
{
	WIDTH = 640, HEIGHT = 480,
	LEFT = 203, TOP = 149, ACROSS = 170, DOWN = 121,   /* the viewport: its corner on no multiple of 32 */
	TRIANGLES = 14,
	SCENES = 30, DEPTH_TEST_MODES = 3,
	STIPPLE_SIDE = 32,
	VISIBILITY_SLOTS = 60, INDICES_PER_SLOT = 3,
	PLAIN = 1000,                                      /* a scene of this number or more has no pixel stage: no depth
	                                                      test, blend, alpha test or stencil test */
	INITIAL_STENCIL = 7
};

/* a corner at a window place, with its w */
static void vertex(float x, float y, float z, float w, DWORD color)
{
	set_colored_window_vertex(x, y, z * w, w, color);
}

/* Clears the target and draws scene `number`, the same each time for the same number.
   Returns the pixels the visibility test counted, or 0xffffffff where it gave no answer. */
static UINT scene(DWORD number)
{
	bool const plain = number >= PLAIN;
	/* Use the first of each slot's three indices, including for the high-numbered plain scene. */
	DWORD const index = number % VISIBILITY_SLOTS * INDICES_PER_SLOT;
	UINT pixels = 0xffffffffu;
	ULONGLONG timestamp = 0;
	seed = 0x9e3779b9u + number * 7919u;
	set_viewport(0, 0, WIDTH, HEIGHT);
	D3DDevice_Clear(0, NULL, CLEAR_ALL, 0x20304050, 1.0f, INITIAL_STENCIL);
	set_viewport(LEFT, TOP, ACROSS, DOWN);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, plain ? 0 : number % DEPTH_TEST_MODES);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, !plain && number % 4 < 2);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, !plain && number % 5 == 1);
	D3DDevice_SetRenderState(D3DRS_STENCILENABLE, !plain);
	load_own_program(NULL, 0);
	set_window_constants(WIDTH, HEIGHT, DEPTH_STEPS);
	begin_pixel_count(PORT_LOAD(void *, D3D__pDevice));
	D3DDevice_Begin(D3DPT_TRIANGLELIST);
	for (int i = 0; i < TRIANGLES; i++)
		for (int c = 0; c < 3; c++)
			vertex(between(LEFT - 40.0f, LEFT + ACROSS + 40.0f), between(TOP - 40.0f, TOP + DOWN + 40.0f),
				between(0.05f, 0.95f), between(100.0f, 4000.0f), next());
	D3DDevice_End();
	if (D3DDevice_EndVisibilityTest(index) != S_OK ||
		D3DDevice_GetVisibilityTestResult(index, &pixels, &timestamp) != S_OK)
		return 0xffffffffu;
	return pixels;
}

/* a scene's pattern, and what the log calls it */
static char const *pattern_of(DWORD number, DWORD rows[STIPPLE_SIDE])
{
	int k;
	seed = 0x51ed270bu + number * 104729u;
	switch (number % 5)
	{
	case 0:
		for (k = 0; k < STIPPLE_SIDE; k++)
			rows[k] = next() ^ next() << 7;
		return "random bits";
	case 1:
		for (k = 0; k < STIPPLE_SIDE; k++)
			rows[k] = 1u << (next() % STIPPLE_SIDE);
		return "one bit a row";
	case 2:
	{
		/* some of the 16 pixels of each four by four, as stipple_patterns_build
		   makes the game's own */
		DWORD const kept = next() & 0xffff;
		for (k = 0; k < STIPPLE_SIDE; k++)
			rows[k] = (kept >> 4 * (k & 3) & 15) * 0x11111111u;
		return "some of each four by four";
	}
	case 3:
		for (k = 0; k < STIPPLE_SIDE; k++)
			rows[k] = number % 2 ? 0 : 0xffffffffu;
		return number % 2 ? "all holes" : "no hole";
	default:
		for (k = 0; k < STIPPLE_SIDE; k++)
			rows[k] = 0xffffffffu;
		k = (int)(next() % STIPPLE_SIDE);
		rows[k] = ~(1u << (next() % STIPPLE_SIDE));
		return "one hole";
	}
}

static DWORD colors[2][HEIGHT][WIDTH], depths[2][HEIGHT][WIDTH];

/* Draws the scene, saves color and depth in slot `slot`, presents the scene and returns the visibility count
   or 0xffffffff if the visibility test fails.
   The first slot holds the scene without stipple and the second holds it with stipple. */
static UINT drawn(DWORD number, int slot, D3DSurface *depth)
{
	D3DSurface *back = NULL;
	UINT pixels;
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
	D3DDevice_SetRenderTarget(back, depth);
	pixels = scene(number);
	keep(back, colors[slot][0], WIDTH, HEIGHT);
	keep(depth, depths[slot][0], WIDTH, HEIGHT);
	D3DDevice_Swap(0);
	D3DResource_Release(back);
	return pixels;
}

struct result
{
	unsigned long wrong_colors, wrong_depths;
	unsigned long kept, holes;      /* the pixels drawn without the pattern: those it keeps, those it leaves out */
	bool counted;                   /* both visibility counts agree with the rule, or the scene is plain */
};

/* Draws a scene with the stipple off, then through its pattern, and compares the two.
   The rule: at a set bit the second draw has the first one's color and depth word. In a hole
   both keep their clear values. Returns the counts of wrong pixels and depth words, the drawn
   pixels the pattern keeps and leaves out, and whether the visibility counts agree. */
static result scene_checked(DWORD number, DWORD const rows[STIPPLE_SIDE], D3DSurface *depth)
{
	result r = { 0, 0, 0, 0, true };
	UINT whole, through, all = 0, expected = 0;
	D3DDevice_SetRenderState(D3DRS_STIPPLEENABLE, 0);
	D3DDevice_SetStipple((DWORD *)rows);
	whole = drawn(number, 0, depth);
	D3DDevice_SetRenderState(D3DRS_STIPPLEENABLE, 1);
	through = drawn(number, 1, depth);
	D3DDevice_SetRenderState(D3DRS_STIPPLEENABLE, 0);
	for (int y = 0; y < HEIGHT; y++)
		for (int x = 0; x < WIDTH; x++)
		{
			DWORD const row = rows[STIPPLE_SIDE - 1 - y % STIPPLE_SIDE];
			bool const kept = (row >> (x % STIPPLE_SIDE ^ 7) & 1) != 0;
			/* Pixel (0, 0) lies outside the viewport and gives both clear values. */
			DWORD const color = kept ? colors[0][y][x] : colors[0][0][0];
			DWORD const word = kept ? depths[0][y][x] : depths[0][0][0];
			bool const touched = colors[0][y][x] != colors[0][0][0] || depths[0][y][x] != depths[0][0][0];
			r.wrong_colors += colors[1][y][x] != color;
			r.wrong_depths += depths[1][y][x] != word;
			r.kept += touched && kept;
			r.holes += touched && !kept;
			UINT const increments = (depths[0][y][x] & 255) - INITIAL_STENCIL;
			all += increments;
			if (kept)
				expected += increments;
		}
	/* the stencil went up by one for each triangle drawn at a pixel, which
	   is what the visibility test counts (a plain scene leaves the stencil at 7) */
	if (number < PLAIN)
	{
		r.counted = whole == all && through == expected;
		if (!r.counted)
			printf("scene %lu: %lu pixels counted of %lu, through the pattern %lu of %lu\n", (unsigned long)number,
				(unsigned long)whole, (unsigned long)all, (unsigned long)through, (unsigned long)expected);
	}
	return r;
}

/* The game ends an immediate draw with two words of its own (immediate_primitive_end)
   and can set the next object's pattern right after them. The draw must keep its own.
   Here that one has no hole and the next one has nothing else. */
static bool earlier_draw_keeps_pattern(D3DSurface *depth)
{
	static DWORD whole[STIPPLE_SIDE], none[STIPPLE_SIDE];
	struct port_device_words *device = (struct port_device_words *)PORT_LOAD(void *, D3D__pDevice);
	D3DSurface *back = NULL;
	memset(whole, 0xff, sizeof(whole));
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
	D3DDevice_SetRenderTarget(back, depth);
	set_viewport(0, 0, WIDTH, HEIGHT);
	D3DDevice_Clear(0, NULL, CLEAR_ALL, 0, 1.0f, INITIAL_STENCIL);
	D3DDevice_SetRenderState(D3DRS_STIPPLEENABLE, 1);
	D3DDevice_SetStipple(whole);
	D3DDevice_Begin(D3DPT_TRIANGLELIST);
	vertex(0, 0, 0.5f, 1, 0xffffffff);
	vertex(2 * WIDTH, 0, 0.5f, 1, 0xffffffff);
	vertex(0, 2 * HEIGHT, 0.5f, 1, 0xffffffff);
	DWORD *push = D3DDevice_MakeSpace();
	push[0] = D3DPUSH_ENCODE(D3DPUSH_SET_BEGIN_END, 1);
	push[1] = 0;
	device->push = PORT_STORE(push + 2);
	D3DDevice_SetStipple(none);
	keep(back, colors[0][0], WIDTH, HEIGHT);
	D3DDevice_SetRenderState(D3DRS_STIPPLEENABLE, 0);
	D3DDevice_Swap(0);
	D3DResource_Release(back);
	return colors[0][TOP][LEFT] != 0 && colors[0][HEIGHT - 1][WIDTH - 1] != 0;
}

int main()
{
	D3DPRESENT_PARAMETERS parameters = present_parameters(WIDTH, HEIGHT);
	void *device = NULL;
	D3DSurface *depth = NULL;
	static char const *const settings[DEPTH_TEST_MODES] = { "no depth test", "the depth test on z", "the depth test on w" };
	static DWORD rows[STIPPLE_SIDE];
	bool right[DEPTH_TEST_MODES] = { true, true, true }, counted = true;
	unsigned long kept = 0, holes = 0;
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters,
		(D3DDevice **)&device);
	if (!device)
	{
		printf("FAIL stipple no device\n");
		return 1;
	}
	printf("backend %s\n", port_backend_name());
	D3DDevice_GetDepthStencilSurface(&depth);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
	D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
	D3DDevice_SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	D3DDevice_SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATER);
	D3DDevice_SetRenderState(D3DRS_ALPHAREF, 90);
	D3DDevice_SetRenderState(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
	D3DDevice_SetRenderState(D3DRS_STENCILREF, 0);
	D3DDevice_SetRenderState(D3DRS_STENCILMASK, 0xffffffff);
	D3DDevice_SetRenderState(D3DRS_STENCILWRITEMASK, 0xffffffff);
	D3DDevice_SetRenderState(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
	D3DDevice_SetRenderState(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
	D3DDevice_SetRenderState(D3DRS_STENCILPASS, PORT_PIXEL_STENCIL_INCREMENT_SATURATE);   /* one more, stopping at 255 */
	for (DWORD number = 0; number < SCENES; number++)
	{
		DWORD const mode = number % DEPTH_TEST_MODES;
		char const *name = pattern_of(number, rows);
		result const r = scene_checked(number, rows, depth);
		if (r.wrong_colors || r.wrong_depths)
			printf("scene %lu (%s, %s): %lu pixels and %lu depth words not as the pattern has them\n",
				(unsigned long)number, settings[mode], name, r.wrong_colors, r.wrong_depths);
		right[mode] = right[mode] && !r.wrong_colors && !r.wrong_depths;
		counted = counted && r.counted;
		kept += r.kept;
		holes += r.holes;
	}
	for (int z = 0; z < DEPTH_TEST_MODES; z++)
		TEST_CHECK("stipple", settings[z], right[z]);
	TEST_CHECK("stipple", "a visibility test counts no pixel in a hole", counted);
	/* Draw the plain scene through random bits, which pattern_of gives for a multiple of 5.
	   The game makes no such draw under a pattern with a hole. */
	pattern_of(10, rows);
	result const plain = scene_checked(PLAIN, rows, depth);
	TEST_CHECK("stipple", "a draw with no pixel stage goes through the pattern too",
		!plain.wrong_colors && !plain.wrong_depths && plain.holes > 1000);
	TEST_CHECK("stipple", "a draw keeps its pattern when the next one is set right after it", earlier_draw_keeps_pattern(depth));
	printf("stipple %lu pixels kept, %lu in holes\n", kept, holes);
	TEST_CHECK("stipple", "the scenes drew over pixels kept and holes", kept > 100000 && holes > 100000);
	{
		unsigned long counts[PORT_BACKEND_COUNTS];
		port_backend_counts(counts);
		printf("frames checked %lu, different %lu\n",
			counts[PORT_BACKEND_FRAMES_CHECKED], counts[PORT_BACKEND_FRAMES_DIFFERENT]);
	}
	D3DResource_Release(depth);
	printf("done %d failures\n", test_failures);
	return test_end();
}
