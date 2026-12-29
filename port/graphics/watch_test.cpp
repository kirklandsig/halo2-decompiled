/* This program tests graphics command order, image layouts, memory use, device loss and timing.
   Start at main to see how the first argument selects a test. watch_tests.py supplies the arguments
   and checks the results for test.py. Most runs use host/vulkan_watch.c in place of the host's Vulkan
   loader. It tracks command order and objects still in use. It can simulate devices this machine lacks.

     inside  textures and a lock whose memory holds a newer render target
             somewhere past its first byte: a cube map's second face, a
             chain's second level, the lower half of a texture in rows, and
             that half drawn again and read again with nothing written to the
             memory between
     carry   two targets that share memory cleared in turn, each parked by
             the other
     two     one draw that reads two depth buffers of one size as colors,
             one on each of two stages
     hours   296 textures read in turn while the backend's count of draws
             goes past 32 bits (built with PORT_VK_DRAWS_FROM just before);
             the watch counts the memory allocations made
     room    300 textures read again in each of three frames: none let go
             with 300 or more slots, each made again in every frame
             with room for 256 (HALO2_PORT_VULKAN_TEXTURE_ROOM, as the
             hours part has)
     fresh   a new texture in each frame. The software driver must finish
             drawing before the backend creates the next view (WATCH_LOCK).
     kill    the stages' alpha kill, in a draw that writes color and in one
             that writes the depth alone
     card    says which host device was opened (WATCH_CARDS)
     full    more textures than the device has room for, eight to a target:
             the backend goes on (WATCH_MB)
     lost    draws, reads back, and ends; the watch says the device is lost on
             the way (WATCH_FAIL)
     ends    another thread ends the program during recovery. The watch
             checks for vkCreateInstance calls still in progress or started
             after the backend shuts down.
     unusable
             a card opens but cannot be used. The test checks that the
             backend keeps trying and spaces out its attempts.
     again   the device is lost on the way and can be opened again:
             frames with a texture, a target drawn anew and read, the depth
             buffer and a visibility test, the frames read back checked
             except those a device was lost in, on whichever path (WATCH_LOST)
     slept   says when it is ready to be stopped from outside; the blanks
             given in the second after it is let go on
     days    the counts that come round after days: visibility tests while the backend's number of its
             submissions goes past 2^32, and frames late while the blanks'
             count does (built with PORT_VK_GIVEN_FROM and PORT_BLANKS_FROM
             just before). The second argument gives the number of blanks
             before their count wraps.
     stop    the vertical blanks the game is given while a call of the
             device takes long: its own marks around a wait, and
             a lock, a draw and a present on a host device whose waits or
             pipelines take a second and more (WATCH_SLOW)
     work    random work on render targets that share memory: clears, draws,
             levels, cube faces and depth buffers read as textures, locks
             that read and write, visibility tests and presents, a line
             "hash" for everything read. The lines of the backend's runs are
             the headless run's, with little device memory (WATCH_MB) and
             with a card's kinds of memory. The watch checks command order
             and looks for slow memory reads. */
#include "test_scenes.h"
#include "graphics_shader_internal.h"

enum
{
	WIDTH = 640, HEIGHT = 480,
	ALPHA_KILL_ENABLED = 4,
	TWO_PROJECTED_TEXTURES = pack_texture_modes(MODE_FLAT, MODE_FLAT)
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
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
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
	D3DDevice_Clear(0, NULL, CLEAR_ALL, color, 1.0f, 0);
}

static void read_back(void)
{
	port_backend_read_back_buffer((unsigned char *)g_pixels, sizeof(g_pixels));
}

enum { K = 1024, LINEAR_XRGB = 0x1e, SECOND_TEXTURE_REGISTER = FIRST_TEXTURE_REGISTER + 1 };

/* Fill the five words common to a surface and texture with tightly packed 32-bit rows.
   A surface's separate Parent field stays untouched. */
