/* port/graphics/faults_test.cpp: the eleven faults a review of the software
   drawing's three files found (lane 1's round 274; mended in round 260 of
   lane 2), a part for each, one for coordinates that are no numbers (the
   black floor of the campaign's fourth level) and one for memory changed
   while queued draws still use it. The program's one word names the part; test.py runs the
   parts side by side, most on the drawing backend too.

   filter   a filter of 3 weighs four texels where a texture is magnified
   kill     alpha kill leaves a pixel whose texel has an alpha of 0
   caster   the same for a draw into the depth buffer alone
   room     the memory the queue's lists hold, during and after long draws
   wrap     the queue's draw numbers past 2^32
   half     and past 2^31, where a signed number turns negative
   sliver   thin triangles' depths and colours lie between their corners'
   zcut     the cut at the depth range, a corner behind the eye among them
   blue     which product's blue goes to its register's alpha
   range    the depth clip control's three values
   sum      the final combiner's V1 + R0 past 1
   self     a draw that reads its own target at other rows
   bias     the depth bias brings a decal before the wall it lies on
   nowhere  a texture coordinate that is no number is a place off the texture
   busy     textures and targets written again behind queued draws
   tint     the rectangle that tints a whole view, placed by five constants
            from register 81 on
   strips   a strip of quads is its quads, however its corners are given

   Each check prints a line of test.h's; a line "note ..." has the counts. */

#include "test.h"

extern "C" void *__cdecl memset(void *block, int value, unsigned int size);
extern "C" int __cdecl strcmp(const char *a, const char *b);
/* graphics_raster.c, for this test: the draws' numbers start at NUMBER
   (asked before the first draw); the bytes of triangles the queue's places
   have room for, and the most they had */
extern "C" void __cdecl port_raster_number_from(unsigned long number);
extern "C" void __cdecl port_raster_lists_bytes(unsigned long bytes[2]);

enum
{
	WIDTH = 640, HEIGHT = 480
};

static D3DPRESENT_PARAMETERS present_parameters(void)
{
	D3DPRESENT_PARAMETERS parameters;
	memset(&parameters, 0, sizeof(parameters));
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

/* outside_test.cpp's program that ends as the game's do, with one move
   more before it: v2 to the first texture coordinate output (9) */
static void use_own_program(void)
{
	static DWORD own[1 + 4 * 5];
	DWORD *words = own + 1;
	float constants[48];
	own[0] = 5u << 16;
	words[0] = 0;
	words[1] = (1u << 21) | (2u << 9) | 0x1bu;
	words[2] = 2u << 26;
	words[3] = (0xfu << 12) | (1u << 11) | (9u << 3);
	words += 4;
	words[0] = 0;
	words[1] = (1u << 21) | (9u << 9) | 0x1bu;
	words[2] = 2u << 26;
	words[3] = (0xfu << 12) | (1u << 11) | (3u << 3);
	words[4] = 0;
	words[5] = (1u << 21) | (0u << 9) | 0x1bu;
	words[6] = 2u << 26;
	words[7] = (0xfu << 24) | (12u << 20);
	words[8] = 0;
	words[9] = (3u << 25) | (2u << 21) | (10u << 13) | 0x1bu;
	words[10] = (12u << 28) | (1u << 26) | (3u << 11) | (0x1bu << 17) | (0xffu << 2) | 3u;
	words[11] = (1u << 28) | (1u << 16) | (0xeu << 12) | (1u << 11) | (0u << 3);
	words[12] = 0;
	words[13] = (4u << 21) | (11u << 13) | 0x1bu;
	words[14] = (12u << 28) | (1u << 26) | (1u << 11) | (1u << 13) | (0xffu << 17) | (0x1bu << 2);
	words[15] = (3u << 28) | (0xeu << 12) | (1u << 11) | (0u << 3) | 1u;
	D3DDevice_LoadVertexShaderProgram(own, 0);
	D3DDevice_SelectVertexShaderDirect(NULL, 0);
	memset(constants, 0, sizeof(constants));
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

/* a corner at a window place (its w 1), its colour and its first stage's
   coordinates */
static void corner(float x, float y, float z, DWORD color, float u, float v)
{
	D3DDevice_SetVertexDataColor(9, color);
	D3DDevice_SetVertexData4f(2, u, v, 0.0f, 1.0f);
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (x - 320.0f) / 320.0f, (240.0f - y) / 240.0f, z, 1.0f);
}

/* a rectangle of the window, the coordinates U0, V0 to U1, V1 across it */
static void sheet(float x0, float y0, float x1, float y1, float z, DWORD color, float u0, float v0, float u1, float v1)
{
	D3DDevice_Begin(D3DPT_QUADLIST);
	corner(x0, y0, z, color, u0, v0);
	corner(x1, y0, z, color, u1, v0);
	corner(x1, y1, z, color, u1, v1);
	corner(x0, y1, z, color, u0, v1);
	D3DDevice_End();
}

static D3DSurface *back, *depth;
static DWORD g_pixels[WIDTH * HEIGHT];
static D3DPIXELSHADERDEF g_def;

static int start(void)
{
	D3DPRESENT_PARAMETERS parameters = present_parameters();
	void *device = 0;
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters, (D3DDevice **)&device);
	if (!device)
	{
		printf("FAIL faults no device\n");
		return 0;
	}
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
	D3DDevice_GetDepthStencilSurface(&depth);
	D3DDevice_SetRenderTarget(back, depth);
	use_own_program();
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	return 1;
}

static void viewport(DWORD w, DWORD h)
{
	D3DVIEWPORT8 v = { 0, 0, w, h, 0.0f, 1.0f };
	D3DDevice_SetViewport(&v);
}

static void clear_all(DWORD color)
{
	viewport(WIDTH, HEIGHT);
	D3DDevice_Clear(0, NULL, 0xf3, color, 1.0f, 0);
}

static void read_back(void)
{
	port_backend_read_back_buffer((unsigned char *)g_pixels, sizeof(g_pixels));
}

static void depth_states(DWORD test, DWORD function, DWORD write, DWORD control)
{
	D3DDevice_SetRenderState(D3DRS_ZENABLE, test);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, function);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, write);
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, control);
}

static void stage_states(DWORD filter, DWORD address)
{
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSU, address);
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSV, address);
	D3DDevice_SetTextureStageState(0, D3DTSS_MAGFILTER, filter);
	D3DDevice_SetTextureStageState(0, D3DTSS_MINFILTER, filter);
	D3DDevice_SetTextureStageState(0, D3DTSS_MIPFILTER, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_MAXANISOTROPY, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_MIPMAPLODBIAS, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_MAXMIPLEVEL, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_COLORSIGN, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_ALPHAKILL, 0);
}

