/* port/graphics/stipple_test.cpp tests how the stipple pattern affects color, depth, stencil and visibility
   counts on the drawing paths run by picture_tests.py. The game
   fades an object in or out with a pattern of holes: it turns the stipple
   on (D3DRS_STIPPLEENABLE) and hands the device 32 rows of 32 bits
   (D3DDevice_SetStipple). At target pixel (x, y), use word y % 32
   and bit 31 - (x % 32). The pattern starts at the target's origin,
   regardless of the viewport. A zero bit leaves a hole.

   Draw the same overlapping triangles twice on a cleared target, first
   without stipple and then with it. At a set bit the colour, depth and
   stencil must match the first draw. At a hole they must stay clear.
   Each triangle that passes the tests increments the stencil. Summing
   those increments at the kept pixels gives the expected visibility count.

   Start at scene_checked for the comparison. scene draws the triangles
   and pattern_of builds the pattern. The scenes vary the depth test
   (off, z or w), blending and alpha testing. A separate scene without
   a pixel stage checks the pattern without using stencil counts.
   test.py runs both paths and the backend's check. */

#include "test_drawing.h"

enum
{
	WIDTH = 640, HEIGHT = 480,
	LEFT = 203, TOP = 149, ACROSS = 170, DOWN = 121,   /* the viewport: its corner on no multiple of 32 */
	TRIANGLES = 14,
	SCENES = 30,
	PLAIN = 1000,                                      /* a scene of this number or more has no pixel stage: no depth
	                                                      test, blend, alpha test or stencil test */
	CLEAR_STENCIL = 7
};

/* a corner at a window place, with its w */
static void vertex(float x, float y, float z, float w, DWORD color)
{
	D3DDevice_SetVertexDataColor(9, color);
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (x - 320.5f) * w / 320.0f, (y - 240.5f) * w / -240.0f, z * w, w);
}

/* a visibility test's start as visibility_slots_draw writes it: the count cleared
   and turned on by the game's own push words (frames_test.cpp) */
static void visibility_start(void)
{
	DWORD **device = (DWORD **)D3D__pDevice;
	DWORD volatile *push = device[0];
	if (push >= device[1])
	{
		DWORD full_size = D3D::CDevice::m_PushSegmentSize;
		push = D3D::MakeRequestedSpace(full_size >> 1, full_size);
	}
	push[0] = D3DPUSH_ENCODE(0x17c8, 2);
	push[1] = 1;
	push[2] = 1;
	device[0] = (DWORD *)(push + 3);
}

/* the scene: one draw, the same for the same number. What the visibility
   test counted, all bits set where it gave no answer */
static UINT scene(DWORD number)
{
	D3DVIEWPORT8 whole = { 0, 0, WIDTH, HEIGHT, 0.0f, 1.0f }, part = { LEFT, TOP, ACROSS, DOWN, 0.0f, 1.0f };
	bool const plain = number >= PLAIN;
	DWORD const index = number % 60 * 3;                /* the visibility test's: every third, as a slot has three */
	UINT pixels = 0xffffffffu;
	ULONGLONG timestamp = 0;
	seed = 0x9e3779b9u + number * 7919u;
	D3DDevice_SetViewport(&whole);
	D3DDevice_Clear(0, NULL, 0xf3, 0x20304050, 1.0f, CLEAR_STENCIL);
	D3DDevice_SetViewport(&part);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, plain ? 0 : number % 3);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, !plain && number % 4 < 2);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, !plain && number % 5 == 1);
	D3DDevice_SetRenderState(D3DRS_STENCILENABLE, !plain);
	load_own_program(NULL, 0);
	set_window_constants(WIDTH, HEIGHT, DEPTH_STEPS);
	visibility_start();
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
static char const *pattern_of(DWORD number, DWORD rows[32])
{
	int k;
	seed = 0x51ed270bu + number * 104729u;
	switch (number % 5)
	{
	case 0:
		for (k = 0; k < 32; k++)
			rows[k] = next() ^ next() << 7;
		return "random bits";
	case 1:
		for (k = 0; k < 32; k++)
			rows[k] = 1u << (next() & 31);
		return "one bit a row";
	case 2:
	{
		/* some of the 16 pixels of each four by four, as stipple_patterns_build
		   makes the game's own */
		DWORD const kept = next() & 0xffff;
		for (k = 0; k < 32; k++)
			rows[k] = (kept >> 4 * (k & 3) & 15) * 0x11111111u;
		return "some of each four by four";
	}
	case 3:
		for (k = 0; k < 32; k++)
			rows[k] = number % 2 ? 0 : 0xffffffffu;
		return number % 2 ? "all holes" : "no hole";
	default:
		for (k = 0; k < 32; k++)
			rows[k] = 0xffffffffu;
		k = (int)(next() & 31);
		rows[k] = ~(1u << (next() & 31));
		return "one hole";
	}
}

static DWORD colors[2][HEIGHT][WIDTH], depths[2][HEIGHT][WIDTH];