static void rows_header(D3DPixelContainer *t, DWORD format, DWORD data, DWORD w, DWORD h, DWORD common)
{
	memset(t, 0, sizeof(*t));
	t->Common = common;
	t->Data = data;
	t->Format = FORMAT_ONE_LEVEL | (format << 8);
	t->Size = surface_size_word(w, h);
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
   Set `more` to PORT_FORMAT_CUBEMAP for a cube map and to 0 otherwise. */
static void swizzled_header(D3DPixelContainer *t, DWORD data, DWORD w, DWORD h, DWORD levels, DWORD more, DWORD common)
{
	memset(t, 0, sizeof(*t));
	t->Common = common;
	t->Data = data;
	t->Format = FORMAT_2D | more | (D3DFMT_A8R8G8B8 << 8) | (levels << 16) |
		(log2_of(w) << 20) | (log2_of(h) << 24);
}

/* ---- inside ---- */

static D3DSurface out;

static void fill(D3DSurface *s, DWORD size, DWORD color)
{
	D3DDevice_SetRenderTarget(s, NULL);
	set_viewport(0, 0, size, size);
	D3DDevice_Clear(0, NULL, CLEAR_COLOR, color, 1.0f, 0);
}

/* Draw the texture across a 64 by 64 target and return the RGB value
   halfway across and three quarters down, at pixel (32, 48).
   For a flat texture the coordinates run from 0 to u across and from 0 to v down.
   For a cube map (u, v, w) is the direction at the top left corner. Its v grows by
   0.1 across and its w by 0.1 down.
   mip is the filter between levels: D3DTEXF_NONE or D3DTEXF_POINT. */
static DWORD read_at(D3DTexture *t, DWORD mode, float u, float v, float w, DWORD mip)
{
	float const xs[4] = { 0, 64, 64, 0 }, ys[4] = { 0, 0, 64, 64 };
	fill(&out, 64, 0xff000000);
	D3DDevice_SetTexture(0, t);
	stage_states(D3DTEXF_POINT, D3DTADDRESS_CLAMP);
	D3DDevice_SetTextureStageState(0, D3DTSS_MIPFILTER, mip);
	memset(&g_def, 0, sizeof(g_def));
	g_def.PSTextureModes = mode;
	g_def.PSCombinerCount = FINAL_COMBINER_ONLY;
	g_def.PSFinalCombinerInputsABCD = FIRST_TEXTURE_REGISTER;
	g_def.PSFinalCombinerInputsEFG = (ALPHA_INPUT | VERTEX_COLOR_REGISTER) << 8;
	D3DDevice_SetPixelShaderProgram(&g_def);
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
	{
		float a = i == 1 || i == 2 ? 1.0f : 0.0f, b = i >= 2 ? 1.0f : 0.0f;
		if (mode == MODE_CUBE)
			D3DDevice_SetVertexData4f(TWO_TEXTURES_FIRST_INPUT, u, v + a * 0.1f, w + b * 0.1f, 1.0f);
		else
			D3DDevice_SetVertexData4f(TWO_TEXTURES_FIRST_INPUT, a * u, b * v, 0.0f, 1.0f);
		send_position(D3DVSDE_VERTEX, xs[i], ys[i]);
	}
	D3DDevice_End();
	return surface_word_at(&out, 32, 48) & 0xffffff;
}

static void inside_part(void)
{
	static D3DSurface target;
	static D3DTexture t;
	BYTE *block = (BYTE *)port_video_alloc(256 * K, PORT_VIDEO_PAGE);
	DWORD base = port_video_physical(block), face, level, half, again, locked;
	D3DLOCKED_RECT r;
	memset(block, 0, 256 * K);
	rows_header(&out, LINEAR_ARGB, base + 192 * K, 64, 64, SURFACE_ONE_REFERENCE);
	/* a cube of 64 x 64 faces, its second face drawn */
	swizzled_header(&target, base + 16 * K, 64, 64, 1, 0, SURFACE_ONE_REFERENCE);
	fill(&target, 64, 0xff112233);
	swizzled_header(&t, base, 64, 64, 1, PORT_FORMAT_CUBEMAP, TEXTURE_ONE_REFERENCE);
	face = read_at(&t, MODE_CUBE, -1.0f, 0.0f, 0.0f, D3DTEXF_NONE);
	/* a chain of 64 and 32, its second level drawn, read at 2 texels a pixel */
	memset(block, 0, 192 * K);
	swizzled_header(&target, base + 16 * K, 32, 32, 1, 0, SURFACE_ONE_REFERENCE);
	fill(&target, 32, 0xff445566);
	swizzled_header(&t, base, 64, 64, 2, 0, TEXTURE_ONE_REFERENCE);
	level = read_at(&t, MODE_FLAT, 2.0f, 2.0f, 0.0f, D3DTEXF_POINT);
	/* rows of 64 x 128, the lower half drawn; then drawn again, with
	   nothing written to the memory since the texture was read */
	rows_header(&target, LINEAR_ARGB, base + 16 * K, 64, 64, SURFACE_ONE_REFERENCE);
	fill(&target, 64, 0xff778899);
	rows_header(&t, LINEAR_ARGB, base, 64, 128, TEXTURE_ONE_REFERENCE);
	half = read_at(&t, MODE_FLAT, 64.0f, 128.0f, 0.0f, D3DTEXF_NONE);
	fill(&target, 64, 0xff99aabb);
	again = read_at(&t, MODE_FLAT, 64.0f, 128.0f, 0.0f, D3DTEXF_NONE);
	fill(&target, 64, 0xffaabbcc);
	D3DTexture_LockRect(&t, 0, &r, NULL, 0);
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

/* Clears two targets that share memory in turn and checks that a lock finds
   what was cleared last. When one target takes over the memory, the backend
   parks the other's image: it copies the newer pixels to the carry buffer on
   the card (vulkan/carried_ranges.h). Each clear after the first parks the
   other's image, whose pixels overlap those parked before, with no read of
   them between. */
static void carry_part(void)
{
	static D3DSurface wide, small;
	BYTE *block = (BYTE *)port_video_alloc(64 * K, PORT_VIDEO_PAGE);
	DWORD base = port_video_physical(block), first, inside, last;
	D3DLOCKED_RECT r;
	memset(block, 0, 64 * K);
	rows_header(&wide, LINEAR_ARGB, base, 64, 128, SURFACE_ONE_REFERENCE);
	rows_header(&small, LINEAR_ARGB, base + 8 * K, 64, 64, SURFACE_ONE_REFERENCE);
	for (int n = 0; n < 3; n++)
	{
		D3DDevice_SetRenderTarget(&wide, NULL);
		set_viewport(0, 0, 64, 128);
		D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0xff010203 * (n + 1), 1.0f, 0);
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

/* Read the center word of one of the 128 by 128 surfaces. */
static DWORD center_pixel(D3DSurface *surface)
{
	return surface_word_at(surface, 64, 64);
}

/* Sample the nearest texel at the base level, clamping both coordinates at the edges. */
static inline __attribute__((always_inline)) void set_point_clamp(DWORD stage)
{
	set_sampler_filters(stage, D3DTEXF_POINT, D3DTEXF_NONE, D3DTADDRESS_CLAMP, D3DTADDRESS_CLAMP);
}

static void two_part(void)
{
	enum { SIDE = 128, BYTES_PER_SURFACE = SIDE * SIDE * sizeof(DWORD) };
	static D3DSurface deep[2], color_target;
	static D3DTexture words[2];
	BYTE *block = (BYTE *)port_video_alloc(3 * BYTES_PER_SURFACE, PORT_VIDEO_PAGE);
	DWORD base = port_video_physical(block);
	memset(block, 0, 3 * BYTES_PER_SURFACE);
	rows_header(&color_target, LINEAR_ARGB, base + 2 * BYTES_PER_SURFACE, SIDE, SIDE, SURFACE_ONE_REFERENCE);
	for (int i = 0; i < 2; i++)
	{
		rows_header(&deep[i], D3DFMT_D24S8, base + i * BYTES_PER_SURFACE, SIDE, SIDE, SURFACE_ONE_REFERENCE);
		rows_header(&words[i], LINEAR_ARGB, base + i * BYTES_PER_SURFACE, SIDE, SIDE, TEXTURE_ONE_REFERENCE);
		D3DDevice_SetRenderTarget(&color_target, &deep[i]);
		set_viewport(0, 0, SIDE, SIDE);
		/* a word's bytes: the stencil is the blue, the depth the rest */
		D3DDevice_Clear(0, NULL, CLEAR_DEPTH | CLEAR_STENCIL, 0, i ? 0.25f : 0.75f, i ? 0x40 : 0xc0);
	}
	D3DDevice_SetRenderTarget(&color_target, NULL);
	set_viewport(0, 0, SIDE, SIDE);
	D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0, 1.0f, 0);
	for (int s = 0; s < 2; s++)
	{
		D3DDevice_SetTexture(s, &words[s]);
		set_point_clamp(s);
	}
	memset(&g_def, 0, sizeof(g_def));
	g_def.PSTextureModes = TWO_PROJECTED_TEXTURES;
	g_def.PSCombinerCount = FINAL_COMBINER_ONLY;
	/* The vertex color selects the first texture where 1 and the second where 0. */
	g_def.PSFinalCombinerInputsABCD = combiner_inputs(VERTEX_COLOR_REGISTER, FIRST_TEXTURE_REGISTER, SECOND_TEXTURE_REGISTER);
	g_def.PSFinalCombinerInputsEFG = (ALPHA_INPUT | VERTEX_COLOR_REGISTER) << 8;
	D3DDevice_SetPixelShaderProgram(&g_def);
	float const xs[4] = { 0, SIDE, SIDE, 0 }, ys[4] = { 0, 0, SIDE, SIDE };
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
	{
		for (int s = 0; s < 2; s++)
			D3DDevice_SetVertexData4f(TWO_TEXTURES_FIRST_INPUT + s, xs[i], ys[i], 0.0f, 1.0f);
		D3DDevice_SetVertexDataColor(TEST_COLOR_INPUT, 0xffff0000);
		send_position(D3DVSDE_VERTEX, xs[i], ys[i]);
	}
	D3DDevice_End();
	DWORD const first = center_pixel(&deep[0]), second = center_pixel(&deep[1]);
	DWORD const got = center_pixel(&color_target), want = (first & 0xff0000) | (second & 0xffff);
	printf("note first %08lx second %08lx drawn %08lx\n", first, second, got);
	TEST_CHECK("two", "each stage reads its own depth buffer", (got & 0xffffff) == want);
}

/* ---- textures for hours, room, fresh and full ---- */

enum { TILE = 16, COLUMNS = WIDTH / TILE, ROWS = HEIGHT / TILE };

/* Create a TILE by TILE texture, fill it and return it. Each texel is color plus
   across for each column and down for each row. */
static inline __attribute__((always_inline)) D3DTexture *make_square_texture(DWORD color, DWORD across = 0, DWORD down = 0)
{
	D3DTexture *t = D3DDevice_CreateTexture2(TILE, TILE, 1, 1, 0, LINEAR_ARGB, D3DRTYPE_TEXTURE);
	D3DLOCKED_RECT r;
	D3DTexture_LockRect(t, 0, &r, NULL, 0);
	for (int y = 0; y < TILE; y++)
	{
		DWORD *row = (DWORD *)((BYTE *)r.pBits + y * r.Pitch);
		for (int x = 0; x < TILE; x++)
			row[x] = color + x * across + y * down;
	}
	D3DTexture_UnlockRect(t, 0);
	return t;
}

/* Draw the rectangle with texture coordinates from (left_u, 0) to (right_u, bottom_v).
   A tile starts at texel zero. Each strip in full_part starts at its own column. */
static inline __attribute__((always_inline)) void draw_texture_rect(float x, float y, float width, float height,
	float left_u = 0, float right_u = TILE, float bottom_v = TILE)
{
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int k = 0; k < 4; k++)
	{
		bool const right = k == 1 || k == 2, bottom = k >= 2;
		D3DDevice_SetVertexData4f(TWO_TEXTURES_FIRST_INPUT, right ? right_u : left_u, bottom ? bottom_v : 0, 0.0f, 1.0f);
		send_position(D3DVSDE_VERTEX, right ? x + width : x, bottom ? y + height : y);
	}
	D3DDevice_End();
}

/* Return the top-left texel for hours and the solid color for room. */
static inline __attribute__((always_inline)) constexpr DWORD tile_color(DWORD index)
{
	return 0xff000000u | (index * 7919u);
}

static_assert(tile_color(0) == 0xff000000u && tile_color(299) == 0xff242125u, "First and last tiles in room");

/* ---- hours ---- */

/* Reads OLD textures once, then NEW more textures 20 times over, a square for each read.
   watch_tests.py gives the backend room for 256 textures and starts its count of draws
   256 short of 2^32. It also checks the allocation count against WATCH_IMAGES after
   the run. With a separate allocation per texture, this catches textures made again at each read.
   The check here covers the last draw alone. */
static void hours_part(void)
{
	enum { OLD = 256, NEW = 40, TILE_DRAWS = OLD + NEW * 20 };
	static D3DTexture *t[OLD + NEW];
	for (int i = 0; i < OLD + NEW; i++)
		t[i] = make_square_texture(tile_color(i), 1, 3);
	clear_all(0xff000000);
	stage_states(D3DTEXF_POINT, D3DTADDRESS_CLAMP);
	show_register(&g_def, MODE_FLAT, FIRST_TEXTURE_REGISTER);
	int seen_x = 0, seen_y = 0;
	DWORD seen_want = 0;
	for (int n = 0; n < TILE_DRAWS; n++)
	{
		int i = n < OLD ? n : OLD + (n - OLD) % NEW;
		D3DDevice_SetTexture(0, t[i]);
		seen_x = n % COLUMNS * TILE;
		seen_y = n / COLUMNS % ROWS * TILE;
		seen_want = tile_color(i);
		draw_texture_rect(seen_x, seen_y, TILE, TILE);
		if (n % COLUMNS == COLUMNS - 1 && n + 1 < TILE_DRAWS)
			D3DDevice_Swap(0);
	}
	/* the last of them is on the screen as it was written */
	read_back();
	printf("note the last texture's corner %08lx\n", g_pixels[seen_y * WIDTH + seen_x]);
	TEST_CHECK("hours", "the last draws' texture is on the screen", g_pixels[seen_y * WIDTH + seen_x] == seen_want);
}

/* ---- room ---- */

/* 300 textures of one color each, all of them read again in each of three
   frames, a square a texture */
static void room_part(void)
{
	enum { TEXTURES = 300, FRAMES = 3 };
	static D3DTexture *t[TEXTURES];
	enum { ROOM_SLOTS, ROOM_PEAK_SLOTS, ROOM_PEAK_BYTES, ROOM_EVICTIONS, ROOM_COUNTS };
	unsigned long long before[ROOM_COUNTS], after[ROOM_COUNTS];
	long wrong = 0;
	for (int i = 0; i < TEXTURES; i++)
		t[i] = make_square_texture(tile_color(i));
	stage_states(D3DTEXF_POINT, D3DTADDRESS_CLAMP);
	show_register(&g_def, MODE_FLAT, FIRST_TEXTURE_REGISTER);
	port_vulkan_texture_room_counts(before);
	for (int frame = 0; frame < FRAMES; frame++)
	{
		clear_all(0xff000000);
		for (int i = 0; i < TEXTURES; i++)
		{
			D3DDevice_SetTexture(0, t[i]);
			draw_texture_rect(i % COLUMNS * TILE, i / COLUMNS * TILE, TILE, TILE);
		}
		if (frame + 1 < FRAMES)
			D3DDevice_Swap(0);
	}
	read_back();
	for (int i = 0; i < TEXTURES; i++)
	{
		int const left = i % COLUMNS * TILE, top = i / COLUMNS * TILE;
		for (int y = top; y < top + TILE; y++)
			for (int x = left; x < left + TILE; x++)
				wrong += g_pixels[y * WIDTH + x] != tile_color(i);
	}
	port_vulkan_texture_room_counts(after);
	unsigned long const let_go = (unsigned long)(after[ROOM_EVICTIONS] - before[ROOM_EVICTIONS]);
	unsigned long const rooms = (unsigned long)after[ROOM_SLOTS];
	printf("note room for %lu textures, %lu kept at most, %lu let go, %ld pixels wrong\n",
		rooms, (unsigned long)after[ROOM_PEAK_SLOTS], let_go, wrong);
	TEST_CHECK("room", "every texture is on the screen", wrong == 0);
	TEST_CHECK("room", "with room for them all none is let go; with less, each is made again in every frame",
		!port_vulkan_on() || (rooms >= TEXTURES ? let_go == 0 : let_go >= (FRAMES - 1) * TEXTURES));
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
	stage_states(D3DTEXF_POINT, D3DTADDRESS_CLAMP);
	show_register(&g_def, MODE_FLAT, FIRST_TEXTURE_REGISTER);
	for (int frame = 0; frame < FRAMES; frame++)
	{
		if (frame)
			D3DDevice_Swap(0);
		t[frame] = make_square_texture(0xff102030 + frame);
		clear_all(0xff000000);
		D3DDevice_SetTexture(0, t[frame]);
		draw_texture_rect(0, 0, 64, 64);
	}
	read_back();
	for (int y = 0; y < 64; y++)
		for (int x = 0; x < 64; x++)
			wrong += g_pixels[y * WIDTH + x] != 0xff102030 + FRAMES - 1;
	printf("note fresh: %ld pixels wrong\n", wrong);
	TEST_CHECK("fresh", "the last frame's texture is on the screen", wrong == 0);
}

/* ---- kill ---- */

/* Draws a square using the test texture. The left half has an alpha byte of 0
   except in the top eight rows, where it is 1. The right half has an alpha
   byte of 255. The second stage swaps the texture coordinates. */
static void draw_alpha_test_quad(float z)
{
	float const xs[4] = { 100, 164, 164, 100 }, ys[4] = { 100, 100, 164, 164 };
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
	{
		D3DDevice_SetVertexData4f(TWO_TEXTURES_FIRST_INPUT, xs[i] - 100, ys[i] - 100, 0.0f, 1.0f);
		D3DDevice_SetVertexData4f(TWO_TEXTURES_FIRST_INPUT + 1, ys[i] - 100, xs[i] - 100, 0.0f, 1.0f);   /* (a second stage: the upper half) */
		send_position(D3DVSDE_VERTEX, xs[i], ys[i], z);
	}
	D3DDevice_End();
}

static void kill_part(void)
{
	D3DTexture *t = D3DDevice_CreateTexture2(64, 64, 1, 1, 0, LINEAR_ARGB, D3DRTYPE_TEXTURE);
	D3DLOCKED_RECT r;
	DWORD seen[2][2], behind[2][2], both[3], least = 0;
	D3DTexture_LockRect(t, 0, &r, NULL, 0);
	for (int y = 0; y < 64; y++)
		for (int x = 0; x < 64; x++)
			((DWORD *)((BYTE *)r.pBits + y * r.Pitch))[x] = x >= 32 ? 0xff00ff00u : y < 8 ? 0x01ff0000u : 0x00ff0000u;
	D3DTexture_UnlockRect(t, 0);
	D3DDevice_SetTexture(0, t);
	show_register(&g_def, MODE_FLAT, FIRST_TEXTURE_REGISTER);
	for (int on = 0; on < 2; on++)
	{
		clear_all(0xff102030);
		stage_states(D3DTEXF_POINT, D3DTADDRESS_CLAMP);
		D3DDevice_SetTextureStageState(0, D3DTSS_ALPHAKILL, on ? ALPHA_KILL_ENABLED : 0);
		draw_alpha_test_quad(0.5f);
		read_back();
		/* The log uses normalized alpha. Its 1 is byte 255, while least samples byte 1. */
		seen[on][0] = g_pixels[130 * WIDTH + 110];
		seen[on][1] = g_pixels[130 * WIDTH + 150];
		least = g_pixels[104 * WIDTH + 110];
		/* the depth alone, as the light passes draw their casters; then a
		   draw behind it, which shows where no depth was written */
		clear_all(0xff102030);
		D3DDevice_SetRenderState(D3DRS_ZENABLE, 1);
		D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
		D3DDevice_SetRenderState(D3DRS_ZFUNC, PORT_SHADER_COMPARE_LESS);
		D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0);
		draw_alpha_test_quad(0.25f);
		D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
		D3DDevice_SetTextureStageState(0, D3DTSS_ALPHAKILL, 0);
		draw_alpha_test_quad(0.5f);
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
		set_point_clamp(s);
		D3DDevice_SetTextureStageState(s, D3DTSS_ALPHAKILL, ALPHA_KILL_ENABLED);
	}
	show_register(&g_def, TWO_PROJECTED_TEXTURES, FIRST_TEXTURE_REGISTER);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0);
	draw_alpha_test_quad(0.25f);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
	D3DDevice_SetTextureStageState(0, D3DTSS_ALPHAKILL, 0);
	D3DDevice_SetTextureStageState(1, D3DTSS_ALPHAKILL, 0);
	D3DDevice_SetTexture(1, NULL);
	show_register(&g_def, MODE_FLAT, FIRST_TEXTURE_REGISTER);
	draw_alpha_test_quad(0.5f);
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