/* one register's colour and alpha as the pixel's (final combiner D and G) */
static void one_register(DWORD modes, DWORD reg)
{
	memset(&g_def, 0, sizeof(g_def));
	g_def.PSTextureModes = modes;
	g_def.PSCombinerCount = 0x11100;
	g_def.PSFinalCombinerInputsABCD = reg;
	g_def.PSFinalCombinerInputsEFG = (0x10 | reg) << 8;
	D3DDevice_SetPixelShaderProgram(&g_def);
}

/* a texture of rows of 32-bit texels, and its texels written */
static D3DTexture *texture_of(DWORD side)
{
	return D3DDevice_CreateTexture2(side, side, 1, 1, 0, (D3DFORMAT)0x12, D3DRTYPE_TEXTURE);
}

static void fill(D3DTexture *t, int side, DWORD (*texel)(int x, int y))
{
	D3DLOCKED_RECT r;
	D3DTexture_LockRect(t, 0, &r, NULL, 0);
	for (int y = 0; y < side; y++)
		for (int x = 0; x < side; x++)
			((DWORD *)((BYTE *)r.pBits + y * r.Pitch))[x] = texel(x, y);
	D3DTexture_UnlockRect(t, 0);
}

/* ---- filter ---- */

static DWORD board_texel(int x, int y)
{
	return (x ^ y) & 1 ? 0xffffffffu : 0xff000000u;
}

static void filter_part(void)
{
	static DWORD pictures[4][WIDTH * HEIGHT];
	D3DTexture *t = texture_of(16);
	long point = 0, linear = 0, control = 0;
	fill(t, 16, board_texel);
	for (int filter = 1; filter <= 3; filter++)
	{
		clear_all(0xff000000);
		stage_states(filter, 3);
		D3DDevice_SetTextureStageState(0, D3DTSS_MAXANISOTROPY, filter == 3 ? 4 : 0);
		one_register(1, 8);
		D3DDevice_SetTexture(0, t);
		sheet(100, 100, 420, 420, 0.5f, 0xffffffff, 0.5f, 0.5f, 15.5f, 15.5f);
		read_back();
		for (int i = 0; i < WIDTH * HEIGHT; i++)
			pictures[filter][i] = g_pixels[i];
	}
	for (int i = 0; i < WIDTH * HEIGHT; i++)
	{
		control += pictures[1][i] != pictures[2][i];
		point += pictures[3][i] != pictures[1][i];
		linear += pictures[3][i] != pictures[2][i];
	}
	printf("note of 102400 pixels: filter 1 and 2 differ at %ld, 3 and 1 at %ld, 3 and 2 at %ld\n", control, point, linear);
	TEST_CHECK("filter", "control: the point and the linear filter give two pictures", control > 50000);
	TEST_CHECK("filter", "3 weighs the four texels as 2 does where the texture is magnified", linear == 0);
}

/* ---- kill, caster ---- */

static DWORD half_clear_texel(int x, int y)
{
	(void)y;
	return x < 32 ? 0x00ff0000u : 0xff00ff00u;
}

static DWORD faint_texel(int x, int y)
{
	(void)y;
	return x < 32 ? 0x00ff0000u : 0x0100ff00u;
}

/* BLENDS: with the blend on (one, zero: the same colours), so the draw is
   one of each kind the pixel's steps have */
static void kill_part(void)
{
	D3DTexture *t = texture_of(64);
	DWORD seen[2][2];
	fill(t, 64, half_clear_texel);
	for (int blends = 0; blends < 2; blends++)
	{
		D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, blends);
		D3DDevice_SetRenderState(D3DRS_SRCBLEND, 1);
		D3DDevice_SetRenderState(D3DRS_DESTBLEND, 0);
		D3DDevice_SetRenderState(D3DRS_BLENDOP, 0x8006);
		for (int on = 0; on < 2; on++)
		{
			clear_all(0xff102030);
			stage_states(D3DTEXF_POINT, 3);
			D3DDevice_SetTextureStageState(0, D3DTSS_ALPHAKILL, on ? 4 : 0);
			one_register(1, 8);
			D3DDevice_SetTexture(0, t);
			sheet(100, 100, 164, 164, 0.5f, 0xffffffff, 0, 0, 64, 64);
			read_back();
			seen[on][0] = g_pixels[130 * WIDTH + 110];
			seen[on][1] = g_pixels[130 * WIDTH + 150];
		}
		printf("note blend %d, texel alpha 0: off %08lx, on %08lx; alpha 1: off %08lx, on %08lx\n", blends, seen[0][0], seen[1][0],
			seen[0][1], seen[1][1]);
		TEST_CHECK("kill", "control: off, both halves are drawn", seen[0][0] == 0x00ff0000 && seen[0][1] == 0xff00ff00);
		TEST_CHECK("kill", "on, a texel of alpha 1 is drawn", seen[1][1] == 0xff00ff00);
		TEST_CHECK("kill", "on, a texel of alpha 0 leaves the pixel", seen[1][0] == 0xff102030);
	}
	/* from the middle of the last texel of alpha 0 to that of the first of
	   alpha 1 (of 255) over 100 pixels, filtered */
	fill(t, 64, faint_texel);
	clear_all(0xff102030);
	stage_states(D3DTEXF_LINEAR, 3);
	D3DDevice_SetTextureStageState(0, D3DTSS_ALPHAKILL, 4);
	D3DDevice_SetTexture(0, t);
	sheet(100, 100, 200, 164, 0.5f, 0xffffffff, 31.5f, 0, 32.5f, 64);
	read_back();
	long left = 0, last = -1;
	for (int x = 0; x < 100; x++)
		if (g_pixels[130 * WIDTH + 100 + x] == 0xff102030)
			left++, last = x;
	printf("note of 100 pixels from alpha 0 to 1 of 255: %ld left out, the last the %ldth\n", left, last);
	TEST_CHECK("kill", "on, a filtered alpha is left out where it is nearest to 0, half the way to 1", left >= 49 &&
		left <= 51 && last == left - 1);
}

static void caster_part(void)
{
	D3DTexture *t = texture_of(64);
	fill(t, 64, half_clear_texel);
	for (int kill = 0; kill < 2; kill++)
	{
		D3DLOCKED_RECT r;
		long clear = 0, full = 0;
		clear_all(0xff000000);
		stage_states(D3DTEXF_POINT, 3);
		D3DDevice_SetTextureStageState(0, D3DTSS_ALPHAKILL, kill ? 4 : 0);
		one_register(1, 8);
		D3DDevice_SetTexture(0, t);
		D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0);
		depth_states(1, 0x203, 1, 1);
		sheet(100, 100, 420, 420, 0.25f, 0xffffffff, 0, 0, 64, 64);
		D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
		D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
		read_back();
		D3DSurface_LockRect(depth, &r, NULL, 0);
		for (int y = 110; y < 410; y++)
			for (int x = 110; x < 410; x++)
			{
				DWORD z = ((DWORD *)((BYTE *)r.pBits + y * r.Pitch))[x] >> 8;
				clear += x < 255 && z != 0xffffff;
				full += x > 265 && z != 0xffffff;
			}
		D3DSurface_UnlockRect(depth);
		printf("note kill %d: depth written at %ld pixels of clear texels, %ld of the others\n", kill * 4, clear, full);
		TEST_CHECK("caster", kill ? "with the kill the texture's full half still casts" : "control: without the kill both halves cast",
			full == 144 * 300 && (kill || clear == 145 * 300));
		if (kill)
			TEST_CHECK("caster", "with the kill no clear texel writes a depth", clear == 0);
	}
}

