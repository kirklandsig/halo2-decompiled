/* This program tests graphics command order, image layouts, memory use, device loss and timing.
   Start at main to see how the first argument selects a test. watch_tests.py supplies the arguments
   and checks the results for test.py. Most runs use host/vulkan_watch.c in place of the host's Vulkan
   loader. It tracks command order and objects still in use. It can simulate devices this machine lacks.

     inside  textures and a lock whose memory holds a newer render target
             somewhere past its first byte: a cube map's second face, a
             chain's second level, the lower half of a texture in rows, and
             that half drawn again and read again with nothing written to the
             memory between (fault 6)
     carry   two targets that share memory cleared in turn, each parked by
             the other (fault 3)
     two     one draw that reads two depth buffers of one size as colours,
             one on each of two stages (fault 7)
     hours   296 textures read in turn while the backend's count of draws
             goes past 32 bits (built with PORT_VK_DRAWS_FROM just before);
             the watch counts the memory allocations made (fault 8)
     room    300 textures read again in each of three frames: none let go
             with the room the backend has, each made again in every frame
             with room for 256 (HALO2_PORT_VULKAN_TEXTURE_ROOM, as the
             hours part has)
     fresh   a new texture in each frame. The software driver must finish
             drawing before the backend creates the next view (WATCH_LOCK).
     kill    the stages' alpha kill, in a draw that writes colour and in one
             that writes the depth alone (fault 11)
     card    says which host device was opened (fault 5: WATCH_CARDS)
     full    more textures than the device has room for, eight to a target:
             the backend goes on (fault 9: WATCH_MB)
     lost    draws, reads back, and ends; the watch says the device is lost on
             the way (fault 10: WATCH_FAIL)
     ends    another thread ends the program during recovery. The watch
             checks for driver calls after the backend shuts down.
     unusable
             a card opens but cannot be used. The test checks that the
             backend keeps trying and spaces out its attempts.
     again   the same with a device that can be opened again:
             frames with a texture, a target drawn anew and read, the depth
             buffer and a visibility test, the frames read back checked
             except those a device was lost in, on whichever path (WATCH_LOST)
     slept   says when it is ready to be stopped from outside; the blanks
             given in the second after it is let go on
     days    the counts that come round after days: visibility tests while the backend's number of its
             submissions goes past 2^32, and frames late while the blanks'
             count does (built with PORT_VK_GIVEN_FROM and PORT_BLANKS_FROM
             just before; the word after it: the blanks before)
     stop    the vertical blanks the game is given while a call of the
             device takes long: its own marks around a wait, and
             a lock, a draw and a present on a host device whose waits or
             pipelines take a second and more (WATCH_SLOW)
     work    random work on render targets that share memory: clears, draws,
             levels, cube faces and depth buffers read as textures, locks
             that read and write, visibility tests and presents, a line
             "hash" for everything read. The lines of the backend's runs are
             the headless run's, with little device memory (fault 9:
             WATCH_MB) and with a card's kinds of memory; the watch finds no
             two commands without an order (faults 2 and 3) and no slow
             memory read (fault 4) */
#include "test_drawing.h"

enum
{
	WIDTH = 640, HEIGHT = 480
};

static D3DSurface *back, *depth;
static void *g_device;
static DWORD g_pixels[WIDTH * HEIGHT];
static D3DPIXELSHADERDEF g_def;

static int start(void)
{
	D3DPRESENT_PARAMETERS parameters = present_parameters(WIDTH, HEIGHT);
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters, (D3DDevice **)&g_device);
	if (!g_device)
	{
		printf("FAIL no device\n");
		return 0;
	}
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
	D3DDevice_GetDepthStencilSurface(&depth);
	D3DDevice_SetRenderTarget(back, depth);
	load_own_program(two_textures_program, 2);
	set_window_constants(WIDTH, HEIGHT, DEPTH_STEPS);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	return 1;
}

static void clear_all(DWORD color)
{
	set_viewport(0, 0, WIDTH, HEIGHT);
	D3DDevice_Clear(0, NULL, 0xf3, color, 1.0f, 0);
}

static void read_back(void)
{
	port_backend_read_back_buffer((unsigned char *)g_pixels, sizeof(g_pixels));
}

enum { K = 1024 };

/* the header of a surface or a texture in rows, 32 bits a pixel */
static void rows_header(void *header, DWORD format, DWORD data, DWORD w, DWORD h, DWORD common)
{
	D3DTexture *t = (D3DTexture *)header;
	memset(t, 0, sizeof(*t));
	t->Common = common;
	t->Data = data;
	t->Format = 0x10029 | format << 8;
	t->Size = (w * 4 / 64 - 1) << 24 | (h - 1) << 12 | (w - 1);
}

/* Returns the base-2 logarithm of a texture dimension, rounded down. */
static DWORD log2_of(DWORD n)
{
	DWORD k = 0;
	while (n >> (k + 1))
		k++;
	return k;
}

/* Builds a surface or texture header for pixels in swizzled order.
   Pass 4 for more for a cube map and 0 otherwise. */
static void swizzled_header(void *header, DWORD data, DWORD w, DWORD h, DWORD levels, DWORD more, DWORD common)
{
	D3DTexture *t = (D3DTexture *)header;
	memset(t, 0, sizeof(*t));
	t->Common = common;
	t->Data = data;
	t->Format = 0x29 | more | 6 << 8 | levels << 16 | log2_of(w) << 20 | log2_of(h) << 24;
}

/* ---- inside ---- */

static D3DSurface out;

static void fill(D3DSurface *s, DWORD size, DWORD color)
{
	D3DDevice_SetRenderTarget(s, NULL);
	set_viewport(0, 0, size, size);
	D3DDevice_Clear(0, NULL, 0xf0, color, 1.0f, 0);
}

/* a texture drawn across a small target; the pixel three quarters down */
static DWORD read_at(D3DTexture *t, DWORD mode, float u, float v, float w, DWORD mip)
{
	float const xs[4] = { 0, 64, 64, 0 }, ys[4] = { 0, 0, 64, 64 };
	D3DLOCKED_RECT r;
	DWORD got;
	fill(&out, 64, 0xff000000);
	D3DDevice_SetTexture(0, t);
	stage_states(1, 3);
	D3DDevice_SetTextureStageState(0, D3DTSS_MIPFILTER, mip);
	memset(&g_def, 0, sizeof(g_def));
	g_def.PSTextureModes = mode;
	g_def.PSCombinerCount = 0x11100;
	g_def.PSFinalCombinerInputsABCD = 8;
	g_def.PSFinalCombinerInputsEFG = 0x14 << 8;
	D3DDevice_SetPixelShaderProgram(&g_def);
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
	{
		float a = i == 1 || i == 2 ? 1.0f : 0.0f, b = i >= 2 ? 1.0f : 0.0f;
		if (mode == 3)
			D3DDevice_SetVertexData4f(2, u, v + a * 0.1f, w + b * 0.1f, 1.0f);
		else
			D3DDevice_SetVertexData4f(2, a * u, b * v, 0.0f, 1.0f);
		D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (xs[i] - 320.0f) / 320.0f, (240.0f - ys[i]) / 240.0f, 0.5f, 1.0f);
	}
	D3DDevice_End();
	D3DSurface_LockRect(&out, &r, NULL, 0);
	got = ((DWORD *)r.pBits)[48 * 64 + 32] & 0xffffff;
	D3DSurface_UnlockRect(&out);
	return got;
}