/* Give each texture a distinct strip color across all four targets. */
static inline __attribute__((always_inline)) constexpr DWORD strip_color(DWORD texture_index)
{
	return 0xff000000u | (texture_index * 0x050301u);
}

static_assert(strip_color(0) == 0xff000000u && strip_color(31) == 0xff9b5d1fu, "First and last strips in full");

/* Fills the device's memory with textures and new render targets in turn.
   watch_tests.py runs it again with too little room for all of them (WATCH_FULL).
   The textures no draw needs now make way, and the backend goes on. A pixel of
   each strip is read at the end. */
static void full_part(void)
{
	enum { TEXTURES = 32, SIDE = 256, TARGETS = 4 };   /* (the textures and targets take 9 MB of video memory) */
	enum { STRIPS = TEXTURES / TARGETS, STRIP_WIDTH = SIDE / STRIPS };
	static D3DTexture *t[TEXTURES];
	static D3DSurface targets[TARGETS];
	BYTE *block = (BYTE *)port_video_alloc(TARGETS * SIDE * SIDE * 4, PORT_VIDEO_PAGE);
	DWORD base = port_video_physical(block);
	long wrong = 0;
	D3DLOCKED_RECT r;
	for (int i = 0; i < TEXTURES; i++)
	{
		t[i] = D3DDevice_CreateTexture2(SIDE, SIDE, 1, 1, 0, LINEAR_ARGB, D3DRTYPE_TEXTURE);
		D3DTexture_LockRect(t[i], 0, &r, NULL, 0);
		for (int k = 0; k < SIDE * SIDE; k++)
			((DWORD *)r.pBits)[k] = strip_color(i);
		D3DTexture_UnlockRect(t[i], 0);
	}
	stage_states(D3DTEXF_POINT, D3DTADDRESS_CLAMP);
	show_register(&g_def, MODE_FLAT, FIRST_TEXTURE_REGISTER);
	for (int n = 0; n < TARGETS; n++)
	{
		rows_header(&targets[n], LINEAR_ARGB, base + n * SIDE * SIDE * 4, SIDE, SIDE, SURFACE_ONE_REFERENCE);
		D3DDevice_SetRenderTarget(&targets[n], NULL);
		set_viewport(0, 0, SIDE, SIDE);
		D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0xff000000, 1.0f, 0);
		for (int i = 0; i < STRIPS; i++)
		{
			float const x = (float)(i * STRIP_WIDTH);
			D3DDevice_SetTexture(0, t[n * STRIPS + i]);
			draw_texture_rect(x, 0, STRIP_WIDTH, SIDE, x, x + STRIP_WIDTH, SIDE);
		}
	}
	for (int n = 0; n < TARGETS; n++)
	{
		D3DSurface_LockRect(&targets[n], &r, NULL, 0);
		for (int i = 0; i < STRIPS; i++)
		{
			int const center = i * STRIP_WIDTH + STRIP_WIDTH / 2;
			wrong += ((DWORD *)r.pBits)[100 * SIDE + center] != strip_color(n * STRIPS + i);
		}
		D3DSurface_UnlockRect(&targets[n]);
	}
	printf("note %ld of %d strips wrong\n", wrong, TEXTURES);
	TEST_CHECK("full", "every target holds its textures' strips", wrong == 0);
}