/* ---- room, wrap: the queue ---- */

/* one draw of COUNT small triangles */
static void many(int count, DWORD color)
{
	D3DDevice_Begin(D3DPT_TRIANGLELIST);
	for (int i = 0; i < count; i++)
	{
		float x = (float)(i % 600), y = (float)(i / 600);
		corner(x, y, 0.5f, color, 0, 0);
		corner(x + 1, y, 0.5f, color, 0, 0);
		corner(x, y + 1, 0.5f, color, 0, 0);
	}
	D3DDevice_End();
}

static void room_part(void)
{
	unsigned long after[2], again[2];
	long wrong = 0;
	one_register(0, 4);
	clear_all(0xff000000);
	/* more long draws than the queue has places, in a row */
	for (int d = 0; d < 280; d++)
		many(8200, 0xff000000u + d);
	read_back();
	for (int i = 0; i < 8200; i++)
		wrong += g_pixels[(i / 600) * WIDTH + i % 600] != 0xff000000u + 279;
	port_raster_lists_bytes(after);
	for (int d = 0; d < 600; d++)
		sheet(10, 10, 40, 40, 0.5f, 0xffffffff, 0, 0, 0, 0);
	read_back();
	port_raster_lists_bytes(again);
	printf("note 280 draws of 8200 triangles: the queue's lists had %lu MB at most, %lu MB after 600 small draws\n",
		after[1] >> 20, again[0] >> 20);
	TEST_CHECK("room", "the queue's lists stay under 272 MB while long draws follow each other", after[1] <= 272ul << 20);
	TEST_CHECK("room", "and under 136 MB once small draws have gone round the queue", again[0] <= 136ul << 20);
	TEST_CHECK("room", "the last long draw's pixels are all there", wrong == 0);
}

static DWORD blended_frames(void)
{
	DWORD sum = 2166136261u;
	seed = 88172645u;
	for (int frame = 0; frame < 3; frame++)
	{
		clear_all(0xff000000);
		for (int i = 0; i < 300; i++)
		{
			float x = (float)(next() % 200), y = (float)(next() % 160);
			sheet(x, y, x + 400, y + 300, 0.5f, 0x40000000u | (next() >> 8), 0, 0, 0, 0);
		}
		read_back();
		for (int i = 0; i < WIDTH * HEIGHT; i++)
			sum = (sum ^ g_pixels[i]) * 16777619u;
	}
	return sum;
}

/* main had the numbers start 400 before the place they go round (or turn
   negative): the first 900 draws go across it, the same again after it */
static void wrap_part(void)
{
	DWORD across, after;
	one_register(0, 4);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, 0x302);
	D3DDevice_SetRenderState(D3DRS_DESTBLEND, 0x303);
	D3DDevice_SetRenderState(D3DRS_BLENDOP, 0x8006);
	across = blended_frames();
	after = blended_frames();
	printf("note 900 blended draws across the number's end: %08lx, after it: %08lx\n", across, after);
	TEST_CHECK("wrap", "the draws go on across the number's end, and the picture is the one after it", across == after);
}

/* ---- sliver ---- */

static void sliver_part(void)
{
	static DWORD words[WIDTH * HEIGHT];
	one_register(0, 4);
	seed = 2463534242u;
	for (int ws = 1; ws <= 2; ws++)
	{
		long total = 0, out_colour = 0, out_depth = 0, worst_c = 0, worst_d = 0;
		long const lo = (long)(0.4f * 16777215.0f), hi = (long)(0.6f * 16777215.0f);
		for (int n = 0; n < 120; n++)
		{
			depth_states(1, 0x207, 1, 0x10);
			clear_all(0x00000000);
			for (int k = 0; k < 24; k++)
			{
				/* a sliver in a cell of its own: long, a few 256ths of a pixel to half a pixel wide */
				float ax = 100.0f * (k % 6) + 10.0f + (next() % 1024) / 1024.0f, ay = 110.0f * (k / 6) + 8.0f + (next() % 1024) / 1024.0f;
				float bx = ax + 80.0f, by = ay + (next() % 90), t = (next() % 1000) / 1000.0f, wide = (1 + next() % 512) / 1024.0f;
				float const xs[3] = { ax, bx, ax + (bx - ax) * t - wide }, ys[3] = { ay, by, ay + (by - ay) * t + wide };
				D3DDevice_Begin(D3DPT_TRIANGLELIST);
				for (int i = 0; i < 3; i++)
				{
					float w = ws == 2 ? 1.0f + i : 1.0f;
					D3DDevice_SetVertexDataColor(9, 0xff000000u | (i == 2 ? 0x90u : 0x70u) * 65793u);
					D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (xs[i] - 320.0f) / 320.0f * w, (240.0f - ys[i]) / 240.0f * w,
						(i == 2 ? 0.6f : 0.4f) * w, w);
				}
				D3DDevice_End();
			}
			read_back();
			port_backend_read_depth_buffer((unsigned char *)words, sizeof(words));
			for (long i = 0; i < WIDTH * HEIGHT; i++)
				if (g_pixels[i] >> 24)
				{
					long c = g_pixels[i] & 0xff, d = words[i] >> 8;
					long e = c < 0x70 ? 0x70 - c : c > 0x90 ? c - 0x90 : 0;
					total++;
					out_colour += e > 1;
					worst_c = e > worst_c ? e : worst_c;
					e = d < lo ? lo - d : d > hi ? d - hi : 0;
					out_depth += e > 16777;
					worst_d = e > worst_d ? e : worst_d;
				}
		}
		printf("note %s: %ld pixels; colour outside the corners' at %ld (%ld steps at most); depth more than a 1000th of the "
			"range outside at %ld (%.4f of the range at most)\n", ws == 1 ? "one w" : "three ws", total, out_colour, worst_c,
			out_depth, (double)worst_d / 16777215.0);
		TEST_CHECK("sliver", ws == 1 ? "one w: colours between the corners'" : "three ws: colours between the corners'", out_colour == 0);
		TEST_CHECK("sliver", ws == 1 ? "one w: depths between the corners'" : "three ws: depths between the corners'", out_depth == 0);
	}
}

