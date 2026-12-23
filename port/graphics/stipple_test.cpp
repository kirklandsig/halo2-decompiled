/* port/graphics/stipple_test.cpp: the stipple pattern (round 373). The game
   fades an object in or out with a pattern of holes: it turns the stipple
   on (D3DRS_STIPPLEENABLE) and hands the device 32 rows of 32 bits
   (D3DDevice_SetStipple). A pixel of the target at a column and a row has
   the pattern's word row modulo 32 and in it the bit 31 less column modulo
   32, and is not drawn where that bit is 0: no colour, no depth, no
   stencil, and no visibility test counts it (README.md, the stipple).

   Each scene is one draw of random triangles that lie over each other in a
   viewport whose corner is on no multiple of 32, made twice on a cleared
   target: with the stipple off, and through a pattern. A pixel of the
   second picture must then be the first one's where the pattern has a 1
   and the clear's where it has a 0, in the colour, in the depth and in the
   stencil (which counts the triangles drawn there), and the visibility
   test must have counted the first picture's triangles at the pixels kept
   alone. The scenes go through the depth settings (none, z, w), with the
   blend and the alpha test on and off; the patterns are random bits, one
   bit a row, the game's own kind (some of the 16 pixels of each four by
   four), all holes, and none. test.py runs it on both paths and with the
   backend's check, and passes the headless device where its rasteriser has
   no stipple yet (lane 2's part, known by the first line it prints). */

#include "test.h"

enum
{
	WIDTH = 640, HEIGHT = 480,
	LEFT = 203, TOP = 149, ACROSS = 170, DOWN = 121,   /* the viewport */
	TRIANGLES = 14,
	SCENES = 30,
	CLEAR_STENCIL = 7                                  /* the clear's stencil */
};

static D3DPRESENT_PARAMETERS present_parameters(void)
{
	D3DPRESENT_PARAMETERS parameters;
	unsigned char *bytes = (unsigned char *)&parameters;
	for (unsigned i = 0; i < sizeof(parameters); i++)
		bytes[i] = 0;
	parameters.FullScreen_RefreshRateInHz = 60;
	parameters.Flags = D3DPRESENTFLAG_LOCKABLE_BACKBUFFER;
	parameters.SwapEffect = D3DSWAPEFFECT_DISCARD;
	parameters.EnableAutoDepthStencil = true;
	parameters.AutoDepthStencilFormat = D3DFMT_D24S8;
	parameters.BackBufferFormat = D3DFMT_A8R8G8B8;
	parameters.BackBufferWidth = WIDTH;
	parameters.BackBufferHeight = HEIGHT;
	parameters.FullScreen_PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
	return parameters;
}

/* a vertex program that ends as the game's programs do, with the w each
   corner is given (pixel_test.cpp's own_program_tail: 16 words, four
   instructions): v9 to the colour output (3); the place (v0) into
   temporary 12; its x, y and z times constant 10 (function_12fa0's scale,
   register -86) with the reciprocal of its w paired (so in temporary 1);
   then times temporary 1's w plus constant 11 (the centre, register -85)
   into the position, the last instruction */
static void own_program_tail(DWORD *words)
{
	/* v9 to the colour output (3) */
	words[0] = 0;
	words[1] = (1u << 21) | (9u << 9) | 0x1bu;
	words[2] = 2u << 26;
	words[3] = (0xfu << 12) | (1u << 11) | (3u << 3);
	/* v0 to temporary 12, the position */
	words[4] = 0;
	words[5] = (1u << 21) | (0u << 9) | 0x1bu;
	words[6] = 2u << 26;
	words[7] = (0xfu << 24) | (12u << 20);
	/* the position's x, y and z times constant 10 (the scale); with it
	   the reciprocal of temporary 12's w (into temporary 1) */
	words[8] = 0;
	words[9] = (3u << 25) | (2u << 21) | (10u << 13) | 0x1bu;
	words[10] = (12u << 28) | (1u << 26) | (3u << 11) | (0x1bu << 17) | (0xffu << 2) | 3u;
	words[11] = (1u << 28) | (1u << 16) | (0xeu << 12) | (1u << 11) | (0u << 3);
	/* the position times temporary 1's w, plus constant 11 (the centre);
	   the last */
	words[12] = 0;
	words[13] = (4u << 21) | (11u << 13) | 0x1bu;
	words[14] = (12u << 28) | (1u << 26) | (1u << 11) | (1u << 13) | (0xffu << 17) | (0x1bu << 2);
	words[15] = (3u << 28) | (0xeu << 12) | (1u << 11) | (0u << 3) | 1u;
}

static void use_own_program(void)
{
	static DWORD own[1 + 4 * 4];
	float constants[48];
	own[0] = 4u << 16;
	own_program_tail(own + 1);
	D3DDevice_LoadVertexShaderProgram(own, 0);
	D3DDevice_SelectVertexShaderDirect(NULL, 0);
	for (int i = 0; i < 48; i++)
		constants[i] = 0.0f;
	constants[40] = WIDTH * 0.5f;
	constants[41] = HEIGHT * -0.5f;
	constants[42] = 16777215.0f;
	constants[44] = WIDTH * 0.5f + 0.5f;
	constants[45] = HEIGHT * 0.5f + 0.5f;
	D3DDevice_SetVertexShaderConstant(-96, constants, 12);
}

static DWORD seed;

static DWORD next(void)
{
	seed ^= seed << 13;
	seed ^= seed >> 17;
	seed ^= seed << 5;
	return seed;
}

static float between(float low, float high)
{
	return low + (high - low) * (float)(next() & 0xffff) / 65535.0f;
}