/* ---- ends, unusable and lost ---- */

/* Entries returned by port_vulkan_loss_counts. */
enum { DEVICE_LOSSES, REOPEN_SUCCESSES, REOPEN_FAILURES, LOSS_COUNT_SIZE };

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
/* Tests shutdown from another thread during recovery from device loss,
   as when the window closes. The other thread waits MS milliseconds after
   the loss, shuts down the backend and exits. The game's thread keeps
   drawing for another second. The stand-in checks for vkCreateInstance calls
   still in progress when it checks the count or started after it receives
   the shutdown signal. */
static void ends_part(int ms)
{
	unsigned long counts[LOSS_COUNT_SIZE], thread;
	int told = 0;
	ends_in = ms;
	for (int n = 0; n < 4000; n++)
	{
		clear_all(0xff000000 | (n * 0x010101));
		D3DDevice_Swap(0);
		port_vulkan_loss_counts(counts);
		if (counts[DEVICE_LOSSES] && !told)
		{
			TEST_CHECK("watch", "a second thread ends the program", pthread_create(&thread, NULL, ends, NULL) == 0);
			told = 1;
		}
		usleep(5000);
	}
	TEST_CHECK("watch", "the program ended", 0);
}

/* Checks that the backend keeps trying a card that opens but cannot draw.
   Each attempt delays drawing, so the backend must space out its retries.
   At most MOST attempts may fail in the first MS milliseconds. A busy
   computer has three times that long to reach five failed attempts. */