/* ---- zcut, range ---- */

/* one triangle at a time on z with the depth clip control at 1, against the
   pixels it covers before the eye with a depth in the range, worked out at
   each pixel's centre from its corners before the division */
static void zcut_part(void)
{
	one_register(0, 4);
	depth_states(1, 0x207, 1, 1);
	for (int behind = 0; behind < 2; behind++)
	{
		int wrong = 0, drawn = 0;
		seed = 88172645u;
		for (int n = 0; n < 120; n++)
		{
			float x[3], y[3], z[3], w[3];
			double m[3][3], v[3][3], zc[3], det;
			long exact = 0, missing = 0, extra = 0;
			clear_all(0);
			for (int c = 0; c < 3; c++)
			{
				x[c] = between(100, 540), y[c] = between(80, 400), z[c] = between(-0.3f, 1.3f);
				w[c] = between(100, 4000);
				if (behind && c == n % 3)
					w[c] = -w[c];
			}
			D3DDevice_Begin(D3DPT_TRIANGLELIST);
			for (int c = 0; c < 3; c++)
			{
				D3DDevice_SetVertexDataColor(9, 0xff406080u + c * 0x102030);
				D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (x[c] - 320.0f) * w[c] / 320.0f, (240.0f - y[c]) * w[c] / 240.0f, z[c] * w[c],
					w[c]);
				m[0][c] = x[c] * (double)w[c], m[1][c] = y[c] * (double)w[c], m[2][c] = w[c];
				zc[c] = (double)(z[c] * w[c]);
			}
			D3DDevice_End();
			read_back();
			det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
				m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
			for (int i = 0; i < 3; i++)
				for (int j = 0; j < 3; j++)
				{
					int a1 = (j + 1) % 3, a2 = (j + 2) % 3, b1 = (i + 1) % 3, b2 = (i + 2) % 3;
					v[i][j] = (m[a1][b1] * m[a2][b2] - m[a1][b2] * m[a2][b1]) / det;
				}
			for (int py = 0; py < HEIGHT; py++)
				for (int px = 0; px < WIDTH; px++)
				{
					double at = 0;
					int in = 1, got = g_pixels[py * WIDTH + px] != 0;
					for (int i = 0; i < 3; i++)
					{
						double b = v[i][0] * px + v[i][1] * py + v[i][2];
						in &= b >= 0;
						at += b * zc[i];
					}
					in &= at >= 0 && at <= 1;
					exact += in;
					missing += in && !got;
					extra += !in && got;
				}
			drawn += exact > 0;
			if (missing > 1000 || extra > 1000)
			{
				if (wrong++ < 4)
					printf("note wrong %d: %ld pixels of the triangle, %ld of them not drawn, %ld drawn outside it\n", n, exact, missing,
						extra);
			}
		}
		printf("note %s: %d of 120 wrong, %d with pixels\n", behind ? "a corner behind the eye" : "before the eye", wrong, drawn);
		TEST_CHECK("zcut", behind ? "each triangle with a corner behind the eye draws the pixels it covers (within 1,000)" :
			"each triangle before the eye draws the pixels it covers (within 1,000)", wrong == 0 && drawn > 60);
	}
}

static void range_part(void)
{
	static DWORD const values[] = { 1, 0x10, 0 };
	one_register(0, 4);
	for (int k = 0; k < 3; k++)
	{
		long in = 0, out = 0;
		clear_all(0xff000000);
		depth_states(1, 0x207, 1, values[k]);
		/* its z from -0.5 at the left to 1.5 at the right */
		D3DDevice_Begin(D3DPT_QUADLIST);
		corner(100, 100, -0.5f, 0xffffffff, 0, 0);
		corner(500, 100, 1.5f, 0xffffffff, 0, 0);
		corner(500, 200, 1.5f, 0xffffffff, 0, 0);
		corner(100, 200, -0.5f, 0xffffffff, 0, 0);
		D3DDevice_End();
		read_back();
		for (int y = 100; y < 200; y++)
			for (int x = 100; x < 500; x++)
				if (g_pixels[y * WIDTH + x] == 0xffffffff)
					(x >= 200 && x < 400 ? in : out)++;
		printf("note control %02lx: %ld pixels in the range, %ld outside it\n", values[k], in, out);
		if (values[k] == 0x10)
			TEST_CHECK("range", "0x10 holds the pixels outside the range at its ends", in == 20000 && out == 20000);
		else
			TEST_CHECK("range", values[k] ? "1 leaves out the pixels outside the range" : "0 leaves them out too (no clamp asked)",
				in > 19700 && out < 300);
	}
	/* the same with the depth test on w: a rectangle past the far plane,
	   as the sky's, over a cleared depth and over a nearer one */
	D3DDevice_SetDepthClipPlanes(100.0f, 16777215.0f, D3DSDCP_SET_VERTEXPROGRAM_PLANES);
	for (int k = 0; k < 3; k++)
	{
		long past = 0, over = 0;
		clear_all(0xff000000);
		for (int far_one = 0; far_one < 2; far_one++)
		{
			float w = far_one ? 3.0e7f : 1.0e6f, left = far_one ? 100.0f : 300.0f;
			DWORD color = far_one ? 0xffffffffu : 0xff00ff00u;
			depth_states(2, 0x203, !far_one, far_one ? values[k] : 0);
			D3DDevice_Begin(D3DPT_QUADLIST);
			for (int c = 0; c < 4; c++)
			{
				float x = c == 1 || c == 2 ? 500.0f : left, y = c > 1 ? 200.0f : 100.0f;
				D3DDevice_SetVertexDataColor(9, color);
				D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (x - 320.0f) / 320.0f * w, (240.0f - y) / 240.0f * w, 0.5f * w, w);
			}
			D3DDevice_End();
		}
		read_back();
		for (int y = 100; y < 200; y++)
			for (int x = 100; x < 500; x++)
				if (g_pixels[y * WIDTH + x] == 0xffffffff)
					(x < 300 ? past : over)++;
		printf("note control %02lx on w: %ld pixels past the far plane, %ld over a nearer one\n", values[k], past, over);
		if (values[k] == 0x10)
			TEST_CHECK("range", "on w, 0x10 holds what lies past the far plane at the end, behind what is nearer",
				past == 20000 && over == 0);
		else
			TEST_CHECK("range", "on w, without it what lies past the far plane is left out", past == 0 && over == 0);
	}
}

/* ---- blue, sum: the combiners ---- */