static void inside_part(void)
{
	static D3DSurface target;
	static D3DTexture t;
	BYTE *block = (BYTE *)port_video_alloc(256 * K, 4096);
	DWORD base = port_video_physical(block), face, level, half, again, locked;
	D3DLOCKED_RECT r;
	memset(block, 0, 256 * K);
	rows_header(&out, 0x12, base + 192 * K, 64, 64, 0x50001);
	/* a cube of 64 x 64 faces, its second face drawn */
	swizzled_header(&target, base + 16 * K, 64, 64, 1, 0, 0x50001);
	fill(&target, 64, 0xff112233);
	swizzled_header(&t, base, 64, 64, 1, 4, 0x40001);
	face = read_at(&t, 3, -1.0f, 0.0f, 0.0f, 0);
	/* a chain of 64 and 32, its second level drawn, read at 2 texels a pixel */
	memset(block, 0, 192 * K);
	swizzled_header(&target, base + 16 * K, 32, 32, 1, 0, 0x50001);
	fill(&target, 32, 0xff445566);
	swizzled_header(&t, base, 64, 64, 2, 0, 0x40001);
	level = read_at(&t, 1, 2.0f, 2.0f, 0.0f, 1);
	/* rows of 64 x 128, the lower half drawn; then drawn again, with
	   nothing written to the memory since the texture was read */
	rows_header(&target, 0x12, base + 16 * K, 64, 64, 0x50001);
	fill(&target, 64, 0xff778899);
	rows_header(&t, 0x12, base, 64, 128, 0x40001);
	half = read_at(&t, 1, 64.0f, 128.0f, 0.0f, 0);
	fill(&target, 64, 0xff99aabb);
	again = read_at(&t, 1, 64.0f, 128.0f, 0.0f, 0);
	fill(&target, 64, 0xffaabbcc);
	D3DTexture_LockRect(&t, 0, &r, NULL, 0x10);
	locked = ((DWORD *)r.pBits)[96 * 64 + 32] & 0xffffff;
	D3DTexture_UnlockRect(&t, 0);
	printf("note face %06lx level %06lx half %06lx again %06lx locked %06lx\n", face, level, half, again, locked);
	TEST_CHECK("inside", "a cube map's second face, just drawn, is read as drawn", face == 0x112233);
	TEST_CHECK("inside", "a texture's second level, just drawn, is read as drawn", level == 0x445566);
	TEST_CHECK("inside", "a texture's lower half, just drawn, is read as drawn", half == 0x778899);
	TEST_CHECK("inside", "and so is that half drawn again after it was read", again == 0x99aabb);
	TEST_CHECK("inside", "a lock of the texture gives the lower half as drawn", locked == 0xaabbcc);
}

/* ---- carry ---- */

/* two targets that share memory cleared whole in turn: each clear after the
   first parks the other's image, whose pixels overlap those parked before
   in the carry buffer, with no read of them between */
static void carry_part(void)
{
	static D3DSurface wide, small;
	BYTE *block = (BYTE *)port_video_alloc(64 * K, 4096);
	DWORD base = port_video_physical(block), first, inside, last;
	D3DLOCKED_RECT r;
	memset(block, 0, 64 * K);
	rows_header(&wide, 0x12, base, 64, 128, 0x50001);
	rows_header(&small, 0x12, base + 8 * K, 64, 64, 0x50001);
	for (int n = 0; n < 3; n++)
	{
		D3DDevice_SetRenderTarget(&wide, NULL);
		set_viewport(0, 0, 64, 128);
		D3DDevice_Clear(0, NULL, 0xf0, 0xff010203 * (n + 1), 1.0f, 0);
		fill(&small, 64, 0xff0a0b0c + n);
	}
	D3DSurface_LockRect(&wide, &r, NULL, 0);
	first = ((DWORD *)r.pBits)[0];
	inside = ((DWORD *)r.pBits)[(8 * K + 8 * K) / 4];
	last = ((DWORD *)r.pBits)[127 * 64];
	D3DSurface_UnlockRect(&wide);
	printf("note first %08lx inside %08lx last %08lx\n", first, inside, last);
	TEST_CHECK("carry", "what was cleared last is there, inside and around",
		first == (DWORD)(0xff010203u * 3) && inside == 0xff0a0b0e && last == (DWORD)(0xff010203u * 3));
}

/* ---- two ---- */

static void two_part(void)
{
	static D3DSurface deep[2], colour;
	static D3DTexture words[2];
	BYTE *block = (BYTE *)port_video_alloc(3 * 65536, 4096);
	DWORD base = port_video_physical(block);
	memset(block, 0, 3 * 65536);
	rows_header(&colour, 0x12, base + 2 * 65536, 128, 128, 0x50001);
	for (int i = 0; i < 2; i++)
	{
		rows_header(&deep[i], 0x2a, base + i * 65536, 128, 128, 0x50001);
		rows_header(&words[i], 0x12, base + i * 65536, 128, 128, 0x40001);
		D3DDevice_SetRenderTarget(&colour, &deep[i]);
		set_viewport(0, 0, 128, 128);
		/* a word's bytes: the stencil is the blue, the depth the rest */
		D3DDevice_Clear(0, NULL, 3, 0, i ? 0.25f : 0.75f, i ? 0x40 : 0xc0);
	}
	D3DDevice_SetRenderTarget(&colour, NULL);
	set_viewport(0, 0, 128, 128);
	D3DDevice_Clear(0, NULL, 0xf0, 0, 1.0f, 0);
	for (int s = 0; s < 2; s++)
	{
		D3DDevice_SetTexture(s, &words[s]);
		D3DDevice_SetTextureStageState(s, D3DTSS_ADDRESSU, 3);
		D3DDevice_SetTextureStageState(s, D3DTSS_ADDRESSV, 3);
		D3DDevice_SetTextureStageState(s, D3DTSS_MAGFILTER, 1);
		D3DDevice_SetTextureStageState(s, D3DTSS_MINFILTER, 1);
		D3DDevice_SetTextureStageState(s, D3DTSS_MIPFILTER, 0);
	}
	memset(&g_def, 0, sizeof(g_def));
	g_def.PSTextureModes = 1 | 1 << 5;
	g_def.PSCombinerCount = 0x11100;
	g_def.PSFinalCombinerInputsABCD = 4u << 24 | 8u << 16 | 9u << 8;   /* v0 picks: t0 where 1, t1 where 0 */
	g_def.PSFinalCombinerInputsEFG = 0x14 << 8;
	D3DDevice_SetPixelShaderProgram(&g_def);
	float const xs[4] = { 0, 128, 128, 0 }, ys[4] = { 0, 0, 128, 128 };
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
	{
		for (int s = 0; s < 2; s++)
			D3DDevice_SetVertexData4f(2 + s, xs[i], ys[i], 0.0f, 1.0f);
		D3DDevice_SetVertexDataColor(9, 0xffff0000);
		D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (xs[i] - 320.0f) / 320.0f, (240.0f - ys[i]) / 240.0f, 0.5f, 1.0f);
	}
	D3DDevice_End();
	DWORD first, second;
	D3DLOCKED_RECT r;
	D3DSurface_LockRect(&deep[0], &r, NULL, 0);
	first = ((DWORD *)r.pBits)[64 * 128 + 64];
	D3DSurface_UnlockRect(&deep[0]);
	D3DSurface_LockRect(&deep[1], &r, NULL, 0);
	second = ((DWORD *)r.pBits)[64 * 128 + 64];
	D3DSurface_UnlockRect(&deep[1]);
	D3DSurface_LockRect(&colour, &r, NULL, 0);
	DWORD got = ((DWORD *)r.pBits)[64 * 128 + 64], want = (first & 0xff0000) | (second & 0xffff);
	printf("note first %08lx second %08lx drawn %08lx\n", first, second, got);
	TEST_CHECK("two", "each stage reads its own depth buffer", (got & 0xffffff) == want);
}

/* ---- hours ---- */

static void hours_part(void)
{
	enum { OLD = 256, NEW = 40 };
	static D3DTexture *t[OLD + NEW];
	for (int i = 0; i < OLD + NEW; i++)
	{
		D3DLOCKED_RECT r;
		t[i] = D3DDevice_CreateTexture2(16, 16, 1, 1, 0, (D3DFORMAT)0x12, D3DRTYPE_TEXTURE);
		D3DTexture_LockRect(t[i], 0, &r, NULL, 0);
		for (int y = 0; y < 16; y++)
			for (int x = 0; x < 16; x++)
				((DWORD *)((BYTE *)r.pBits + y * r.Pitch))[x] = 0xff000000 | (i * 7919 + x + y * 3);
		D3DTexture_UnlockRect(t[i], 0);
	}
	clear_all(0xff000000);
	stage_states(1, 3);
	show_register(&g_def, 1, 8);
	int seen_x = 0, seen_y = 0;
	DWORD seen_want = 0;
	for (int n = 0; n < OLD + NEW * 20; n++)
	{
		int i = n < OLD ? n : OLD + (n - OLD) % NEW;
		D3DDevice_SetTexture(0, t[i]);
		float x = (float)((n % 40) * 16), y = (float)((n / 40 % 30) * 16);
		seen_x = (int)x;
		seen_y = (int)y;
		seen_want = 0xff000000 | (i * 7919);
		float const xs[4] = { x, x + 16, x + 16, x }, ys[4] = { y, y, y + 16, y + 16 };
		D3DDevice_Begin(D3DPT_QUADLIST);
		for (int k = 0; k < 4; k++)
		{
			D3DDevice_SetVertexData4f(2, k == 1 || k == 2 ? 16.0f : 0.0f, k >= 2 ? 16.0f : 0.0f, 0.0f, 1.0f);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (xs[k] - 320.0f) / 320.0f, (240.0f - ys[k]) / 240.0f, 0.5f, 1.0f);
		}
		D3DDevice_End();
		if (n % 40 == 39 && n + 1 < OLD + NEW * 20)
			D3DDevice_Swap(0);
	}
	/* the last of them is on the screen as it was written */
	read_back();
	printf("note the last texture's corner %08lx\n", g_pixels[seen_y * WIDTH + seen_x]);
	TEST_CHECK("hours", "the last draws' texture is on the screen", g_pixels[seen_y * WIDTH + seen_x] == seen_want);
}