static void unusable_part(int ms, int most)
{
	enum { TRIES = 5 };
	unsigned long counts[LOSS_COUNT_SIZE], in_time = 0;
	DWORD const from = GetTickCount();
	for (int n = 0, past; ; n++)
	{
		clear_all(0xff000000 | (n * 0x010101));
		D3DDevice_Swap(0);
		usleep(5000);
		past = (int)(GetTickCount() - from);
		port_vulkan_loss_counts(counts);
		if (past < ms)
			in_time = counts[REOPEN_FAILURES];
		else if (counts[REOPEN_FAILURES] >= TRIES || past >= 3 * ms)
			break;
	}
	printf("note %lu lost, %lu opened again, %lu tries failed, %lu of them in time\n",
		counts[DEVICE_LOSSES], counts[REOPEN_SUCCESSES], counts[REOPEN_FAILURES], in_time);
	TEST_CHECK("watch", "a card that cannot be used is asked for again",
		counts[DEVICE_LOSSES] == 1 && counts[REOPEN_SUCCESSES] == 0 && counts[REOPEN_FAILURES] >= TRIES);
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

/* ---- again ---- */

/* Draw a 40 by 40 rectangle at (x, y) and depth z.
   The texture spans u texels across and v texels down.
   If t is null, use the vertex color instead. This draw needs its own
   corner loop to send a color even when it omits the texture coordinates. */
static void again_draw(D3DTexture *t, float u, float v, DWORD color, float x, float y, float z)
{
	float const xs[4] = { x, x + 40, x + 40, x }, ys[4] = { y, y, y + 40, y + 40 };
	D3DDevice_SetTexture(0, t);
	if (t)
		stage_states(D3DTEXF_POINT, D3DTADDRESS_CLAMP);
	show_register(&g_def, t ? MODE_FLAT : 0, t ? FIRST_TEXTURE_REGISTER : VERTEX_COLOR_REGISTER);
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
	{
		if (t)
			D3DDevice_SetVertexData4f(TWO_TEXTURES_FIRST_INPUT, i == 1 || i == 2 ? u : 0.0f, i >= 2 ? v : 0.0f, 0.0f, 1.0f);
		D3DDevice_SetVertexDataColor(TEST_COLOR_INPUT, color);
		send_position(D3DVSDE_VERTEX, xs[i], ys[i], z);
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
	BYTE *block = (BYTE *)port_video_alloc(64 * K, PORT_VIDEO_PAGE);
	DWORD const base = port_video_physical(block);
	for (int i = 0; i < 64 * 64; i++)
		((DWORD *)block)[i] = 0xff000000 | (i < 64 * 32 ? 0x3366cc : 0xcc6633);
	rows_header(&again_still, LINEAR_ARGB, base, 64, 64, TEXTURE_ONE_REFERENCE);
	rows_header(&again_small, LINEAR_ARGB, base + 32 * K, 64, 64, SURFACE_ONE_REFERENCE);
	rows_header(&again_small_read, LINEAR_ARGB, base + 32 * K, 64, 64, TEXTURE_ONE_REFERENCE);
	rows_header(&again_once, LINEAR_ARGB, base + 48 * K, 64, 64, SURFACE_ONE_REFERENCE);
	rows_header(&again_once_read, LINEAR_ARGB, base + 48 * K, 64, 64, TEXTURE_ONE_REFERENCE);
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
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
	again_draw(NULL, 0, 0, 0xff00ff00, 140, 20, 0.25f);
	begin_pixel_count(g_device);
	again_draw(NULL, 0, 0, 0xffff0000, 160, 20, 0.75f);
	D3DDevice_EndVisibilityTest(n % 3);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
}

/* The places where a frame is looked at, and the color that each has to have there. The last one shows the target drawn once,
   and counts only while that is known. */
enum { AGAIN_PLACES = 8, AGAIN_ONCE = AGAIN_PLACES - 1 };
struct again_look
{
	struct { int x, y; DWORD wanted; } places[AGAIN_PLACES];
};

static again_look again_look_of(int n)
{
	return {{
		{40, 30, 0x3366cc}, {40, 50, 0xcc6633}, {100, 40, again_mark(n) & 0xffffff},
		{150, 40, 0x00ff00}, {170, 40, 0x00ff00}, {190, 40, 0xff0000},
		{300, 300, again_ground(n) & 0xffffff}, {260, 40, 0x5577aa}}};
}

/* Whether the picture read back is frame N's. ONCE is above 0 while the target drawn once is known. */
static bool again_right(int n, int once)
{
	again_look const look = again_look_of(n);
	for (int i = 0; i < (once > 0 ? AGAIN_PLACES : AGAIN_ONCE); i++)
		if (again_pixel(look.places[i].x, look.places[i].y) != look.places[i].wanted)
			return false;
	return true;
}

/* Reports a frame whose picture is wrong. It prints each color and its reference value,
   including the last place even when the test skips that check. */
static void again_tell(int n)
{
	again_look const look = again_look_of(n);
	printf("note frame %d:", n);
	for (auto const &place : look.places)
		printf(" %06lx (%06lx)", again_pixel(place.x, place.y), place.wanted);
	printf("\n");
}

/* Returns 1 if frame n has the wrong visibility count, or 0 if the count is
   acceptable. The caller normally reads the result two frames later, as the game does.
   After a jump to the final frame, the slot can hold an older result.
   Bit n of unknown marks an early frame that loses its device. A zero count
   is acceptable there because no previous count may be available. */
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

/* Tests drawing and visibility counts through device loss and recovery.
   The test skips readback for frame numbers 3, 7, 11 and so on. It calls Swap on every frame it draws.
   The test also skips the picture check for any frame that loses a device.
   When the test starts with Vulkan, it checks the expected number of losses (LOSSES)
   and reopenings (OPENED) and the final backend state (ON).
   It waits REST milliseconds per frame while the device is marked lost or another card is in use. */
static void again_part(int losses, int opened, int on, int rest)
{
	enum { FRAMES = 40, MOST = 1200 };
	unsigned long counts[LOSS_COUNT_SIZE], last = 0;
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
		/* With REST set, leave 13 more frames after frame n while waiting for the devices
		   to reopen. Stop adjusting the frame count when it reaches MOST. */
		if (rest && !from_software && (int)counts[REOPEN_SUCCESSES] < opened && frames < MOST)
			frames = n + 14;
		if (rest && (port_vulkan_lost() || port_vulkan_on_other_card()))
			Sleep(rest);
		if (counts[DEVICE_LOSSES] != last)
		{
			last = counts[DEVICE_LOSSES];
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
		if (!again_right(n, once))
		{
			wrong++;
			if (wrong == 1)
				again_tell(n);
		}
		/* Count picture checks once the expected devices reopen. After 13 checks,
		   jump to the final frame if the expected number of losses also matches. */
		if (opened && (int)counts[REOPEN_SUCCESSES] >= opened && ++late > 12 && n < frames - 1 &&
			losses == (int)counts[DEVICE_LOSSES])
			n = frames - 2;
	}
	port_vulkan_loss_counts(counts);
	printf("note again: %d frames read, %d of them by the software path, %d with a loss; %lu lost, %lu opened again, %lu "
		"tries failed; %d counts wrong\n", looked, software, skipped,
		counts[DEVICE_LOSSES], counts[REOPEN_SUCCESSES], counts[REOPEN_FAILURES], wrong_counts);
	TEST_CHECK("again", "every frame but those a device was lost in is right", looked > 10 && wrong == 0);
	TEST_CHECK("again", "a visibility test whose device was lost has the count known last", wrong_counts == 0);
	TEST_CHECK("again", "the devices lost, those opened again, and the backend at the end", from_software ||
		((int)counts[DEVICE_LOSSES] == losses && (int)counts[REOPEN_SUCCESSES] == opened && port_vulkan_on() == on));
	TEST_CHECK("again", "each frame a device was lost in is kept from the window and the frame file, and no other",
		port_frames_kept_back() == counts[DEVICE_LOSSES]);
}

/* ---- stop ---- */

/* the game's count of blanks (render_device_count_vblanks, main_vblank_callback's) */
static volatile long blanks_given;
static void __cdecl count_blank(D3DVBLANKDATA *)
{
	blanks_given++;
}

/* Return the number of whole vertical blanks at the test device's 60 Hz refresh rate. */
static constexpr DWORD blanks_in(DWORD milliseconds)
{
	return milliseconds * 60 / 1000;
}

static_assert(blanks_in(0) == 0 && blanks_in(999) == 59 && blanks_in(1000) == 60, "Count only whole blanks");

/* Draw a solid rectangle for the stop and counter wrap tests. */
static inline __attribute__((always_inline)) void draw_solid_rect(float left, float top, float right, float bottom, DWORD color)
{
	float const xs[4] = { left, right, right, left }, ys[4] = { top, top, bottom, bottom };
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int k = 0; k < 4; k++)
	{
		D3DDevice_SetVertexDataColor(TEST_COLOR_INPUT, color);
		send_position(D3DVSDE_VERTEX, xs[k], ys[k]);
	}
	D3DDevice_End();
}

/* Draw a rectangle in the given color. A nonzero pipeline_variant changes the pixel
   program so the backend has to create a pipeline for this draw. */
static void stop_draw(DWORD color, DWORD pipeline_variant)
{
	show_register(&g_def, 0, VERTEX_COLOR_REGISTER);
	g_def.PSFinalCombinerInputsEFG = ((ALPHA_INPUT | VERTEX_COLOR_REGISTER) << 8) + pipeline_variant;
	D3DDevice_SetPixelShaderProgram(&g_def);
	draw_solid_rect(10, 10, 60, 60, color);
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
	bool const make_pipeline = what[0] == 'm' && !marks;   /* "make", also any other m word except "marks" */
	int const frames = fence ? 3 : 1;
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
	for (int i = 0; i < frames; i++)
	{
		if (fence && i)
			D3DDevice_Swap(0);
		stop_draw(0xff405060 + i, make_pipeline);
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
		&& stopped <= frames * MOST + SPARE
		&& after.held - before.held >= blanks_in(took) - frames * MOST - SPARE);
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
	long const expected = blanks_in(took);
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
		"its own quarter of a second", again <= SPARE && outside >= expected - SPARE
		&& outside <= expected + SPARE && next >= MOST - SPARE
		&& next <= MOST + SPARE);
}