static void blue_part(void)
{
	/* A x B: constant 0 (blue 0x40) to r0; C x D: constant 1 (blue 0xc0) to r1 */
	static struct { DWORD bit, reg, want; char const *name; } const cases[] = {
		{ 0, 0xd, 0x00, "control: no bit, r1's alpha stays 0" },
		{ 0x80000, 0xc, 0x40, "0x80000: A x B's blue in r0's alpha" },
		{ 0x80000, 0xd, 0x00, "0x80000: r1's alpha stays 0" },
		{ 0x40000, 0xd, 0xc0, "0x40000: C x D's blue in r1's alpha" },
		{ 0x40000, 0xc, 0x00, "0x40000: r0's alpha stays 0 (no texture)" } };
	for (int i = 0; i < 5; i++)
	{
		DWORD got;
		clear_all(0);
		memset(&g_def, 0, sizeof(g_def));
		g_def.PSCombinerCount = 0x11101;
		g_def.PSConstant0[0] = 0x11102040;
		g_def.PSConstant1[0] = 0x226080c0;
		g_def.PSRGBInputs[0] = 0x01200220;
		g_def.PSAlphaInputs[0] = 0x11301230;
		/* (the alpha half writes nothing: a write of its own would come after) */
		g_def.PSRGBOutputs[0] = 0xdu | 0xcu << 4 | cases[i].bit;
		/* the register's alpha as the colour */
		g_def.PSFinalCombinerInputsABCD = 0x10 | cases[i].reg;
		g_def.PSFinalCombinerInputsEFG = (0x10 | cases[i].reg) << 8;
		D3DDevice_SetPixelShaderProgram(&g_def);
		sheet(100, 100, 300, 300, 0.5f, 0xffffffff, 0, 0, 0, 0);
		read_back();
		got = g_pixels[200 * WIDTH + 200] & 0xff;
		printf("note bit %05lx register %lx: %02lx, wanted %02lx\n", cases[i].bit, cases[i].reg, got, cases[i].want);
		TEST_CHECK("blue", cases[i].name, got == cases[i].want);
	}
}

static DWORD summed(DWORD flags, DWORD abcd)
{
	clear_all(0xff000000);
	memset(&g_def, 0, sizeof(g_def));
	g_def.PSCombinerCount = 0x11101;
	g_def.PSRGBInputs[0] = 0x04200000;     /* V0 times 1 (zero, inverted) */
	g_def.PSRGBOutputs[0] = 0xc0;          /* into R0 */
	g_def.PSFinalCombinerInputsABCD = abcd;
	g_def.PSFinalCombinerInputsEFG = 0x2000 | flags;
	g_def.PSFinalCombinerConstant0 = 0xff808080;
	D3DDevice_SetPixelShaderProgram(&g_def);
	sheet(100, 100, 200, 200, 0.5f, 0xffffffff, 0, 0, 0, 0);
	read_back();
	return g_pixels[150 * WIDTH + 150] & 0xffffff;
}

static void sum_part(void)
{
	/* A the constant (a half), B the sum: V1 (0, inverted by 0x40: 1) + R0 (1) */
	DWORD open = summed(0x40, 0x010e0000), held = summed(0xc0, 0x010e0000), alone = summed(0x40, 0x0000000e);
	/* the constant times the sum's inverse: 0 either way */
	DWORD inverse = summed(0x40, 0x012e0000);
	printf("note a half times the sum: no flag %06lx, flag %06lx; the sum alone %06lx; a half times its inverse %06lx\n", open, held,
		alone, inverse);
	TEST_CHECK("sum", "control: with the flag a half times the sum is a half", held == 0x808080);
	TEST_CHECK("sum", "control: the sum alone is white", alone == 0xffffff);
	TEST_CHECK("sum", "control: its inverse is no less than 0", inverse == 0);
	TEST_CHECK("sum", "without the flag a half times 1 + 1 is 1", open == 0xffffff);
}

/* ---- nowhere ---- */

static DWORD dark_texel(int x, int y)
{
	return 0xff000000u | (x * 1000 + y);
}

/* a square of two triangles, its coordinates U at the corners CORNERS names
   and 0.5 at the others, the corners' ws 1 or each its own */
static void square_with(DWORD bits, int corners, int apart)
{
	static float const at[4][2] = { { 100, 100 }, { 300, 100 }, { 300, 300 }, { 100, 300 } };
	union { DWORD bits; float number; } const place = { bits };
	float u = place.number;
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
	{
		float w = apart ? 1.0f + i * 0.75f : 1.0f, c = corners & (1 << i) ? u : 0.5f;
		D3DDevice_SetVertexDataColor(9, 0xffffffff);
		D3DDevice_SetVertexData4f(2, c, c, c, corners & (1 << i) && bits != 0xce800000u ? u : 1.0f);
		D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (at[i][0] - 320.0f) / 320.0f * w, (240.0f - at[i][1]) / 240.0f * w, 0.5f * w, w);
	}
	D3DDevice_End();
}

static long nowhere_apart(DWORD bits, int corners, int apart, DWORD address, DWORD wanted)
{
	long wrong = 0;
	clear_all(0xff204060);
	stage_states(D3DTEXF_LINEAR, address);
	D3DDevice_SetTextureStageState(0, D3DTSS_BORDERCOLOR, 0x00ffffff);
	square_with(bits, corners, apart);
	read_back();
	for (int y = 110; y < 290; y++)
		for (int x = 110; x < 290; x++)
			wrong += (g_pixels[y * WIDTH + x] & 0xffffff) != wanted;
	return wrong;
}

static void nowhere_part(void)
{
	/* not a number, either sign; infinite, either sign; and -2^30, a number */
	static struct { DWORD bits; char const *name; } const kinds[] = { { 0xce800000u, "control: a place far off the texture" },
		{ 0x7fc00000u, "not a number" }, { 0xffc00000u, "not a number, the sign set" }, { 0x7f800000u, "infinite" },
		{ 0xff800000u, "infinite, below 0" } };
	D3DTexture *t = texture_of(16);
	fill(t, 16, dark_texel);
	one_register(1, 8);
	D3DDevice_SetTexture(0, t);
	/* the picture times the texel, as the game darkens a floor with a shadow */
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, 0x306);
	D3DDevice_SetRenderState(D3DRS_DESTBLEND, 0);
	D3DDevice_SetRenderState(D3DRS_BLENDOP, 0x8006);
	for (unsigned k = 0; k < sizeof(kinds) / sizeof(kinds[0]); k++)
	{
		/* the white border leaves the picture; clamped, the first texel (0) blackens it */
		long flat = nowhere_apart(kinds[k].bits, 15, 0, 4, 0x204060), deep = nowhere_apart(kinds[k].bits, 15, 1, 4, 0x204060);
		long clamp = nowhere_apart(kinds[k].bits, 15, 1, 3, 0), one = k ? nowhere_apart(kinds[k].bits, 1 | 4, 1, 4, 0x204060) : 0;
		printf("note %s: pixels not left as they were: %ld at one w, %ld at three, %ld with two corners of four; "
			"clamped, not the first texel's: %ld\n", kinds[k].name, flat, deep, one, clamp);
		TEST_CHECK("nowhere", kinds[k].name, flat == 0 && deep == 0 && one == 0);
	}
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetTexture(0, NULL);
}