/* ---- room ---- */

/* 300 textures of one colour each, all of them read again in each of three
   frames, a square a texture */
static void room_part(void)
{
	enum { TEXTURES = 300, FRAMES = 3 };
	static D3DTexture *t[TEXTURES];
	unsigned long long before[4], after[4];
	long wrong = 0;
	for (int i = 0; i < TEXTURES; i++)
	{
		D3DLOCKED_RECT r;
		t[i] = D3DDevice_CreateTexture2(16, 16, 1, 1, 0, (D3DFORMAT)0x12, D3DRTYPE_TEXTURE);
		D3DTexture_LockRect(t[i], 0, &r, NULL, 0);
		for (int y = 0; y < 16; y++)
			for (int x = 0; x < 16; x++)
				((DWORD *)((BYTE *)r.pBits + y * r.Pitch))[x] = 0xff000000 | (i * 7919);
		D3DTexture_UnlockRect(t[i], 0);
	}
	stage_states(1, 3);
	show_register(&g_def, 1, 8);
	port_vulkan_texture_room_counts(before);
	for (int frame = 0; frame < FRAMES; frame++)
	{
		clear_all(0xff000000);
		for (int i = 0; i < TEXTURES; i++)
		{
			float const x = (float)(i % 40 * 16), y = (float)(i / 40 * 16);
			float const xs[4] = { x, x + 16, x + 16, x }, ys[4] = { y, y, y + 16, y + 16 };
			D3DDevice_SetTexture(0, t[i]);
			D3DDevice_Begin(D3DPT_QUADLIST);
			for (int k = 0; k < 4; k++)
			{
				D3DDevice_SetVertexData4f(2, k == 1 || k == 2 ? 16.0f : 0.0f, k >= 2 ? 16.0f : 0.0f, 0.0f, 1.0f);
				D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (xs[k] - 320.0f) / 320.0f, (240.0f - ys[k]) / 240.0f, 0.5f, 1.0f);
			}
			D3DDevice_End();
		}
		if (frame + 1 < FRAMES)
			D3DDevice_Swap(0);
	}
	read_back();
	for (int i = 0; i < TEXTURES; i++)
		for (int k = 0; k < 256; k++)
			wrong += g_pixels[(i / 40 * 16 + k / 16) * WIDTH + i % 40 * 16 + k % 16] != (0xff000000 | (DWORD)(i * 7919));
	port_vulkan_texture_room_counts(after);
	unsigned long const let_go = (unsigned long)(after[3] - before[3]), rooms = (unsigned long)after[0];
	printf("note room for %lu textures, %lu kept at most, %lu let go, %ld pixels wrong\n", rooms, (unsigned long)after[1],
		let_go, wrong);
	TEST_CHECK("room", "every texture is on the screen", wrong == 0);
	TEST_CHECK("room", "with room for them all none is let go; with less, each is made again in every frame",
		port_backend_name()[0] != 'v' || (rooms > TEXTURES ? let_go == 0 : let_go >= (FRAMES - 1) * TEXTURES));
}

/* ---- fresh ---- */

/* each frame has a texture that none before had, with no wait asked for
   between frames: the backend must wait for the processor's driver to finish
   drawing before it makes the next texture's view */
static void fresh_part(void)
{
	enum { FRAMES = 8 };
	D3DTexture *t[FRAMES];
	long wrong = 0;
	stage_states(1, 3);
	show_register(&g_def, 1, 8);
	for (int frame = 0; frame < FRAMES; frame++)
	{
		static float const xs[4] = { 0, 1, 1, 0 }, ys[4] = { 0, 0, 1, 1 };
		D3DLOCKED_RECT r;
		if (frame)
			D3DDevice_Swap(0);
		t[frame] = D3DDevice_CreateTexture2(16, 16, 1, 1, 0, (D3DFORMAT)0x12, D3DRTYPE_TEXTURE);
		D3DTexture_LockRect(t[frame], 0, &r, NULL, 0);
		for (int y = 0; y < 16; y++)
			for (int x = 0; x < 16; x++)
				((DWORD *)((BYTE *)r.pBits + y * r.Pitch))[x] = 0xff102030 + frame;
		D3DTexture_UnlockRect(t[frame], 0);
		clear_all(0xff000000);
		D3DDevice_SetTexture(0, t[frame]);
		D3DDevice_Begin(D3DPT_QUADLIST);
		for (int k = 0; k < 4; k++)
		{
			D3DDevice_SetVertexData4f(2, xs[k] * 16, ys[k] * 16, 0.0f, 1.0f);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (xs[k] * 64 - 320.0f) / 320.0f, (240.0f - ys[k] * 64) / 240.0f, 0.5f, 1.0f);
		}
		D3DDevice_End();
	}
	read_back();
	for (int y = 0; y < 64; y++)
		for (int x = 0; x < 64; x++)
			wrong += g_pixels[y * WIDTH + x] != 0xff102030 + FRAMES - 1;
	printf("note fresh: %ld pixels wrong\n", wrong);
	TEST_CHECK("fresh", "the last frame's texture is on the screen", wrong == 0);
}

/* ---- kill ---- */

/* a quad across a texture whose left half has an alpha of 0, but for its
   upper rows, which have the least there is above it */
static void half_clear(float z)
{
	float const xs[4] = { 100, 164, 164, 100 }, ys[4] = { 100, 100, 164, 164 };
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
	{
		D3DDevice_SetVertexData4f(2, xs[i] - 100, ys[i] - 100, 0.0f, 1.0f);
		D3DDevice_SetVertexData4f(3, ys[i] - 100, xs[i] - 100, 0.0f, 1.0f);   /* (a second stage: the upper half) */
		D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (xs[i] - 320.0f) / 320.0f, (240.0f - ys[i]) / 240.0f, z, 1.0f);
	}
	D3DDevice_End();
}