/* ---- slept ---- */

/* Checks that the game skips missed vertical blanks and resumes at its usual
   rate. After the program prints "ready", watch_tests.py stops it for several
   seconds and resumes it. The steady clock keeps running, as it does while
   a Windows PC sleeps. */
static void slept_part(void)
{
	enum { MAX_BURST = 15, SPARE = 10 };
	struct port_stop_counts before, after;
	long from, second, burst;
	DWORD began, took;
	D3DDevice_SetVerticalBlankCallback(count_blank);
	D3DDevice_Swap(0);
	Sleep(300);
	port_stop_counts_get(&before);
	printf("ready\n");
	fflush(NULL);
	/* Wait for the stop for at most 1200 blanks, 20 seconds. The blanks are read every few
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
	long const expected = blanks_in(took);
	port_stop_counts_get(&after);
	printf("note slept: at most %ld blanks at once, %ld in the %lu ms after the stop, %lu stops seen\n", burst, second,
		took, after.sleeps - before.sleeps);
	TEST_CHECK("slept", "a program stopped for seconds gets none of the blanks missed, and then one after another",
		after.sleeps == before.sleeps + 1 && burst <= MAX_BURST &&
		second >= expected - SPARE && second <= expected + SPARE);
}

/* ---- days ---- */

extern "C" unsigned int __cdecl alarm(unsigned int seconds);
static volatile long blanks_so_far;
static void __cdecl days_blank(D3DVBLANKDATA *data) { blanks_so_far = (long)data->port_vblanks; }

/* Clear and present ten frames at the pace set by days_part. */
static inline __attribute__((always_inline)) void present_ten_frames(void)
{
	for (int i = 0; i < 10; i++)
	{
		clear_all(0xff102030);
		D3DDevice_Swap(0);
	}
}

/* Checks frame timing when the vertical blank counter wraps and visibility results
   when the submission counter wraps. BEFORE is the number of blanks until the first wrap. */
static void days_part(long before)
{
	enum { FRAMES = 160, LAYERS = 24, TESTS = 4 };
	/* Bound the wait in case a present mistakes the wrap for a future blank. */
	alarm(90);
	D3DDevice_SetVerticalBlankCallback(days_blank);
	/* the pace of the game's frames: a blank each, a late one shown at once */
	D3DPRESENT_PARAMETERS parameters = present_parameters(WIDTH, HEIGHT);
	parameters.FullScreen_PresentationInterval = 1 | D3DPRESENT_INTERVAL_IMMEDIATE;
	D3DDevice_Reset(&parameters);
	present_ten_frames();
	Sleep(20);
	long const begun = blanks_so_far;
	/* one frame that takes until the count has come round */
	while (blanks_so_far < before + 30)
		Sleep(20);
	DWORD const from = GetTickCount();
	present_ten_frames();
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
		begin_pixel_count(g_device);
		/* (the frames' tests differ, so an older count shows) */
		int const width = 64 * (1 + i % 7);
		for (int layer = 0; layer < LAYERS; layer++)
			draw_solid_rect(0, 0, width, HEIGHT, 0xff000000 + layer);
		D3DDevice_EndVisibilityTest(i % TESTS);
		D3DDevice_Swap(0);
		UINT pixels = 0;
		ULONGLONG timestamp;
		if (D3DDevice_GetVisibilityTestResult(i % TESTS, &pixels, &timestamp) != S_OK
			|| pixels != (UINT)(width * HEIGHT * LAYERS))
		{
			wrong++;
			if (wrong == 1)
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

enum target_kind { COLOR_ROWS, COLOR_SWIZZLED, DEPTH_ROWS, SHADOW_ROWS };
struct place { DWORD at, w, h; target_kind kind; char const *name; };
static place const targets[] = {
	{ 0, 128, 96, COLOR_ROWS, "rows0" },
	{ 48 * K, 128, 96, COLOR_ROWS, "rows1" },
	{ 16 * K, 64, 64, COLOR_ROWS, "inside0" },
	{ 64 * K, 256, 64, COLOR_ROWS, "over1" },
	{ 128 * K, 64, 64, COLOR_SWIZZLED, "level0" },
	{ 144 * K, 32, 32, COLOR_SWIZZLED, "level1" },
	{ 160 * K, 64, 64, COLOR_SWIZZLED, "face0" },
	{ 176 * K, 64, 64, COLOR_SWIZZLED, "face1" },
	{ 224 * K, 64, 64, COLOR_SWIZZLED, "face4" },
	{ 448 * K, 128, 96, COLOR_ROWS, "overdepth1" },
	{ 320 * K, 256, 128, DEPTH_ROWS, "depth0" },
	{ 448 * K, 128, 96, SHADOW_ROWS, "depth1" },
	{ 496 * K, 128, 96, SHADOW_ROWS, "depth2" } };
enum { COLORS = 10, DEPTHS = 3, SHARED = 560 * K };
static D3DSurface surfaces[COLORS + DEPTHS];
static D3DTexture words[COLORS + DEPTHS], shadows[DEPTHS], tall, strip, chain, cube;

static DWORD bytes_of(int i) { return targets[i].w * targets[i].h * 4; }
static bool meet(DWORD a, DWORD an, DWORD b, DWORD bn) { return a < b + bn && b < a + an; }

struct readable_texture { D3DTexture *texture; DWORD at, bytes, mode; float u, v; int shadow; };
static readable_texture reads[COLORS + DEPTHS + DEPTHS + 8];
static int read_count;
static void add_read(D3DTexture *t, DWORD at, DWORD bytes, DWORD mode, float u, float v, int shadow)
{
	readable_texture r = { t, at, bytes, mode, u, v, shadow };
	reads[read_count++] = r;
}

/* Checksum the target's 32-bit words in memory order, including swizzled surfaces. */
static DWORD hash_target(int i)
{
	return checksum(&surfaces[i], targets[i].w, targets[i].h);
}

/* This multiplier spreads low bits across the color channels. Being odd, it keeps distinct 32-bit inputs distinct. */
static DWORD const WORD_MULTIPLIER = 2654435761u;

/* Return the next mixed word for a pixel or a draw color. */
static inline __attribute__((always_inline)) DWORD random_word(void)
{
	return next() * WORD_MULTIPLIER;
}

/* Build the surfaces and textures for the random draws in one block of memory.
   Fill the block with random words. Some surfaces overlap, and textures can
   read the same bytes as color or depth. */
static void make_work(void)
{
	BYTE *block = (BYTE *)port_video_alloc(SHARED, PORT_VIDEO_PAGE);
	DWORD base = port_video_physical(block);
	for (DWORD i = 0; i < SHARED / 4; i++)
		((DWORD *)block)[i] = random_word();
	for (int i = 0; i < COLORS + DEPTHS; i++)
	{
		place const *t = &targets[i];
		if (t->kind == COLOR_SWIZZLED)
		{
			swizzled_header(&surfaces[i], base + t->at, t->w, t->h, 1, 0, SURFACE_ONE_REFERENCE);
			continue;
		}
		DWORD const format = t->kind == COLOR_ROWS ? LINEAR_ARGB :
			t->kind == DEPTH_ROWS ? D3DFMT_D24S8 : PORT_SHADOW_FORMAT;
		rows_header(&surfaces[i], format, base + t->at, t->w, t->h, SURFACE_ONE_REFERENCE);
		rows_header(&words[i], next() >> 8 & 1 ? LINEAR_ARGB : LINEAR_XRGB, base + t->at, t->w, t->h, TEXTURE_ONE_REFERENCE);
		add_read(&words[i], t->at, bytes_of(i), MODE_FLAT, (float)t->w, (float)t->h, 0);
		if (t->kind != COLOR_ROWS)
		{
			rows_header(&shadows[i - COLORS], PORT_SHADOW_FORMAT, base + t->at, t->w, t->h, TEXTURE_ONE_REFERENCE);
			add_read(&shadows[i - COLORS], t->at, bytes_of(i), MODE_VOLUME, (float)t->w, (float)t->h, 1);
		}
	}
	rows_header(&tall, LINEAR_ARGB, base, 128, 192, TEXTURE_ONE_REFERENCE);
	rows_header(&strip, LINEAR_ARGB, base + 16 * K, 128, 32, TEXTURE_ONE_REFERENCE);
	swizzled_header(&chain, base + 128 * K, 64, 64, 4, 0, TEXTURE_ONE_REFERENCE);
	swizzled_header(&cube, base + 160 * K, 64, 64, 1, PORT_FORMAT_CUBEMAP, TEXTURE_ONE_REFERENCE);
	add_read(&tall, 0, 96 * K, MODE_FLAT, 128, 192, 0);
	add_read(&strip, 16 * K, 16 * K, MODE_FLAT, 128, 32, 0);
	add_read(&chain, 128 * K, 22 * K, MODE_FLAT, 1, 1, 0);
	add_read(&cube, 160 * K, 96 * K, MODE_CUBE, 1, 1, 0);
}

/* the targets set now: a color target's number, and a depth buffer's, -1 for none */
static int work_color, work_depth = -1;

static void work_targets(void)
{
	work_color = (next() >> 7) % COLORS;
	work_depth = (next() >> 7) % (DEPTHS + 1) - 1;
	if (work_depth >= 0)
	{
		place const &color_target = targets[work_color], &depth = targets[COLORS + work_depth];
		if (depth.w < color_target.w || depth.h < color_target.h ||
			meet(color_target.at, bytes_of(work_color), depth.at, bytes_of(COLORS + work_depth)))
			work_depth = -1;
	}
	D3DDevice_SetRenderTarget(&surfaces[work_color], work_depth < 0 ? NULL : &surfaces[COLORS + work_depth]);
}

static void work_clear(void)
{
	DWORD tw = targets[work_color].w, th = targets[work_color].h;
	struct { long x1, y1, x2, y2; } rect;
	/* Choose depth and stencil independently when available. Clear color three times out of four. */
	DWORD const flags = (work_depth >= 0 ? (next() >> 9) & (CLEAR_DEPTH | CLEAR_STENCIL) : 0) |
		((next() >> 9 & 3) ? CLEAR_COLOR : 0);
	int const with_rect = next() >> 9 & 1;
	set_viewport(0, 0, tw, th);
	rect.x1 = (next() >> 9) % tw;
	rect.x2 = rect.x1 + 1 + (next() >> 9) % (tw - rect.x1);
	rect.y1 = (next() >> 9) % th;
	rect.y2 = rect.y1 + 1 + (next() >> 9) % (th - rect.y1);
	DWORD color = random_word();
	float z = (float)(next() >> 24) / 255.0f;
	if (flags)
		D3DDevice_Clear(with_rect, with_rect ? &rect : NULL, flags, color, z, next() >> 9 & 255);
}

/* a texture that lies in neither of the targets, by its number; -1 where eight tries find none */
static int work_read(void)
{
	for (int tries = 0; tries < 8; tries++)
	{
		int r = (next() >> 7) % read_count;
		if (!meet(reads[r].at, reads[r].bytes, targets[work_color].at, bytes_of(work_color)) &&
			!(work_depth >= 0 && meet(reads[r].at, reads[r].bytes, targets[COLORS + work_depth].at, bytes_of(COLORS + work_depth))))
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
		{
			/* Exercise both projected modes for shadows, 2D on stage 0 and 3D on stage 1. */
			DWORD const mode = reads[r].mode;
			modes |= (mode == MODE_VOLUME && s == 0 ? MODE_FLAT : mode) << (TEXTURE_MODE_BITS * s);
		}
		DWORD const filter = D3DTEXF_POINT + (next() >> 9 & 1);
		DWORD const mip = r >= 0 && reads[r].texture == &chain ? D3DTEXF_POINT + (next() >> 9 & 1) : D3DTEXF_NONE;
		set_sampler_filters(s, filter, mip, D3DTADDRESS_CLAMP, D3DTADDRESS_CLAMP);
	}
	memset(&g_def, 0, sizeof(g_def));
	g_def.PSTextureModes = modes;
	g_def.PSCombinerCount = FINAL_COMBINER_ONLY;
	DWORD const first = read[0] >= 0 ? FIRST_TEXTURE_REGISTER : VERTEX_COLOR_REGISTER;
	DWORD const second = read[1] >= 0 ? SECOND_TEXTURE_REGISTER : 0;
	DWORD const alpha = read[0] >= 0 && (next() >> 9 & 1) ? FIRST_TEXTURE_REGISTER : VERTEX_COLOR_REGISTER;
	g_def.PSFinalCombinerInputsABCD = combiner_inputs(first, VERTEX_COLOR_REGISTER, 0, second);
	g_def.PSFinalCombinerInputsEFG = (ALPHA_INPUT | alpha) << 8;
	D3DDevice_SetPixelShaderProgram(&g_def);
}

static void work_states(void)
{
	enum { WRITE_RGB_CHANNELS = 0x00010101, WRITE_ALPHA_CHANNEL = 0x01000000 };
	/* Give ONE twice the weight of each other blend factor. */
	static DWORD const factors[] = {
		PORT_BLEND_ZERO, D3DBLEND_ONE, D3DBLEND_ONE, PORT_BLEND_SRC_COLOR, D3DBLEND_SRCALPHA,
		D3DBLEND_INVSRCALPHA, PORT_BLEND_DEST_ALPHA, PORT_BLEND_DEST_COLOR, PORT_BLEND_INV_DEST_COLOR, D3DBLEND_CONSTANTCOLOR
	};
	enum { FACTOR_COUNT = sizeof(factors) / sizeof(factors[0]) };
	/* The comparisons follow one another. A shadow test that always passes compares nothing, so it is left out. */
	enum
	{
		COMPARISONS = D3DCMP_ALWAYS - PORT_SHADER_COMPARE_LESS + 1,
		SHADOW_COMPARISONS = D3DCMP_GREATEREQUAL - PORT_SHADER_COMPARE_LESS + 1
	};
	D3DDevice_SetRenderState(D3DRS_SHADOWFUNC, PORT_SHADER_COMPARE_LESS + (next() >> 9) % SHADOW_COMPARISONS);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, next() >> 9 & 1);
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, factors[(next() >> 9) % FACTOR_COUNT]);
	D3DDevice_SetRenderState(D3DRS_DESTBLEND, factors[(next() >> 9) % FACTOR_COUNT]);
	D3DDevice_SetRenderState(D3DRS_BLENDCOLOR, next());
	DWORD const channels = (next() >> 9 & 3) ? WRITE_ALL :
		(next() >> 9 & 1) ? WRITE_RGB_CHANNELS : WRITE_ALPHA_CHANNEL;
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, channels);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, next() >> 9 & 1);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, PORT_SHADER_COMPARE_LESS + (next() >> 9) % COMPARISONS);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, next() >> 9 & 1);
	D3DDevice_SetRenderState(D3DRS_STENCILENABLE, !(next() >> 9 & 3));
	D3DDevice_SetRenderState(D3DRS_STENCILFUNC, PORT_SHADER_COMPARE_LESS + (next() >> 9) % COMPARISONS);
	D3DDevice_SetRenderState(D3DRS_STENCILREF, next() >> 9 & 255);
	D3DDevice_SetRenderState(D3DRS_STENCILPASS, next() >> 9 & 1 ? D3DSTENCILOP_REPLACE : D3DSTENCILOP_KEEP);
}