/* ---- self, busy: memory read and written ---- */

enum { SIDE = 256 };

static DWORD row_texel(int x, int y)
{
	(void)x;
	return 0xff000000u | (y * 65793u);
}

static void self_part(void)
{
	static DWORD first[SIDE * SIDE];
	static int const shifts[] = { 0, 40, -40 };
	static char const *const same[] = { "control: its own rows, the same picture every time", "40 rows down: the same picture every time",
		"40 rows up: the same picture every time" };
	static char const *const before[] = { "control: its own rows, every pixel as it was", "40 rows down: the pixels from before the draw",
		"40 rows up: the pixels from before the draw" };
	D3DTexture *t = texture_of(SIDE);
	D3DSurface *level = D3DTexture_GetSurfaceLevel2(t, 0);
	for (int s = 0; s < 3; s++)
	{
		int apart = 0, wrong = 0;
		long worst = 0;
		for (int run = 0; run < 40; run++)
		{
			D3DLOCKED_RECT r;
			long bad = 0, other = 0;
			fill(t, SIDE, row_texel);
			D3DDevice_SetRenderTarget(level, NULL);
			viewport(SIDE, SIDE);
			stage_states(D3DTEXF_POINT, 3);
			one_register(1, 8);
			D3DDevice_SetTexture(0, t);
			sheet(48, 48, 208, 208, 0.5f, 0xffffffff, 48, 48.0f + shifts[s], 208, 208.0f + shifts[s]);
			D3DDevice_SetTexture(0, NULL);
			D3DDevice_SetRenderTarget(back, depth);
			D3DTexture_LockRect(t, 0, &r, NULL, 0);
			for (int y = 0; y < SIDE; y++)
				for (int x = 0; x < SIDE; x++)
				{
					DWORD got = ((DWORD *)((BYTE *)r.pBits + y * r.Pitch))[x];
					int in = x >= 48 && x < 208 && y >= 48 && y < 208;
					bad += got != row_texel(x, in ? y + shifts[s] : y);
					if (!run)
						first[y * SIDE + x] = got;
					other += first[y * SIDE + x] != got;
				}
			D3DTexture_UnlockRect(t, 0);
			wrong += bad != 0;
			apart += other != 0;
			worst = bad > worst ? bad : worst;
		}
		printf("note shift %d: %d of 40 runs hold a pixel that is not the target's from before the draw (%ld at most), %d differ "
			"from the first run\n", shifts[s], wrong, worst, apart);
		TEST_CHECK("self", same[s], apart == 0);
		TEST_CHECK("self", before[s], wrong == 0);
	}
}

static DWORD busy_color;

static DWORD busy_texel(int x, int y)
{
	(void)x;
	(void)y;
	return busy_color;
}

static long unlike(DWORD want, int to_x)
{
	long n = 0;
	for (int y = 0; y < HEIGHT; y++)
		for (int x = 0; x < to_x; x++)
			n += g_pixels[y * WIDTH + x] != want;
	return n;
}

static void busy_part(void)
{
	static char const *const names[4] = { "a texture written again through a lock", "a texture given back and its memory used anew",
		"a target drawn and read in turn", "clears between draws" };
	int bad[4] = { 0, 0, 0, 0 };
	enum { SMALL = 128 };
	for (int run = 0; run < 40; run++)
	{
		DWORD a = 0xff000000u | (run * 40503u & 0xffffff), b = a ^ 0x5a5a5a;
		D3DTexture *t = texture_of(SMALL), *again;
		D3DSurface *level;
		long n;
		/* 0: written again through a lock right after its draws */
		busy_color = a;
		fill(t, SMALL, busy_texel);
		clear_all(0xff000000);
		stage_states(D3DTEXF_LINEAR, 3);
		one_register(1, 8);
		D3DDevice_SetTexture(0, t);
		for (int i = 0; i < 12; i++)
			sheet(0, 0, WIDTH, HEIGHT, 0.5f, 0xffffffff, 0, 0, SMALL, SMALL);
		busy_color = b;
		fill(t, SMALL, busy_texel);
		read_back();
		bad[0] += unlike(a, WIDTH) != 0;
		/* 1: given back right after its draws, a new texture written at once */
		busy_color = a;
		fill(t, SMALL, busy_texel);
		for (int i = 0; i < 12; i++)
			sheet(0, 0, WIDTH, HEIGHT, 0.5f, 0xffffffff, 0, 0, SMALL, SMALL);
		D3DDevice_SetTexture(0, NULL);
		D3DResource_Release((struct D3DResource *)t);
		again = texture_of(SMALL);
		busy_color = b;
		fill(again, SMALL, busy_texel);
		read_back();
		bad[1] += unlike(a, WIDTH) != 0;
		/* 2: a target drawn, read by the next draw, drawn over again, read again */
		level = D3DTexture_GetSurfaceLevel2(again, 0);
		clear_all(0xff000000);
		for (int k = 0; k < 6; k++)
		{
			D3DDevice_SetRenderTarget(level, NULL);
			viewport(SMALL, SMALL);
			one_register(0, 4);
			sheet(0, 0, SMALL, SMALL, 0.5f, a + k * 0x010203, 0, 0, 0, 0);
			D3DDevice_SetRenderTarget(back, depth);
			viewport(WIDTH, HEIGHT);
			one_register(1, 8);
			D3DDevice_SetTexture(0, again);
			sheet(k * 100.0f, 0, k * 100.0f + 100, HEIGHT, 0.5f, 0xffffffff, 0, 0, SMALL, SMALL);
			D3DDevice_SetTexture(0, NULL);
		}
		read_back();
		n = 0;
		for (int y = 0; y < HEIGHT; y++)
			for (int x = 0; x < 600; x++)
				n += g_pixels[y * WIDTH + x] != a + (x / 100) * 0x010203;
		bad[2] += n != 0;
		/* 3: a clear between draws of one target */
		one_register(0, 4);
		for (int k = 0; k < 8; k++)
		{
			clear_all(0xff000000 | k);
			sheet(0, 0, WIDTH, HEIGHT / 2, 0.5f, a + k, 0, 0, 0, 0);
		}
		read_back();
		n = 0;
		for (int y = 0; y < HEIGHT; y++)
			for (int x = 0; x < WIDTH; x++)
				n += g_pixels[y * WIDTH + x] != (y < HEIGHT / 2 ? a + 7 : 0xff000007);
		bad[3] += n != 0;
		D3DResource_Release((struct D3DResource *)level);
		D3DResource_Release((struct D3DResource *)again);
	}
	for (int k = 0; k < 4; k++)
	{
		printf("note %s: %d of 40 runs wrong\n", names[k], bad[k]);
		TEST_CHECK("busy", names[k], bad[k] == 0);
	}
}