static void kill_part(void)
{
	D3DTexture *t = D3DDevice_CreateTexture2(64, 64, 1, 1, 0, (D3DFORMAT)0x12, D3DRTYPE_TEXTURE);
	D3DLOCKED_RECT r;
	DWORD seen[2][2], behind[2][2], both[3], least = 0;
	D3DTexture_LockRect(t, 0, &r, NULL, 0);
	for (int y = 0; y < 64; y++)
		for (int x = 0; x < 64; x++)
			((DWORD *)((BYTE *)r.pBits + y * r.Pitch))[x] = x >= 32 ? 0xff00ff00u : y < 8 ? 0x01ff0000u : 0x00ff0000u;
	D3DTexture_UnlockRect(t, 0);
	D3DDevice_SetTexture(0, t);
	show_register(&g_def, 1, 8);
	for (int on = 0; on < 2; on++)
	{
		clear_all(0xff102030);
		stage_states(D3DTEXF_POINT, 3);
		D3DDevice_SetTextureStageState(0, D3DTSS_ALPHAKILL, on ? 4 : 0);
		half_clear(0.5f);
		read_back();
		seen[on][0] = g_pixels[130 * WIDTH + 110];
		seen[on][1] = g_pixels[130 * WIDTH + 150];
		least = g_pixels[104 * WIDTH + 110];
		/* the depth alone, as the light passes draw their casters; then a
		   draw behind it, which shows where no depth was written */
		clear_all(0xff102030);
		D3DDevice_SetRenderState(D3DRS_ZENABLE, 1);
		D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
		D3DDevice_SetRenderState(D3DRS_ZFUNC, 0x201);
		D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0);
		half_clear(0.25f);
		D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
		D3DDevice_SetTextureStageState(0, D3DTSS_ALPHAKILL, 0);
		half_clear(0.5f);
		D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
		read_back();
		behind[on][0] = g_pixels[130 * WIDTH + 110];
		behind[on][1] = g_pixels[130 * WIDTH + 150];
	}
	/* the depth alone again, with the kill on two stages: it is written
	   where neither texel has an alpha of 0 */
	clear_all(0xff102030);
	D3DDevice_SetTexture(1, t);
	for (int s = 0; s < 2; s++)
	{
		D3DDevice_SetTextureStageState(s, D3DTSS_ADDRESSU, 3);
		D3DDevice_SetTextureStageState(s, D3DTSS_ADDRESSV, 3);
		D3DDevice_SetTextureStageState(s, D3DTSS_MAGFILTER, D3DTEXF_POINT);
		D3DDevice_SetTextureStageState(s, D3DTSS_MINFILTER, D3DTEXF_POINT);
		D3DDevice_SetTextureStageState(s, D3DTSS_MIPFILTER, 0);
		D3DDevice_SetTextureStageState(s, D3DTSS_ALPHAKILL, 4);
	}
	show_register(&g_def, 1 | 1 << 5, 8);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0);
	half_clear(0.25f);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
	D3DDevice_SetTextureStageState(0, D3DTSS_ALPHAKILL, 0);
	D3DDevice_SetTextureStageState(1, D3DTSS_ALPHAKILL, 0);
	D3DDevice_SetTexture(1, NULL);
	show_register(&g_def, 1, 8);
	half_clear(0.5f);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	read_back();
	both[0] = g_pixels[150 * WIDTH + 110];
	both[1] = g_pixels[110 * WIDTH + 150];
	both[2] = g_pixels[150 * WIDTH + 150];
	printf("note two stages, behind each half %08lx and %08lx, behind both %08lx\n", both[0], both[1], both[2]);
	printf("note texel alpha 0: off %08lx, on %08lx, behind it %08lx and %08lx; alpha 1: off %08lx, on %08lx, behind it %08lx and %08lx\n",
		seen[0][0], seen[1][0], behind[0][0], behind[1][0], seen[0][1], seen[1][1], behind[0][1], behind[1][1]);
	TEST_CHECK("kill", "off, both halves are drawn", seen[0][0] == 0x00ff0000 && seen[0][1] == 0xff00ff00);
	TEST_CHECK("kill", "off, both halves write their depth", behind[0][0] == 0xff102030 && behind[0][1] == 0xff102030);
	TEST_CHECK("kill", "on, a texel of alpha 1 is drawn, with its depth", seen[1][1] == 0xff00ff00 && behind[1][1] == 0xff102030);
	TEST_CHECK("kill", "on, a texel of alpha 0 leaves the pixel", seen[1][0] == 0xff102030);
	TEST_CHECK("kill", "on, a texel of the least alpha above 0 is drawn", least == 0x01ff0000);
	TEST_CHECK("kill", "on, a texel of alpha 0 leaves the depth", behind[1][0] == 0x00ff0000);
	TEST_CHECK("kill", "on two stages, either texel's leaves the depth",
		both[0] == 0x00ff0000 && both[1] == 0xff00ff00 && both[2] == 0xff102030);
}

/* ---- full ---- */

/* the device's memory filled with textures (test.py gives it room for some of
   them) and new render targets in turn: the textures no draw needs now make way,
   and the backend goes on. A pixel of each strip is read at the end */
static void full_part(void)
{
	enum { TEXTURES = 32, SIDE = 256, TARGETS = 4 };   /* (the textures and targets take 9 MB of video memory) */
	static D3DTexture *t[TEXTURES];
	static D3DSurface targets[TARGETS];
	BYTE *block = (BYTE *)port_video_alloc(TARGETS * SIDE * SIDE * 4, 4096);
	DWORD base = port_video_physical(block);
	long wrong = 0;
	D3DLOCKED_RECT r;
	for (int i = 0; i < TEXTURES; i++)
	{
		t[i] = D3DDevice_CreateTexture2(SIDE, SIDE, 1, 1, 0, (D3DFORMAT)0x12, D3DRTYPE_TEXTURE);
		D3DTexture_LockRect(t[i], 0, &r, NULL, 0);
		for (int k = 0; k < SIDE * SIDE; k++)
			((DWORD *)r.pBits)[k] = 0xff000000 | (i * 0x050301);
		D3DTexture_UnlockRect(t[i], 0);
	}
	stage_states(1, 3);
	show_register(&g_def, 1, 8);
	for (int n = 0; n < TARGETS; n++)
	{
		rows_header(&targets[n], 0x12, base + n * SIDE * SIDE * 4, SIDE, SIDE, 0x50001);
		D3DDevice_SetRenderTarget(&targets[n], NULL);
		set_viewport(0, 0, SIDE, SIDE);
		D3DDevice_Clear(0, NULL, 0xf0, 0xff000000, 1.0f, 0);
		/* eight textures, a strip each, the next target's the next eight */
		for (int i = 0; i < 8; i++)
		{
			float const x = (float)(i * 32), xs[4] = { x, x + 32, x + 32, x }, ys[4] = { 0, 0, SIDE, SIDE };
			D3DDevice_SetTexture(0, t[n * 8 + i]);
			D3DDevice_Begin(D3DPT_QUADLIST);
			for (int k = 0; k < 4; k++)
			{
				D3DDevice_SetVertexData4f(2, xs[k], ys[k], 0.0f, 1.0f);
				D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (xs[k] - 320.0f) / 320.0f, (240.0f - ys[k]) / 240.0f, 0.5f, 1.0f);
			}
			D3DDevice_End();
		}
	}
	for (int n = 0; n < TARGETS; n++)
	{
		D3DSurface_LockRect(&targets[n], &r, NULL, 0);
		for (int i = 0; i < 8; i++)
			wrong += ((DWORD *)r.pBits)[100 * SIDE + i * 32 + 16] != (0xff000000 | ((n * 8 + i) * 0x050301));
		D3DSurface_UnlockRect(&targets[n]);
	}
	printf("note %ld of %d strips wrong\n", wrong, TARGETS * 8);
	TEST_CHECK("full", "every target holds its textures' strips", wrong == 0);
}

/* ---- lost ---- */

/* The program ends on a thread that is not the game's (as the window's close
   ends it) while a lost card is asked for: MS milliseconds after the loss.
   The game's thread goes on drawing for a second after the backend's own end,
   and nothing may be asked of the driver any more (the stand-in's report) */
extern "C" int __cdecl pthread_create(unsigned long *thread, void const *attributes, void *(__cdecl *start)(void *), void *argument);
extern "C" int __cdecl atexit(void (__cdecl *last)(void));
extern "C" void *__cdecl dlopen(char const *name, int flags);
extern "C" void *__cdecl dlsym(void *library, char const *name);
static int ends_in;
static void __cdecl ends_last(void)
{
	/* (registered before the device is made: it runs after the port's end) */
	void *const library = dlopen("libvulkan.so.1", 2 | 4);         /* now, and only when it is there */
	void (__cdecl *const ended)(void) = library ? (void (__cdecl *)(void))dlsym(library, "watch_ended") : NULL;
	if (ended)
		ended();
	usleep(1000000);
}
static void *__cdecl ends(void *)
{
	usleep(ends_in * 1000);
	printf("done 0\n");
	fflush(NULL);
	port_vulkan_end();
	exit(0);
	return NULL;
}
static void ends_part(int ms)
{
	unsigned long counts[3], thread;
	int told = 0;
	ends_in = ms;
	for (int n = 0; n < 4000; n++)
	{
		clear_all(0xff000000 | (n * 0x010101));
		D3DDevice_Swap(0);
		port_vulkan_loss_counts(counts);
		if (counts[0] && !told)
		{
			TEST_CHECK("watch", "a second thread ends the program", pthread_create(&thread, NULL, ends, NULL) == 0);
			told = 1;
		}
		usleep(5000);
	}
	TEST_CHECK("watch", "the program ended", 0);
}

/* a card that opens when it is asked for, and that the backend cannot use:
   each try stands in the picture's way, so they become rare. MS
   milliseconds of frames, MOST tries in them at the most (a busy computer
   comes to fewer, and gets three times as long for the fifth) */
static void unusable_part(int ms, int most)
{
	enum { TRIES = 5 };
	unsigned long counts[3], in_time = 0;
	DWORD const from = GetTickCount();
	for (int n = 0, past; ; n++)
	{
		clear_all(0xff000000 | (n * 0x010101));
		D3DDevice_Swap(0);
		usleep(5000);
		past = (int)(GetTickCount() - from);
		port_vulkan_loss_counts(counts);
		if (past < ms)
			in_time = counts[2];
		else if (counts[2] >= TRIES || past >= 3 * ms)
			break;
	}
	printf("note %lu lost, %lu opened again, %lu tries failed, %lu of them in time\n", counts[0], counts[1], counts[2], in_time);
	TEST_CHECK("watch", "a card that cannot be used is asked for again", counts[0] == 1 && counts[1] == 0 && counts[2] >= TRIES);
	TEST_CHECK("watch", "but ever more seldom", (int)in_time <= most);
}