/* Draws a rectangle at a random position in the target. For a cube map, turn selects
   a fixed z coordinate of -1, 0 or 1 while x and y vary across the rectangle. */
static void work_quad(int const read[2], int turn)
{
	DWORD tw = targets[work_color].w, th = targets[work_color].h;
	float x0 = (float)((next() >> 9) % tw), y0 = (float)((next() >> 9) % th), z = (float)(next() >> 20) / 4095.0f;
	float x1 = x0 + 1 + (next() >> 9) % tw, y1 = y0 + 1 + (next() >> 9) % th;
	float const xs[4] = { x0, x1, x1, x0 }, ys[4] = { y0, y0, y1, y1 };
	DWORD color = random_word();
	float compare = (float)(next() >> 8);
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
	{
		float u = i == 1 || i == 2 ? 1.0f : 0.0f, v = i >= 2 ? 1.0f : 0.0f;
		for (int s = 0; s < 2; s++)
		{
			int r = read[s];
			if (r >= 0 && reads[r].mode == MODE_CUBE)
				D3DDevice_SetVertexData4f(TWO_TEXTURES_FIRST_INPUT + s, u * 2 - 1, v * 2 - 1, (float)(turn % 3 - 1), 1.0f);
			else if (r >= 0)
				D3DDevice_SetVertexData4f(TWO_TEXTURES_FIRST_INPUT + s, u * reads[r].u, v * reads[r].v, reads[r].shadow ? compare : 0.0f, 1.0f);
		}
		D3DDevice_SetVertexDataColor(TEST_COLOR_INPUT, color);
		send_position(D3DVSDE_VERTEX, xs[i], ys[i], z);
	}
	D3DDevice_End();
}