/* ---- bias ---- */

/* the wall's 1 / w runs evenly over the window */
static float w_of(float x, float y)
{
	return 1.0f / (1.0f / 9.0e4f + (x - 100.0f) * 3.1e-8f + (y - 100.0f) * 1.7e-8f);
}

/* a rectangle of the wall, NEARER parts of its w before it */
static void wall(float x0, float y0, float x1, float y1, float nearer, DWORD color)
{
	float const xs[4] = { x0, x1, x1, x0 }, ys[4] = { y0, y0, y1, y1 };
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
	{
		float w = w_of(xs[i], ys[i]) * (1.0f - nearer);
		D3DDevice_SetVertexDataColor(9, color);
		D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (xs[i] - 320.0f) / 320.0f * w, (240.0f - ys[i]) / 240.0f * w, 0.0f, w);
	}
	D3DDevice_End();
}

static void bias_part(void)
{
	long lost[2] = { 0, 0 }, all = 0, through = 0;
	one_register(0, 4);
	for (int bias = 0; bias < 2; bias++)
		for (int n = 0; n < 40; n++)
		{
			/* a decal in the wall's plane, cut into other triangles; a post
			   a 50th of the way before the wall stands over its left part */
			float x = 150.3f + n * 1.7f, y = 130.6f + n * 1.3f;
			depth_states(2, 0x203, 1, 0);
			clear_all(0xff000000);
			wall(100, 100, 500, 400, 0, 0xff0000ff);
			wall(x - 5, y - 5, x + 20, y + 95, 0.02f, 0xff00ff00);
			D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
			D3DDevice_SetRenderState(D3DRS_ZBIAS, bias);
			wall(x, y, x + 101.3f, y + 90.7f, 0, 0xffff0000);
			D3DDevice_SetRenderState(D3DRS_ZBIAS, 0);
			read_back();
			for (int py = (int)y + 2; py < (int)y + 88; py++)
				for (int px = (int)x + 2; px < (int)x + 98; px++)
				{
					DWORD got = g_pixels[py * WIDTH + px];
					if (px < (int)x + 18)
						through += got != 0xff00ff00;
					else if (px > (int)x + 22)
					{
						all += bias;
						lost[bias] += got != 0xffff0000;
					}
				}
		}
	printf("note of %ld pixels of the decal the wall it lies on hides %ld without the bias and %ld with it; %ld show through a post "
		"before it\n", all, lost[0], lost[1], through);
	TEST_CHECK("bias", "with the bias every pixel of the decal is drawn", lost[1] == 0);
	TEST_CHECK("bias", "and none where something stands before it", through == 0);
}

/* ---- tint ---- */

/* what screen_flash_draw does to tint a view (a hit, a flash): five vectors from
   register 81 on put a rectangle counted in pixels over the whole of it, and
   the program weighs its corners with the first four. Register r is place
   96 + r, and the count is one of vectors. They are sent anew for each view,
   so a call read otherwise leaves the last view's there */
static void use_tint_program(void)
{
	static DWORD own[1 + 4 * 6];
	DWORD *words = own + 1;
	own[0] = 6u << 16;
	for (DWORD part = 0; part < 4; part++, words += 4)
	{
		/* one part of temporary 12: the place by the row, all four products */
		words[0] = 0;
		words[1] = (7u << 21) | ((96u + 81 + part) << 13) | (0u << 9) | 0x1bu;
		words[2] = (2u << 26) | (3u << 11) | (0x1bu << 17);
		words[3] = ((8u >> part) << 24) | (12u << 20);
	}
	/* and the end of the game's programs, as in use_own_program */
	words[0] = 0;
	words[1] = (3u << 25) | (2u << 21) | (10u << 13) | 0x1bu;
	words[2] = (12u << 28) | (1u << 26) | (3u << 11) | (0x1bu << 17) | (0xffu << 2) | 3u;
	words[3] = (1u << 28) | (1u << 16) | (0xeu << 12) | (1u << 11) | (0u << 3);
	words[4] = 0;
	words[5] = (4u << 21) | (11u << 13) | 0x1bu;
	words[6] = (12u << 28) | (1u << 26) | (1u << 11) | (1u << 13) | (0xffu << 17) | (0x1bu << 2);
	words[7] = (3u << 28) | (0xeu << 12) | (1u << 11) | (0u << 3) | 1u;
	D3DDevice_LoadVertexShaderProgram(own, 0);
	D3DDevice_SelectVertexShaderDirect(NULL, 0);
}

static void tint_part(void)
{
	/* one player's view and the quarter of a split screen's, in this order
	   and back */
	static short const sizes[4][2] = { { 640, 480 }, { 320, 240 }, { 640, 240 }, { 640, 480 } };
	for (int view = 0; view < 4; view++)
	{
		short const width = sizes[view][0], height = sizes[view][1];
		float scale[8] = { width * 0.5f, height * -0.5f, 16777215.0f, 0.0f, width * 0.5f + 0.5f, height * 0.5f + 0.5f, 0.0f, 0.0f };
		float const constants[20] = {
			2.0f * (1.0f / width), 0.0f, 0.0f, -1.0f - 1.0f / width,
			0.0f, -2.0f * (1.0f / height), 0.0f, 1.0f + 1.0f / height,
			0.0f, 0.0f, 0.0f, 0.5f,
			0.0f, 0.0f, 0.0f, 1.0f,
			0.0f, 0.0f, 0.0f, 1.0f
		};
		long in = 0, out = 0;
		clear_all(0xff000000);
		use_tint_program();
		viewport(width, height);
		D3DDevice_SetVertexShaderConstant(-86, scale, 2);
		D3DDevice_SetVertexShaderConstant(81, constants, 5);
		memset(&g_def, 0, sizeof(g_def));
		g_def.PSCombinerCount = 0x11101;
		g_def.PSFinalCombinerInputsABCD = 1;     /* the constant */
		g_def.PSFinalCombinerInputsEFG = 0x1c00;
		g_def.PSFinalCombinerConstant0 = 0xffc02010;
		D3DDevice_SetPixelShaderProgram(&g_def);
		D3DDevice_Begin(D3DPT_TRIANGLEFAN);
		D3DDevice_SetVertexData2s(0, 0, 0);
		D3DDevice_SetVertexData2s(0, width, 0);
		D3DDevice_SetVertexData2s(0, width, height);
		D3DDevice_SetVertexData2s(0, 0, height);
		D3DDevice_End();
		read_back();
		for (int y = 0; y < HEIGHT; y++)
			for (int x = 0; x < WIDTH; x++)
				if ((g_pixels[y * WIDTH + x] & 0xffffff) == 0xc02010)
					x < width && y < height ? in++ : out++;
		printf("note a view of %d x %d: %ld of its pixels tinted, %ld outside it\n", width, height, in, out);
		TEST_CHECK("tint", "the whole of the view is tinted, to its corners, and nothing beside it", in == (long)width * height && out == 0);
	}
	use_own_program();
}