static void lost_part(void)
{
	for (int n = 0; n < 12; n++)
	{
		clear_all(0xff000000 | (n * 0x101010));
		if (n % 3 == 2)
			read_back();
		D3DDevice_Swap(0);
	}
}

/* a visibility test begun, as visibility_slots_draw does it (method 0x17c8, 0x17cc) */
static void begin_count(void)
{
	DWORD **device = (DWORD **)g_device;
	DWORD volatile *push = device[0];
	if (push >= device[1])
		push = D3D::MakeRequestedSpace(D3D::CDevice::m_PushSegmentSize >> 1, D3D::CDevice::m_PushSegmentSize);
	push[0] = 0x817c8;
	push[1] = 1;
	push[2] = 1;
	device[0] = (DWORD *)(push + 3);
}

/* ---- again ---- */

/* a rectangle at (x, y), 40 x 40, a texture's texels across it (u, v: how
   many) or, with none, the vertex colour; at a depth */
static void again_draw(D3DTexture *t, float u, float v, DWORD color, float x, float y, float z)
{
	float const xs[4] = { x, x + 40, x + 40, x }, ys[4] = { y, y, y + 40, y + 40 };
	D3DDevice_SetTexture(0, t);
	if (t)
		stage_states(1, 3);
	show_register(&g_def, t ? 1 : 0, t ? 8 : 4);
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
	{
		if (t)
			D3DDevice_SetVertexData4f(2, i == 1 || i == 2 ? u : 0.0f, i >= 2 ? v : 0.0f, 0.0f, 1.0f);
		D3DDevice_SetVertexDataColor(9, color);
		D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (xs[i] - 320.0f) / 320.0f, (240.0f - ys[i]) / 240.0f, z, 1.0f);
	}
	D3DDevice_End();
}

static DWORD again_pixel(int x, int y)
{
	return g_pixels[y * WIDTH + x] & 0xffffff;
}

/* what the scene draws on and reads: a texture written once, before the first frame; a target of its own, drawn anew in
   each; and one drawn once, by a card that took a lost one's place, and only read since */
static D3DTexture again_still, again_small_read, again_once_read;
static D3DSurface again_small, again_once;

static void again_begin(void)
{
	BYTE *block = (BYTE *)port_video_alloc(64 * K, 4096);
	DWORD const base = port_video_physical(block);
	for (int i = 0; i < 64 * 64; i++)
		((DWORD *)block)[i] = 0xff000000 | (i < 64 * 32 ? 0x3366cc : 0xcc6633);
	rows_header(&again_still, 0x12, base, 64, 64, 0x40001);
	rows_header(&again_small, 0x12, base + 32 * K, 64, 64, 0x50001);
	rows_header(&again_small_read, 0x12, base + 32 * K, 64, 64, 0x40001);
	rows_header(&again_once, 0x12, base + 48 * K, 64, 64, 0x50001);
	rows_header(&again_once_read, 0x12, base + 48 * K, 64, 64, 0x40001);
}

static DWORD again_ground(int n) { return 0xff000000 | (n * 0x030201); }
static DWORD again_mark(int n) { return 0xff000000 | (0x10 + n * 0x040302); }

/* Draws frame n. When *once is 0, the target waits for a replacement card.
   The first frame on that card fills the target and sets *once to 1. Later frames read it.
   After another loss the caller sets *once to -1 and the scene skips that target. */
static void again_scene(int n, int *once)
{
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	fill(&again_small, 64, again_mark(n));
	if (!*once && port_vulkan_on_other_card())
	{
		fill(&again_once, 64, 0xff5577aa);
		*once = 1;
	}
	D3DDevice_SetRenderTarget(back, depth);
	clear_all(again_ground(n));
	again_draw(&again_still, 64, 64, 0, 20, 20, 0.5f);
	again_draw(&again_small_read, 64, 64, 0, 80, 20, 0.5f);
	if (*once > 0)
		again_draw(&again_once_read, 64, 64, 0, 240, 20, 0.5f);
	/* the depth buffer: a near rectangle, then a farther one over it, whose pixels are counted */
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, 0x203);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
	again_draw(NULL, 0, 0, 0xff00ff00, 140, 20, 0.25f);
	begin_count();
	again_draw(NULL, 0, 0, 0xffff0000, 160, 20, 0.75f);
	D3DDevice_EndVisibilityTest(n % 3);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
}

/* whether the picture read back is frame N's */
static bool again_right(int n, int once)
{
	return again_pixel(40, 30) == 0x3366cc && again_pixel(40, 50) == 0xcc6633 &&
		again_pixel(100, 40) == (again_mark(n) & 0xffffff) && again_pixel(150, 40) == 0x00ff00 &&
		again_pixel(170, 40) == 0x00ff00 && again_pixel(190, 40) == 0xff0000 &&
		again_pixel(300, 300) == (again_ground(n) & 0xffffff) && (once <= 0 || again_pixel(260, 40) == 0x5577aa);
}

/* the test read two frames after it, as the game reads its own: 1 where the count is wrong. unknown: the first frames a
   device was lost in, a bit each, whose tests may have no count known */
static int again_count_wrong(int n, int unknown)
{
	UINT pixels = 0;
	while (D3DDevice_GetVisibilityTestResult(n % 3, &pixels, NULL) != 0)
		;
	if (pixels || n >= 30 || !(unknown & 1 << n))
		return pixels != 20 * 40;
	printf("note frame %d: no count was known yet\n", n);
	return 0;
}

/* Tests drawing and visibility counts through device loss and recovery, skipping picture checks on frames with a loss.
   Checks the expected losses (LOSSES), reopenings (OPENED) and final backend state (ON) when starting with Vulkan.
   Waits REST milliseconds per frame while the device is marked lost or another card is in use. */
static void again_part(int losses, int opened, int on, int rest)
{
	enum { FRAMES = 40, MOST = 1200 };
	unsigned long counts[3], last = 0;
	int frames = FRAMES, wrong = 0, wrong_counts = 0, looked = 0, skipped = 0, software = 0, late = 0, unknown = 0, once = 0;
	int const from_software = !port_vulkan_on();
	again_begin();
	for (int n = 0; n < frames; n++)
	{
		again_scene(n, &once);
		if (n >= 2)
			wrong_counts += again_count_wrong(n - 2, unknown);
		/* (in some frames the picture is read, in others only presented) */
		if (n % 4 != 3)
			read_back();
		D3DDevice_Swap(0);
		port_vulkan_loss_counts(counts);
		if (rest && !from_software && (int)counts[1] < opened && frames < MOST)
			frames = n + 14;
		if (rest && (port_vulkan_lost() || port_vulkan_on_other_card()))
			Sleep(rest);
		if (counts[0] != last)
		{
			last = counts[0];
			skipped++;
			once = once ? -1 : 0;
			if (n < 3)
				unknown |= 1 << n;
			continue;
		}
		if (n % 4 == 3)
			continue;
		looked++;
		software += !port_vulkan_on();
		if (!again_right(n, once) && !wrong++)
			printf("note frame %d: %06lx %06lx %06lx %06lx %06lx %06lx %06lx %06lx\n", n, again_pixel(40, 30), again_pixel(40, 50),
				again_pixel(100, 40), again_pixel(150, 40), again_pixel(170, 40), again_pixel(190, 40), again_pixel(300, 300),
				again_pixel(260, 40));
		/* the test ends once the device is there again: a few frames more */
		if (opened && (int)counts[1] >= opened && ++late > 12 && n < frames - 1 && losses == (int)counts[0])
			n = frames - 2;
	}
	port_vulkan_loss_counts(counts);
	printf("note again: %d frames read, %d of them by the software path, %d with a loss; %lu lost, %lu opened again, %lu "
		"tries failed; %d counts wrong\n", looked, software, skipped, counts[0], counts[1], counts[2], wrong_counts);
	TEST_CHECK("again", "every frame but those a device was lost in is right", looked > 10 && wrong == 0);
	TEST_CHECK("again", "a visibility test whose device was lost has the count known last", wrong_counts == 0);
	TEST_CHECK("again", "the devices lost, those opened again, and the backend at the end", from_software ||
		((int)counts[0] == losses && (int)counts[1] == opened && port_vulkan_on() == on));
	TEST_CHECK("again", "each frame a device was lost in is kept from the window and the frame file, and no other",
		port_frames_kept_back() == counts[0]);
}