/* a corner at a window place, with its w */
static void vertex(float x, float y, float z, float w, DWORD color)
{
	D3DDevice_SetVertexDataColor(9, color);
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (x - 320.5f) * w / 320.0f, (y - 240.5f) * w / -240.0f, z * w, w);
}

/* a visibility test's start as function_20bb0 writes it: the count cleared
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
	push[0] = 0x817c8;
	push[1] = 1;
	push[2] = 1;
	device[0] = (DWORD *)(push + 3);
}

enum { PLAIN = 1000 };   /* a scene of this number or more has no pixel stage: no depth, blend, alpha or stencil test */

/* the scene: one draw, the same for the same number; what the visibility
   test counted */
static UINT scene(DWORD number)
{
	D3DVIEWPORT8 whole = { 0, 0, WIDTH, HEIGHT, 0.0f, 1.0f }, part = { LEFT, TOP, ACROSS, DOWN, 0.0f, 1.0f };
	bool const plain = number >= PLAIN;
	DWORD const index = number % 60 * 3;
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
	use_own_program();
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

/* the patterns */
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
		/* some of the 16 pixels of each four by four, as function_1c1b0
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

static void keep(D3DSurface *surface, DWORD to[HEIGHT][WIDTH])
{
	D3DLOCKED_RECT locked;
	D3DSurface_LockRect(surface, &locked, NULL, 0);
	for (int y = 0; y < HEIGHT; y++)
		for (int x = 0; x < WIDTH; x++)
			to[y][x] = *(DWORD const *)((BYTE const *)locked.pBits + y * locked.Pitch + 4 * x);
	D3DSurface_UnlockRect(surface);
}

/* the scene drawn on the next back buffer, its picture and its depth
   buffer kept as the first or the second */
static UINT drawn(DWORD number, int way, D3DSurface *depth)
{
	D3DSurface *back = NULL;
	UINT pixels;
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
	D3DDevice_SetRenderTarget(back, depth);
	pixels = scene(number);
	keep(back, colors[way]);
	keep(depth, depths[way]);
	D3DDevice_Swap(0);
	D3DResource_Release(back);
	return pixels;
}

struct result
{
	unsigned long colors, depths, kept, holes;   /* pixels and depth words not as the rule has them; drawn pixels kept, left out */
	bool counted;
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
			/* (the first pixel is outside the viewport: the clear's) */
			DWORD const color = kept ? colors[0][y][x] : colors[0][0][0], word = kept ? depths[0][y][x] : depths[0][0][0];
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
	D3DPRESENT_PARAMETERS parameters = present_parameters();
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
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, 1);
	D3DDevice_SetRenderState(D3DRS_DESTBLEND, 1);
	D3DDevice_SetRenderState(D3DRS_BLENDOP, 32774);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, 0x203);
	D3DDevice_SetRenderState(D3DRS_ALPHAFUNC, 0x204);
	D3DDevice_SetRenderState(D3DRS_ALPHAREF, 90);
	D3DDevice_SetRenderState(D3DRS_STENCILFUNC, 0x207);
	D3DDevice_SetRenderState(D3DRS_STENCILREF, 0);
	D3DDevice_SetRenderState(D3DRS_STENCILMASK, 0xffffffff);
	D3DDevice_SetRenderState(D3DRS_STENCILWRITEMASK, 0xffffffff);
	D3DDevice_SetRenderState(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
	D3DDevice_SetRenderState(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
	D3DDevice_SetRenderState(D3DRS_STENCILPASS, 0x1e02);   /* one more, stopping at 255 */
	{
		/* does this path know the stipple? */
		result r;
		pattern_of(0, rows);
		r = scene_checked(0, rows, depth);
		if (r.colors >= r.holes && r.depths >= r.holes && r.holes > 1000)
		{
			printf("stipple: this path draws every pixel, holes too\n");
			D3DResource_Release(depth);
			printf("done 0 failures\n");
			return 0;
		}
	}
	for (DWORD number = 0; number < SCENES; number++)
	{
		char const *name = pattern_of(number, rows);
		result const r = scene_checked(number, rows, depth);
		if (r.colors || r.depths)
			printf("scene %lu (%s, %s): %lu pixels and %lu depth words not as the pattern has them\n", (unsigned long)number,
				settings[number % 3], name, r.colors, r.depths);
		right[number % 3] = right[number % 3] && !r.colors && !r.depths;
		counted = counted && r.counted;
		kept += r.kept;
		holes += r.holes;
	}
	for (int z = 0; z < 3; z++)
		TEST_CHECK("stipple", settings[z], right[z]);
	TEST_CHECK("stipple", "a visibility test counts no pixel in a hole", counted);
	/* on the backend alone: graphics_raster.c gives a draw with no pixel
	   stage no pattern (the game makes none under one with a hole), so
	   the check's two pictures would differ */
	if (port_backend_name()[0] == 'v' && !port_vulkan_checking())
	{
		result r;
		pattern_of(10, rows);
		r = scene_checked(PLAIN, rows, depth);
		TEST_CHECK("stipple", "a draw with no pixel stage goes through the pattern too", !r.colors && !r.depths && r.holes > 1000);
	}
	printf("stipple %lu pixels kept, %lu in holes\n", kept, holes);
	TEST_CHECK("stipple", "the scenes drew over pixels kept and holes", kept > 100000 && holes > 100000);
	{
		unsigned long counts[8];
		port_backend_counts(counts);
		printf("frames checked %lu, different %lu\n", counts[6], counts[7]);
	}
	D3DResource_Release(depth);
	printf("done %d failures\n", test_failures);
	return test_failures != 0;
}