/* ---- strips ---- */

/* in a strip of quads each two corners after the first two make a quad with
   the two before them (the weather's drifting fog is drawn so). Random
   strips, of an odd corner too many, turned either way, past the view's
   edges and behind the eye, some corners named twice: given corner after
   corner and through indices from a stream, each must be the picture its
   triangles give as a plain list */
struct strip_vertex
{
	float place[4];
	DWORD color;
};

static void strip_corner(strip_vertex const *v)
{
	D3DDevice_SetVertexDataColor(9, v->color);
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, v->place[0], v->place[1], v->place[2], v->place[3]);
}

static void strips_part(void)
{
	enum { CORNERS = 14, RUNS = 48 };
	static DWORD want[WIDTH * HEIGHT];
	static D3DResource header;
	static struct { long stream, offset, format; unsigned char flags[2]; short unused; } table[16];
	static DWORD streams[1][3];
	strip_vertex *pool = (strip_vertex *)port_video_alloc(4096, 4096);
	int unlike[2] = { 0, 0 }, blank = 0;
	long lit = 0;
	header.Common = 1;
	header.Data = (DWORD)port_video_physical(pool);
	for (int i = 0; i < 16; i++)
		table[i].format = 2;
	table[0].format = 0x42;
	table[9].format = 0x40;
	table[9].offset = 16;
	streams[0][0] = (DWORD)&header;
	streams[0][1] = sizeof(strip_vertex);
	memset(&g_def, 0, sizeof(g_def));
	g_def.PSCombinerCount = 0x11101;
	g_def.PSFinalCombinerInputsABCD = 4;     /* the corners' colour */
	g_def.PSFinalCombinerInputsEFG = 0x1c00;
	seed = 0x2f6e2b1;
	for (int run = 0; run < RUNS; run++)
	{
		int const count = 4 + (int)(next() % (CORNERS - 3));
		float const past = run & 1 ? 1.6f : 0.95f;
		WORD order[CORNERS];
		long here = 0;
		for (int i = 0; i < CORNERS; i++)
		{
			/* (rows of two, down the view) */
			float const w = run % 3 == 2 && next() % 5 == 0 ? between(-0.6f, 0.4f) : between(0.5f, 3.0f);
			pool[i].place[0] = (i & 1 ? between(0.0f, past) : between(-past, 0.1f)) * w;
			pool[i].place[1] = (past - 2.0f * past * (float)(i / 2) / (float)((count - 1) / 2) + between(-0.1f, 0.1f)) * w;
			pool[i].place[2] = between(0.1f, 0.9f) * w;
			pool[i].place[3] = w;
			pool[i].color = 0xff000000u | (next() & 0xffffffu);
			order[i] = (WORD)(i > 5 && next() % 6 == 0 ? order[next() % (unsigned)i] : i);
		}
		D3DDevice_SetRenderState(D3DRS_CULLMODE, run % 4 == 1 ? D3DCULL_CW : run % 4 == 2 ? D3DCULL_CCW : 0);
		depth_states(run % 5 == 4 ? 2 : 0, 0x203, 1, 0);
		for (int way = 0; way < 3; way++)
		{
			long apart = 0;
			clear_all(0xff000000);
			use_own_program();
			D3DDevice_SetPixelShaderProgram(&g_def);
			if (way == 0)
			{
				D3DDevice_Begin(D3DPT_TRIANGLELIST);
				for (int i = 0; i + 3 < count; i += 2)
				{
					static int const corners[6] = { 0, 1, 3, 0, 3, 2 };
					for (int k = 0; k < 6; k++)
						strip_corner(&pool[order[i + corners[k]]]);
				}
				D3DDevice_End();
			}
			else if (way == 1)
			{
				D3DDevice_Begin((D3DPRIMITIVETYPE)9);
				for (int i = 0; i < count; i++)
					strip_corner(&pool[order[i]]);
				D3DDevice_End();
			}
			else
			{
				D3DDevice_SetVertexShaderInputDirect((D3DVERTEXATTRIBUTEFORMAT *)table, 1, (D3DSTREAM_INPUT *)streams);
				D3DDevice_SetIndices(NULL, 0);
				D3DDevice_DrawIndexedVertices((D3DPRIMITIVETYPE)9, (UINT)count, order);
			}
			read_back();
			for (int i = 0; i < WIDTH * HEIGHT; i++)
				if (way == 0)
				{
					want[i] = g_pixels[i];
					here += (want[i] & 0xffffff) != 0;
				}
				else
					apart += (want[i] ^ g_pixels[i]) != 0;
			if (apart && !unlike[way - 1]++)
				printf("note strip %d of %d corners, way %d: %ld pixels unlike\n", run, count, way, apart);
		}
		lit += here;
		blank += here == 0;
	}
	printf("note %d strips, %ld pixels, %d with none\n", RUNS, lit, blank);
	TEST_CHECK("strips", "strips of quads given corner after corner are their triangles as a list", !unlike[0]);
	TEST_CHECK("strips", "strips of quads through indices are too", !unlike[1]);
	TEST_CHECK("strips", "the strips are to be seen", blank < RUNS / 4 && lit > RUNS * 10000l);
}

int main(int count, char **words)
{
	char const *part = count > 1 ? words[1] : "";
	static struct { char const *name; void (*run)(void); } const parts[] = { { "filter", filter_part }, { "kill", kill_part },
		{ "caster", caster_part },
		{ "room", room_part }, { "wrap", wrap_part }, { "half", wrap_part }, { "sliver", sliver_part }, { "zcut", zcut_part }, { "blue", blue_part },
		{ "range", range_part }, { "sum", sum_part }, { "self", self_part }, { "bias", bias_part },
		{ "nowhere", nowhere_part }, { "busy", busy_part }, { "tint", tint_part },
		{ "strips", strips_part } };
	if (!strcmp(part, "wrap") || !strcmp(part, "half"))
		port_raster_number_from((part[0] == 'w' ? 0ul : 0x80000000ul) - 400);
	if (!start())
		return 1;
	printf("backend %s\n", port_backend_name());
	{
		unsigned i;
		for (i = 0; i < sizeof(parts) / sizeof(parts[0]); i++)
			if (!strcmp(part, parts[i].name))
			{
				parts[i].run();
				break;
			}
		if (i == sizeof(parts) / sizeof(parts[0]))
			TEST_CHECK("faults", "the program's word names a part", 0);
	}
	printf("done %d\n", test_failures);
	return test_end();
}