/* ---- stop ---- */

/* the game's count of blanks (render_device_count_vblanks, main_vblank_callback's) */
static volatile long blanks_given;
static void __cdecl count_blank(D3DVBLANKDATA *)
{
	blanks_given++;
}

/* a rectangle of its own color, by a program no draw before it had where OTHER
   is not 0 (a pipeline to make) */
static void stop_draw(DWORD color, DWORD other)
{
	static float const xs[4] = { 10, 60, 60, 10 }, ys[4] = { 10, 10, 60, 60 };
	show_register(&g_def, 0, 4);
	g_def.PSFinalCombinerInputsEFG = 0x1400 + other;
	D3DDevice_SetPixelShaderProgram(&g_def);
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int k = 0; k < 4; k++)
	{
		D3DDevice_SetVertexDataColor(9, color);
		D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (xs[k] - 320.0f) / 320.0f, (240.0f - ys[k]) / 240.0f, 0.5f, 1.0f);
	}
	D3DDevice_End();
}

static void stop_lock(void)
{
	D3DLOCKED_RECT r;
	D3DSurface_LockRect(back, &r, NULL, 0);
	D3DSurface_UnlockRect(back);
}

/* Checks that long stops inside device calls give the game at most 15 vertical blanks
   per frame, a quarter of a second. "marks" puts the stop markers around a sleep.
   "lock" delays a buffer lock, "fence" a wait during presentation, and "make" the
   creation of a pipeline. On a busy machine the thread that delivers blanks can run
   late. The checks allow a few blanks to arrive on either side of a stop boundary. */
static void stop_part(char const *what)
{
	enum { MOST = 15, SPARE = 8 };
	bool const marks = !strcmp(what, "marks"), lock = !strcmp(what, "lock"), fence = !strcmp(what, "fence");
	struct port_stop_counts before, after;
	long from, stopped, again, outside, next;
	DWORD began, took;
	D3DDevice_SetVerticalBlankCallback(count_blank);
	clear_all(0xff000000);
	stop_draw(0xff102030, 0);
	D3DDevice_Swap(0);
	D3DDevice_Swap(0);
	port_stop_counts_get(&before);
	began = GetTickCount();
	from = blanks_given;
	for (int i = 0; i < (fence ? 3 : 1); i++)
	{
		if (fence && i)
			D3DDevice_Swap(0);
		stop_draw(0xff405060 + i, what[0] == 'm' && !marks);
		if (lock)
			stop_lock();
		if (marks)
		{
			port_stop_begin();
			Sleep(1200);
			port_stop_end();
		}
	}
	took = GetTickCount() - began;
	stopped = blanks_given - from;
	port_stop_counts_get(&after);
	printf("note %s: %ld blanks given of a stop of %lu ms, %lu held back in %lu frames\n", what, stopped, took,
		after.held - before.held, after.stops - before.stops);
	TEST_CHECK("stop", "a stop of a second and more inside the device's calls gives the game a quarter of a second of "
		"blanks a frame, the others held back", took >= 1000 && stopped >= MOST - SPARE
		&& stopped <= (fence ? 3 : 1) * MOST + SPARE && after.held - before.held >= took * 60 / 1000 - (fence ? 3 : 1) * MOST - SPARE);
	if (!marks)
		return;
	/* a second stop in the same frame: no more */
	from = blanks_given;
	port_stop_begin();
	Sleep(500);
	port_stop_end();
	again = blanks_given - from;
	/* outside a stop every blank, however long the frame: 60 for each second that the sleep took on this PC */
	from = blanks_given;
	began = GetTickCount();
	Sleep(1000);
	outside = blanks_given - from;
	took = GetTickCount() - began;
	/* after a present the next frame has its own */
	D3DDevice_Swap(0);
	from = blanks_given;
	port_stop_begin();
	Sleep(150);
	port_stop_begin();
	port_stop_end();
	Sleep(850);
	port_stop_end();
	next = blanks_given - from;
	printf("note marks: %ld given in the frame's second stop, %ld in %lu ms outside one, %ld in the next frame's\n", again,
		outside, took, next);
	TEST_CHECK("stop", "a frame's second stop gives none, a second outside a stop gives them all, and the next frame has "
		"its own quarter of a second", again <= SPARE && outside >= long(took * 60 / 1000) - SPARE
		&& outside <= long(took * 60 / 1000) + SPARE && next >= MOST - SPARE
		&& next <= MOST + SPARE);
}

/* ---- slept ---- */

/* the program stopped from outside for some seconds and let go on: the steady
   clock has gone on, as it does over a PC's sleep on Windows. The words of
   test.py's stop come between the two lines */
static void slept_part(void)
{
	struct port_stop_counts before, after;
	long from, second, burst;
	DWORD began, took;
	D3DDevice_SetVerticalBlankCallback(count_blank);
	D3DDevice_Swap(0);
	Sleep(300);
	port_stop_counts_get(&before);
	printf("ready\n");
	fflush(NULL);
	/* the stop comes within this time; the blanks are read every few
	   milliseconds, so what came at once after it shows */
	burst = 0;
	from = blanks_given;
	do
	{
		long const seen = blanks_given;
		Sleep(5);
		if (blanks_given - seen > burst)
			burst = blanks_given - seen;
		port_stop_counts_get(&after);
	}
	while (after.sleeps == before.sleeps && blanks_given - from < 1200);
	from = blanks_given;
	began = GetTickCount();
	Sleep(1000);
	second = blanks_given - from;
	took = GetTickCount() - began;
	port_stop_counts_get(&after);
	printf("note slept: at most %ld blanks at once, %ld in the %lu ms after the stop, %lu stops seen\n", burst, second,
		took, after.sleeps - before.sleeps);
	TEST_CHECK("slept", "a program stopped for seconds gets none of the blanks missed, and then one after another",
		after.sleeps == before.sleeps + 1 && burst <= 15 && second >= long(took * 60 / 1000) - 10 &&
		second <= long(took * 60 / 1000) + 10);
}

/* ---- days ---- */

extern "C" unsigned int __cdecl alarm(unsigned int seconds);
static volatile long blanks_so_far;
static void __cdecl days_blank(D3DVBLANKDATA *data) { blanks_so_far = (long)*(DWORD *)data; }

/* Checks frame timing when the vertical blank counter wraps and visibility results
   when the submission counter wraps. BEFORE is the number of blanks until the first wrap. */
static void days_part(long before)
{
	enum { FRAMES = 160, LAYERS = 24, TESTS = 4 };
	/* (the fault was a present that waited for 828 days) */
	alarm(90);
	D3DDevice_SetVerticalBlankCallback(days_blank);
	/* the pace of the game's frames: a blank each, a late one shown at once */
	D3DPRESENT_PARAMETERS parameters = present_parameters(WIDTH, HEIGHT);
	parameters.FullScreen_PresentationInterval = 1 | D3DPRESENT_INTERVAL_IMMEDIATE;
	D3DDevice_Reset(&parameters);
	for (int i = 0; i < 10; i++)
	{
		clear_all(0xff102030);
		D3DDevice_Swap(0);
	}
	Sleep(20);
	long const begun = blanks_so_far;
	/* one frame that takes until the count has come round */
	while (blanks_so_far < before + 30)
		Sleep(20);
	DWORD const from = GetTickCount();
	for (int i = 0; i < 10; i++)
	{
		clear_all(0xff102030);
		D3DDevice_Swap(0);
	}
	DWORD const took = GetTickCount() - from;
	printf("note blanks: %ld of %ld before the late frame, ten frames after it in %lu ms\n", begun, before, took);
	TEST_CHECK("days", "a frame late while the count of the blanks comes round is shown at once, the next ones at their pace",
		begun < before && took < 3000);
	parameters.FullScreen_PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
	D3DDevice_Reset(&parameters);
	/* a test a frame, its count asked for in the frame after it */
	int wrong = 0;
	DWORD first_wrong = 0, at = 0;
	for (int i = 0; i < FRAMES; i++)
	{
		clear_all(0xff000000);
		begin_count();
		/* (the frames' tests differ, so an older count shows) */
		float const right = (float)(64 * (1 + i % 7));
		float const xs[4] = { 0, right, right, 0 }, ys[4] = { 0, 0, 480, 480 };
		for (int layer = 0; layer < LAYERS; layer++)
		{
			D3DDevice_Begin(D3DPT_QUADLIST);
			for (int k = 0; k < 4; k++)
			{
				D3DDevice_SetVertexDataColor(9, 0xff000000 + layer);
				D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (xs[k] - 320.0f) / 320.0f, (240.0f - ys[k]) / 240.0f, 0.5f, 1.0f);
			}
			D3DDevice_End();
		}
		D3DDevice_EndVisibilityTest(i % TESTS);
		D3DDevice_Swap(0);
		UINT pixels = 0;
		ULONGLONG timestamp;
		if (D3DDevice_GetVisibilityTestResult(i % TESTS, &pixels, &timestamp) != S_OK
			|| pixels != (UINT)(64 * (1 + i % 7) * 480 * LAYERS))
		{
			if (!wrong++)
			{
				first_wrong = pixels;
				at = i;
			}
		}
	}
	printf("note tests: %d of %d counts wrong, the first in frame %lu (%lu)\n", wrong, FRAMES, at, first_wrong);
	TEST_CHECK("days", "every visibility test's count is its own while the submissions' number comes round", wrong == 0);
}