/* Draws the scene, saves color and depth in slot `way`, presents the scene and returns the visibility count
   or 0xffffffff if the visibility test fails.
   The first slot holds the scene without stipple and the second holds it with stipple. */
static UINT drawn(DWORD number, int way, D3DSurface *depth)
{
	D3DSurface *back = NULL;
	UINT pixels;
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
	D3DDevice_SetRenderTarget(back, depth);
	pixels = scene(number);
	keep(back, colors[way][0], WIDTH, HEIGHT);
	keep(depth, depths[way][0], WIDTH, HEIGHT);
	D3DDevice_Swap(0);
	D3DResource_Release(back);
	return pixels;
}

struct result
{
	unsigned long colors, depths;   /* pixels and depth words that are not as the rule has them */
	unsigned long kept, holes;      /* the pixels drawn without the pattern: those it keeps, those it leaves out */
	bool counted;                   /* both visibility counts agree with the rule, or the scene is plain */
};

/* a scene with the stipple off, then through its pattern, held against
   the rule */
static result scene_checked(DWORD number, DWORD const rows[32], D3DSurface *depth)
{
	result r = { 0, 0, 0, 0, true };
	UINT whole, through, expected = 0;
	D3DDevice_SetRenderState(D3DRS_STIPPLEENABLE, 0);
	D3DDevice_SetStipple((DWORD *)rows);
	whole = drawn(number, 0, depth);
	D3DDevice_SetRenderState(D3DRS_STIPPLEENABLE, 1);
	through = drawn(number, 1, depth);
	D3DDevice_SetRenderState(D3DRS_STIPPLEENABLE, 0);
	for (int y = 0; y < HEIGHT; y++)
		for (int x = 0; x < WIDTH; x++)
		{
			bool const kept = (rows[y & 31] >> (31 - (x & 31)) & 1) != 0;
			/* Pixel (0, 0) lies outside the viewport and gives both clear values. */
			DWORD const color = kept ? colors[0][y][x] : colors[0][0][0];
			DWORD const word = kept ? depths[0][y][x] : depths[0][0][0];
			bool const touched = colors[0][y][x] != colors[0][0][0] || depths[0][y][x] != depths[0][0][0];
			r.colors += colors[1][y][x] != color;
			r.depths += depths[1][y][x] != word;
			r.kept += touched && kept;
			r.holes += touched && !kept;
			if (kept)
				expected += (depths[0][y][x] & 255) - CLEAR_STENCIL;
		}
	/* the stencil went up by one for each triangle drawn at a pixel, which
	   is what the visibility test counts (a plain scene has no stencil) */
	if (number < PLAIN)
	{
		UINT all = 0;
		for (int y = 0; y < HEIGHT; y++)
			for (int x = 0; x < WIDTH; x++)
				all += (depths[0][y][x] & 255) - CLEAR_STENCIL;
		r.counted = whole == all && through == expected;
		if (!r.counted)
			printf("scene %lu: %lu pixels counted of %lu, through the pattern %lu of %lu\n", (unsigned long)number,
				(unsigned long)whole, (unsigned long)all, (unsigned long)through, (unsigned long)expected);
	}
	return r;
}

int main()
{
	D3DPRESENT_PARAMETERS parameters = present_parameters(WIDTH, HEIGHT);
	void *device = NULL;
	D3DSurface *depth = NULL;
	static char const *const settings[3] = { "no depth test", "the depth test on z", "the depth test on w" };
	static DWORD rows[32];
	bool right[3] = { true, true, true }, counted = true;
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
	D3DDevice_SetRenderState(D3DRS_STENCILPASS, 0x1e02);   /* one more, stopping at 255 */
	for (DWORD number = 0; number < SCENES; number++)
	{
		char const *name = pattern_of(number, rows);
		result const r = scene_checked(number, rows, depth);
		if (r.colors || r.depths)
			printf("scene %lu (%s, %s): %lu pixels and %lu depth words not as the pattern has them\n",
				(unsigned long)number, settings[number % 3], name, r.colors, r.depths);
		right[number % 3] = right[number % 3] && !r.colors && !r.depths;
		counted = counted && r.counted;
		kept += r.kept;
		holes += r.holes;
	}
	for (int z = 0; z < 3; z++)
		TEST_CHECK("stipple", settings[z], right[z]);
	TEST_CHECK("stipple", "a visibility test counts no pixel in a hole", counted);
	/* (the game makes no such draw under a pattern with a hole) */
	pattern_of(10, rows);
	result const plain = scene_checked(PLAIN, rows, depth);
	TEST_CHECK("stipple", "a draw with no pixel stage goes through the pattern too",
		!plain.colors && !plain.depths && plain.holes > 1000);
	printf("stipple %lu pixels kept, %lu in holes\n", kept, holes);
	TEST_CHECK("stipple", "the scenes drew over pixels kept and holes", kept > 100000 && holes > 100000);
	{
		unsigned long counts[8];
		port_backend_counts(counts);
		printf("frames checked %lu, different %lu\n", counts[6], counts[7]);
	}
	D3DResource_Release(depth);
	printf("done %d failures\n", test_failures);
	return test_end();
}