/* up to three rectangles, at times under a visibility test whose count is printed */
static void work_draw(int op)
{
	int read[2];
	read[0] = work_read();
	read[1] = work_read();
	set_viewport(0, 0, targets[work_color].w, targets[work_color].h);
	work_program(read);
	work_states();
	int quads = 1 + (next() >> 9) % 3, counted = !(next() >> 9 & 3);
	if (counted)
		begin_pixel_count(g_device);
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
	int const i = (next() >> 7) % (COLORS + DEPTHS);
	int const word_count = bytes_of(i) / sizeof(DWORD);
	int const from = (next() >> 7) % word_count;
	int const count = 1 + (next() >> 7) % (word_count - from);
	D3DLOCKED_RECT r;
	D3DSurface_LockRect(&surfaces[i], &r, NULL, 0);
	for (int k = 0; k < count; k++)
		((DWORD *)r.pBits)[from + k] = random_word();
	D3DSurface_UnlockRect(&surfaces[i]);
}

static void work_sums(int op)
{
	DWORD h[COLORS + DEPTHS];
	for (int i = 0; i < COLORS + DEPTHS; i++)
		h[i] = hash_target(i);
	printf("hash %d all", op);
	for (int i = 0; i < COLORS + DEPTHS; i++)
		printf(" %s:%08lx", targets[i].name, (unsigned long)h[i]);
	printf("\n");
}

/* Runs a random sequence of operations on targets that share memory.
   It switches targets, clears them, draws with textures from earlier draws,
   reads or writes through locks, and presents frames. In watch_tests.py,
   check_watch_work compares the hash lines with the headless run for the
   same seed when that run exists. */
static void work_part(DWORD first_seed, int ops)
{
	/* Each weight extends the preceding range. Keep this order so a seed replays the same work. */
	enum
	{
		WORK_TARGETS_END = 7,
		WORK_CLEAR_END = WORK_TARGETS_END + 3,
		WORK_DRAW_END = WORK_CLEAR_END + 14,
		WORK_READ_END = WORK_DRAW_END + 3,
		WORK_WRITE_END = WORK_READ_END + 3,
		WORK_CHOICES = WORK_WRITE_END + 2    /* present */
	};
	enum { WORK_SUM_INTERVAL = 40 };
	seed = first_seed * WORD_MULTIPLIER | 1;
	make_work();
	D3DDevice_SetRenderTarget(&surfaces[0], NULL);
	for (int op = 0; op < ops; op++)
	{
		int const work_choice = (next() >> 7) % WORK_CHOICES;
		if (work_choice < WORK_TARGETS_END)
		{
			work_targets();
			continue;
		}
		if (work_choice < WORK_CLEAR_END)
			work_clear();
		else if (work_choice < WORK_DRAW_END)
			work_draw(op);
		else if (work_choice < WORK_READ_END)
		{
			int i = (next() >> 7) % (COLORS + DEPTHS);
			printf("hash %d lock %s %08lx\n", op, targets[i].name, (unsigned long)hash_target(i));
		}
		else if (work_choice < WORK_WRITE_END)
			work_write();
		else
			D3DDevice_Swap(0);
		if (op == ops - 1 || (op + 1) % WORK_SUM_INTERVAL == 0)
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
		unsigned long counts[PORT_BACKEND_COUNTS];
		port_backend_counts(counts);
		if (port_vulkan_checking())
			printf("frames checked %lu, different %lu\n",
				counts[PORT_BACKEND_FRAMES_CHECKED], counts[PORT_BACKEND_FRAMES_DIFFERENT]);
	}
	printf("done %d\n", test_failures);
	return test_end();
}