/* ---- work ---- */

struct place { DWORD at, w, h, kind; char const *name; };     /* kind: 0 rows, 1 swizzled, 2 depth 0x2a, 3 depth 0x2e */
static place const targets[] = {
	{ 0, 128, 96, 0, "rows0" }, { 48 * K, 128, 96, 0, "rows1" }, { 16 * K, 64, 64, 0, "inside0" }, { 64 * K, 256, 64, 0, "over1" },
	{ 128 * K, 64, 64, 1, "level0" }, { 144 * K, 32, 32, 1, "level1" }, { 160 * K, 64, 64, 1, "face0" }, { 176 * K, 64, 64, 1, "face1" },
	{ 224 * K, 64, 64, 1, "face4" }, { 448 * K, 128, 96, 0, "overdepth1" },
	{ 320 * K, 256, 128, 2, "depth0" }, { 448 * K, 128, 96, 3, "depth1" }, { 496 * K, 128, 96, 3, "depth2" } };
enum { COLOURS = 10, DEPTHS = 3, SHARED = 560 * K };
static D3DSurface surfaces[COLOURS + DEPTHS];
static D3DTexture words[COLOURS + DEPTHS], shadows[DEPTHS], tall, part, chain, cube;

static DWORD bytes_of(int i) { return targets[i].w * targets[i].h * 4; }
static bool meet(DWORD a, DWORD an, DWORD b, DWORD bn) { return a < b + bn && b < a + an; }

struct read_kind { D3DTexture *texture; DWORD at, bytes, mode; float u, v; int shadow; };
static read_kind reads[COLOURS + DEPTHS + DEPTHS + 8];
static int read_count;
static void add_read(D3DTexture *t, DWORD at, DWORD bytes, DWORD mode, float u, float v, int shadow)
{
	read_kind r = { t, at, bytes, mode, u, v, shadow };
	reads[read_count++] = r;
}

static DWORD hash_words(DWORD hash, void const *from, DWORD n)
{
	for (DWORD i = 0; i < n; i++)
		hash = (hash ^ ((DWORD const *)from)[i]) * 16777619u;
	return hash;
}
static DWORD hash_target(int i)
{
	D3DLOCKED_RECT r;
	D3DSurface_LockRect(&surfaces[i], &r, NULL, 0);
	DWORD h = hash_words(2166136261u, r.pBits, bytes_of(i) / 4);
	D3DSurface_UnlockRect(&surfaces[i]);
	return h;
}

/* the memory filled with words of any kind, a surface over each of the places, and the textures the draws read
   there */
static void make_work(void)
{
	BYTE *block = (BYTE *)port_video_alloc(SHARED, 4096);
	DWORD base = port_video_physical(block);
	for (DWORD i = 0; i < SHARED / 4; i++)
		((DWORD *)block)[i] = next() * 2654435761u;
	for (int i = 0; i < COLOURS + DEPTHS; i++)
	{
		place const *t = &targets[i];
		if (t->kind == 1)
		{
			swizzled_header(&surfaces[i], base + t->at, t->w, t->h, 1, 0, 0x50001);
			continue;
		}
		rows_header(&surfaces[i], t->kind == 0 ? 0x12 : t->kind == 2 ? 0x2a : 0x2e, base + t->at, t->w, t->h, 0x50001);
		rows_header(&words[i], next() >> 8 & 1 ? 0x12 : 0x1e, base + t->at, t->w, t->h, 0x40001);
		add_read(&words[i], t->at, bytes_of(i), 1, (float)t->w, (float)t->h, 0);
		if (t->kind >= 2)
		{
			rows_header(&shadows[i - COLOURS], 0x2e, base + t->at, t->w, t->h, 0x40001);
			add_read(&shadows[i - COLOURS], t->at, bytes_of(i), 2, (float)t->w, (float)t->h, 1);
		}
	}
	rows_header(&tall, 0x12, base, 128, 192, 0x40001);
	rows_header(&part, 0x12, base + 16 * K, 128, 32, 0x40001);
	swizzled_header(&chain, base + 128 * K, 64, 64, 4, 0, 0x40001);
	swizzled_header(&cube, base + 160 * K, 64, 64, 1, 4, 0x40001);
	add_read(&tall, 0, 96 * K, 1, 128, 192, 0);
	add_read(&part, 16 * K, 16 * K, 1, 128, 32, 0);
	add_read(&chain, 128 * K, 22 * K, 1, 1, 1, 0);
	add_read(&cube, 160 * K, 96 * K, 3, 1, 1, 0);
}

/* the targets set now: a colour target's number, and a depth buffer's, -1 for none */
static int work_colour, work_depth = -1;

static void work_targets(void)
{
	work_colour = (next() >> 7) % COLOURS;
	work_depth = (next() >> 7) % (DEPTHS + 1) - 1;
	if (work_depth >= 0)
	{
		place const &colour = targets[work_colour], &depth = targets[COLOURS + work_depth];
		if (depth.w < colour.w || depth.h < colour.h ||
			meet(colour.at, bytes_of(work_colour), depth.at, bytes_of(COLOURS + work_depth)))
			work_depth = -1;
	}
	D3DDevice_SetRenderTarget(&surfaces[work_colour], work_depth < 0 ? NULL : &surfaces[COLOURS + work_depth]);
}

static void work_clear(void)
{
	DWORD tw = targets[work_colour].w, th = targets[work_colour].h;
	struct { long x1, y1, x2, y2; } rect;
	DWORD flags = (work_depth >= 0 ? next() >> 9 & 3 : 0) | ((next() >> 9 & 3) ? 0xf0 : 0);
	int part_of = next() >> 9 & 1;
	set_viewport(0, 0, tw, th);
	rect.x1 = (next() >> 9) % tw;
	rect.x2 = rect.x1 + 1 + (next() >> 9) % (tw - rect.x1);
	rect.y1 = (next() >> 9) % th;
	rect.y2 = rect.y1 + 1 + (next() >> 9) % (th - rect.y1);
	DWORD color = next() * 2654435761u;
	float z = (float)(next() >> 24) / 255.0f;
	if (flags)
		D3DDevice_Clear(part_of, part_of ? &rect : NULL, flags, color, z, next() >> 9 & 255);
}

/* a texture that lies in neither of the targets, by its number; -1 where eight tries find none */
static int work_read(void)
{
	for (int tries = 0; tries < 8; tries++)
	{
		int r = (next() >> 7) % read_count;
		if (!meet(reads[r].at, reads[r].bytes, targets[work_colour].at, bytes_of(work_colour)) &&
			!(work_depth >= 0 && meet(reads[r].at, reads[r].bytes, targets[COLOURS + work_depth].at, bytes_of(COLOURS + work_depth))))
			return r;
	}
	return -1;
}

/* Sets up the texture stages and pixel shader for a draw in the work test.
   For RGB the shader multiplies the first texture, or the vertex color in its place, by the vertex color
   and adds the second texture if present. Alpha comes from the first texture or the vertex color. */
static void work_program(int const read[2])
{
	DWORD modes = 0;
	for (int s = 0; s < 2; s++)
	{
		int r = read[s];
		D3DDevice_SetTexture(s, r < 0 ? NULL : reads[r].texture);
		if (r >= 0)
			modes |= (reads[r].mode == 2 && s == 0 ? 1 : reads[r].mode) << (5 * s);
		D3DDevice_SetTextureStageState(s, D3DTSS_ADDRESSU, 3);
		D3DDevice_SetTextureStageState(s, D3DTSS_ADDRESSV, 3);
		DWORD filter = 1 + (next() >> 9 & 1);
		D3DDevice_SetTextureStageState(s, D3DTSS_MAGFILTER, filter);
		D3DDevice_SetTextureStageState(s, D3DTSS_MINFILTER, filter);
		D3DDevice_SetTextureStageState(s, D3DTSS_MIPFILTER, r >= 0 && reads[r].texture == &chain ? 1 + (next() >> 9 & 1) : 0);
	}
	memset(&g_def, 0, sizeof(g_def));
	g_def.PSTextureModes = modes;
	g_def.PSCombinerCount = 0x11100;
	g_def.PSFinalCombinerInputsABCD = (read[0] >= 0 ? 8u : 4u) << 24 | 4u << 16 | (read[1] >= 0 ? 9 : 0);
	g_def.PSFinalCombinerInputsEFG = (0x10 | (read[0] >= 0 && (next() >> 9 & 1) ? 8 : 4)) << 8;
	D3DDevice_SetPixelShaderProgram(&g_def);
}

static void work_states(void)
{
	static DWORD const factors[] = { 0, 1, 1, 0x300, 0x302, 0x303, 0x304, 0x306, 0x307, 0x8001 };
	D3DDevice_SetRenderState(D3DRS_SHADOWFUNC, 0x201 + (next() >> 9) % 6);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, next() >> 9 & 1);
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, factors[(next() >> 9) % 10]);
	D3DDevice_SetRenderState(D3DRS_DESTBLEND, factors[(next() >> 9) % 10]);
	D3DDevice_SetRenderState(D3DRS_BLENDCOLOR, next());
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, (next() >> 9 & 3) ? 0x1010101 : (next() >> 9 & 1) ? 0x10101 : 0x1000000);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, next() >> 9 & 1);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, 0x201 + (next() >> 9) % 7);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, next() >> 9 & 1);
	D3DDevice_SetRenderState(D3DRS_STENCILENABLE, !(next() >> 9 & 3));
	D3DDevice_SetRenderState(D3DRS_STENCILFUNC, 0x201 + (next() >> 9) % 7);
	D3DDevice_SetRenderState(D3DRS_STENCILREF, next() >> 9 & 255);
	D3DDevice_SetRenderState(D3DRS_STENCILPASS, next() >> 9 & 1 ? 0x1e01 : 0x1e00);
}

/* Draws a rectangle at a random position in the target. For a cube map, turn selects
   a fixed z coordinate of -1, 0 or 1 while x and y vary across the rectangle. */
static void work_quad(int const read[2], int turn)
{
	DWORD tw = targets[work_colour].w, th = targets[work_colour].h;
	float x0 = (float)((next() >> 9) % tw), y0 = (float)((next() >> 9) % th), z = (float)(next() >> 20) / 4095.0f;
	float x1 = x0 + 1 + (next() >> 9) % tw, y1 = y0 + 1 + (next() >> 9) % th;
	float const xs[4] = { x0, x1, x1, x0 }, ys[4] = { y0, y0, y1, y1 };
	DWORD color = next() * 2654435761u;
	float compare = (float)(next() >> 8);
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
	{
		float u = i == 1 || i == 2 ? 1.0f : 0.0f, v = i >= 2 ? 1.0f : 0.0f;
		for (int s = 0; s < 2; s++)
		{
			int r = read[s];
			if (r >= 0 && reads[r].mode == 3)
				D3DDevice_SetVertexData4f(2 + s, u * 2 - 1, v * 2 - 1, (float)(turn % 3 - 1), 1.0f);
			else if (r >= 0)
				D3DDevice_SetVertexData4f(2 + s, u * reads[r].u, v * reads[r].v, reads[r].shadow ? compare : 0.0f, 1.0f);
		}
		D3DDevice_SetVertexDataColor(9, color);
		D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (xs[i] - 320.0f) / 320.0f, (240.0f - ys[i]) / 240.0f, z, 1.0f);
	}
	D3DDevice_End();
}

/* up to three rectangles, at times under a visibility test whose count is printed */
static void work_draw(int op)
{
	int read[2];
	read[0] = work_read();
	read[1] = work_read();
	set_viewport(0, 0, targets[work_colour].w, targets[work_colour].h);
	work_program(read);
	work_states();
	int quads = 1 + (next() >> 9) % 3, counted = !(next() >> 9 & 3);
	if (counted)
		begin_count();
	for (int q = 0; q < quads; q++)
		work_quad(read, q + op);
	if (counted)
	{
		UINT pixels = 0;
		D3DDevice_EndVisibilityTest(op & 7);
		while (D3DDevice_GetVisibilityTestResult(op & 7, &pixels, NULL) != 0)
			;
		printf("hash count %d %u\n", op, pixels);
	}
}

/* words written into a part of a target through a lock */
static void work_write(void)
{
	int i = (next() >> 7) % (COLOURS + DEPTHS), n = bytes_of(i) / 4, from = (next() >> 7) % n, count = 1 + (next() >> 7) % (n - from);
	D3DLOCKED_RECT r;
	D3DSurface_LockRect(&surfaces[i], &r, NULL, 0);
	for (int k = 0; k < count; k++)
		((DWORD *)r.pBits)[from + k] = next() * 2654435761u;
	D3DSurface_UnlockRect(&surfaces[i]);
}

static void work_sums(int op)
{
	DWORD h[COLOURS + DEPTHS];
	for (int i = 0; i < COLOURS + DEPTHS; i++)
		h[i] = hash_target(i);
	printf("hash %d all", op);
	for (int i = 0; i < COLOURS + DEPTHS; i++)
		printf(" %s:%08lx", targets[i].name, (unsigned long)h[i]);
	printf("\n");
}

/* so many steps in a random order on targets that share memory: targets set, clears, draws that read what others drew,
   locks that read or write, presents. test.py holds the sums of every path against each other */
static void work_part(DWORD first_seed, int ops)
{
	seed = first_seed * 2654435761u | 1;
	make_work();
	D3DDevice_SetRenderTarget(&surfaces[0], NULL);
	for (int op = 0; op < ops; op++)
	{
		int what = (next() >> 7) % 32;
		if (what < 7)
		{
			work_targets();
			continue;
		}
		if (what < 10)
			work_clear();
		else if (what < 24)
			work_draw(op);
		else if (what < 27)
		{
			int i = (next() >> 7) % (COLOURS + DEPTHS);
			printf("hash %d lock %s %08lx\n", op, targets[i].name, (unsigned long)hash_target(i));
		}
		else if (what < 30)
			work_write();
		else
			D3DDevice_Swap(0);
		if (op == ops - 1 || op % 40 == 39)
			work_sums(op);
	}
}

int main(int count, char **words)
{
	char const *part = count > 1 ? words[1] : "";
	if (!strcmp(part, "ends"))
		atexit(ends_last);
	if (!start())
		return 1;
	printf("backend %s\n", port_backend_name());
	if (!strcmp(part, "inside"))
		inside_part();
	else if (!strcmp(part, "carry"))
		carry_part();
	else if (!strcmp(part, "two"))
		two_part();
	else if (!strcmp(part, "hours"))
		hours_part();
	else if (!strcmp(part, "room"))
		room_part();
	else if (!strcmp(part, "fresh"))
		fresh_part();
	else if (!strcmp(part, "kill"))
		kill_part();
	else if (!strcmp(part, "full"))
		full_part();
	else if (!strcmp(part, "lost"))
		lost_part();
	else if (!strcmp(part, "ends"))
		ends_part(count > 2 ? atoi(words[2]) : 60);
	else if (!strcmp(part, "unusable"))
		unusable_part(count > 2 ? atoi(words[2]) : 6000, count > 3 ? atoi(words[3]) : 8);
	else if (!strcmp(part, "again"))
		again_part(count > 2 ? atoi(words[2]) : 0, count > 3 ? atoi(words[3]) : 0, count > 4 ? atoi(words[4]) : 1,
			count > 5 ? atoi(words[5]) : 0);
	else if (!strcmp(part, "slept"))
		slept_part();
	else if (!strcmp(part, "days"))
		days_part(count > 2 ? atoi(words[2]) : 360);
	else if (!strcmp(part, "stop"))
		stop_part(count > 2 ? words[2] : "marks");
	else if (!strcmp(part, "work"))
		work_part(count > 2 ? atoi(words[2]) : 1, count > 3 ? atoi(words[3]) : 400);
	else if (strcmp(part, "card"))
		TEST_CHECK("watch", "the program's word names a part", 0);
	{
		/* with the check, what it compared */
		unsigned long counts[8];
		port_backend_counts(counts);
		if (port_vulkan_checking())
			printf("frames checked %lu, different %lu\n", counts[6], counts[7]);
	}
	printf("done %d\n", test_failures);
	return test_end();
}
