/* port/graphics/own_test.cpp
   Test whether Vulkan prepares the pipelines for the game's own passes
   before their first draw (graphics_own.c, port_vk_own_begin in
   vulkan/level_shapes.h). The game's own code draws these passes, and no
   material of a level names them. A shape is the set of draw states that
   determines the shader and pipeline.

   Start at main. keep_pass saves a pass, pass_draw draws one and draw_all
   draws them all. every_redrawn_pass_keeps_its_picture runs the rounds of
   draws whose counts are listed below.

   Save each pass's states and draw a rectangle with them. shape_tests.py
   compares the pixels with the software path's and checks when Vulkan
   makes each pipeline, with and without a list from an earlier run.

     own RANK [few | turn]

   Include passes up to RANK. Rank 0 covers the usual passes that most
   levels or the menus draw. Rank 1 adds passes that few levels draw
   or that are known from the code alone.
   The output gives these counts in order.

     pass   Pass number, picture checksum, attempts to make pipelines at this draw.
     own    Passes, shapes added to the list, made ahead, used by a draw,
            attempts to make pipelines at draws.
     again  Passes used in levels, unused pipelines released before the
            first draws, used pipelines released after them, attempts to
            make pipelines at the second draws (after a level loads) and at the third.
     still  Attempts to make pipelines at draws after another level loads while the
            previous level's pipelines are still available.

   Between rounds of draws, present enough frames for unused pipelines
   to be released. "few" skips the extra draws in those frames.
   "turn" skips the pass draws and reports how far the earlier run's list
   has progressed when the game's own shapes are ready or the wait ends.
   Its four counts are passes, shapes made for them, shapes on the file's
   list and shapes made from that list. */
#include "test_drawing.h"

enum { WIDTH = 640, HEIGHT = 480, MOST = 256, SIDE = 60 };

typedef struct port_level_pass level_pass;

/* The game's pointers to a loaded level, which graphics_level.c names weakly.
   load_empty_level points them at a level without materials. */
struct s_tag_instance;
struct s_structure_bsp_tag;
struct s_loaded_scenario;
s_tag_instance *g_tag_instances;
s_structure_bsp_tag *g_loaded_level_section;
s_loaded_scenario *g_scenario;

static void *g_device;
static D3DSurface *back, *depth;
static DWORD g_pixels[WIDTH * HEIGHT], g_depth_words[WIDTH * HEIGHT];

/* ---- the passes, as the table sets them ---- */

static DWORD const states[] = {
	D3DRS_COLORWRITEENABLE, D3DRS_ALPHABLENDENABLE, D3DRS_SRCBLEND, D3DRS_DESTBLEND, D3DRS_BLENDOP, D3DRS_ZENABLE, D3DRS_ZFUNC,
	D3DRS_ZWRITEENABLE, D3DRS_SOLIDOFFSETENABLE, D3DRS_FOGENABLE, D3DRS_STIPPLEENABLE, D3DRS_ALPHATESTENABLE, D3DRS_ALPHAFUNC,
	D3DRS_STENCILENABLE, D3DRS_STENCILFAIL, D3DRS_STENCILZFAIL, D3DRS_STENCILPASS, D3DRS_STENCILFUNC, D3DRS_STENCILMASK,
	D3DRS_STENCILWRITEMASK };
static DWORD const kept_stage_states[] = {
	D3DTSS_ADDRESSU, D3DTSS_ADDRESSV, D3DTSS_ADDRESSW, D3DTSS_MAGFILTER, D3DTSS_MINFILTER, D3DTSS_MIPFILTER, D3DTSS_MIPMAPLODBIAS,
	D3DTSS_MAXMIPLEVEL, D3DTSS_COLORSIGN, D3DTSS_ALPHAKILL, D3DTSS_BORDERCOLOR };
enum { STATES = sizeof(states) / sizeof(states[0]), STAGE_STATES = sizeof(kept_stage_states) / sizeof(kept_stage_states[0]) };

struct kept
{
	level_pass told;
	D3DPIXELSHADERDEF program;
	DWORD render[STATES], stage[4][STAGE_STATES], format[4], size[4];
};
static kept passes[MOST];
static int pass_count;

/* Save the state port_own_passes sets for this pass. Return 0 to stop when the table is full. */
static int __cdecl keep_pass(level_pass const *told, void *)
{
	if (pass_count == MOST)
		return 0;
	kept &k = passes[pass_count];
	D3DBaseTexture *textures[4];
	memset(&k, 0, sizeof(k));
	k.told = *told;
	port_level_state_of(&k.program, textures);
	for (int i = 0; i < STATES; i++)
		k.render[i] = D3D__RenderState[states[i]];
	for (int s = 0; s < 4; s++)
	{
		for (int i = 0; i < STAGE_STATES; i++)
			k.stage[s][i] = D3D__TextureState[s][kept_stage_states[i]];
		k.format[s] = textures[s] ? ((D3DPixelContainer *)textures[s])->Format : 0;
		k.size[s] = textures[s] ? ((D3DPixelContainer *)textures[s])->Size : 0;
	}
	pass_count++;
	return 1;
}

/* ---- the pictures the stages read ---- */

/* The kinds of picture. The first three stand for surfaces the game draws into. The WORDS
   ones are linear textures from the game's memory, WORDS_FOUR with four bits a channel.
   The bitmaps are swizzled. SURFACE and WORDS have sides of SIDE texels, which is not a
   power of two. The sides of all the others are powers of two. */
enum { SURFACE, SURFACE_SQUARE, SURFACE_SWIZZLED, WORDS, WORDS_SQUARE, WORDS_FOUR, BITMAP, BITMAP_565, BITMAP_4444, BITMAP_1555,
	PICTURES };
static D3DTexture linear[PICTURES], *swizzled_picture[PICTURES];
static D3DSurface targets[PICTURES], *level;   /* (level: SURFACE_SWIZZLED's surface) */
/* formats that graphics_setup.h has no name for: 16-bit words of a bitmap, and words in rows */
enum { FORMAT_1555 = 0x02, FORMAT_4444 = 0x04, FORMAT_565 = 0x05, FORMAT_ROWS_4444 = 0x1d };

static D3DBaseTexture *picture(int which)
{
	return (D3DBaseTexture *)(swizzled_picture[which] ? swizzled_picture[which] : &linear[which]);
}

/* Match the stage's texture header to a test picture. A zero size means
   swizzled. Otherwise the low 12 bits hold the width minus one. */
static int picture_of(kept const &k, int stage)
{
	bool const drawn = (k.told.surfaces >> stage & 1) != 0, side_is_64 = (k.size[stage] & 0xfff) == 63;
	DWORD const format = k.format[stage] >> 8 & 0xff;
	if (!k.size[stage])
	{
		if (drawn)
			return SURFACE_SWIZZLED;
		switch (format)
		{
		case FORMAT_565: return BITMAP_565;
		case FORMAT_4444: return BITMAP_4444;
		case FORMAT_1555: return BITMAP_1555;
		default: return BITMAP;
		}
	}
	if (format == FORMAT_ROWS_4444)
		return WORDS_FOUR;
	if (drawn)
		return side_is_64 ? SURFACE_SQUARE : SURFACE;
	return side_is_64 ? WORDS_SQUARE : WORDS;
}

/* ---- drawing ---- */

/* Loads the test's vertex program for rectangles drawn in pixel coordinates.
   It sends each corner's color to both the color and specular outputs and
   each stage's texture coordinates to its own output. */
static void use_own_program(void)
{
	static own_move const moves[5] = { { 2, 9 }, { 3, 10 }, { 4, 11 }, { 5, 12 }, { 9, 4 } };
	float constants[48];
	load_own_program(moves, 5);
	memset(constants, 0, sizeof(constants));
	constants[40] = 1.0f;
	constants[41] = 1.0f;
	constants[42] = DEPTH_STEPS;
	constants[44] = 0.5f;
	constants[45] = 0.5f;
	D3DDevice_SetVertexShaderConstant(-96, constants, 12);
}

/* Draw a rectangle at (x, y) in the target. Each stage's texture
   coordinates run from 0 to sides[s]. Use 1 for a swizzled picture
   and the side length in texels for a linear picture. */
static void rectangle(float x, float y, float width, float height, float const sides[4], DWORD const colors[4])
{
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
	{
		int const right = i == 1 || i == 2, low = i >= 2;
		for (int s = 0; s < 4; s++)
			D3DDevice_SetVertexData4f(2 + s, right ? sides[s] : 0.0f, low ? sides[s] : 0.0f, 0.0f, 1.0f);
		D3DDevice_SetVertexDataColor(9, colors[i]);
		D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, x + (right ? width : 0.0f), y + (low ? height : 0.0f), 0.5f, 1.0f);
	}
	D3DDevice_End();
}

static void plain_states(void)
{
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	D3DDevice_SetPixelShader(0);
	for (int s = 0; s < 4; s++)
		D3DDevice_SetTexture(s, NULL);
}

static void colours(float x, float y, float width, float height, DWORD turn)
{
	static float const none[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	DWORD const colors[4] = { 0xff4060a0 ^ turn, 0x80e0c020 ^ turn, 0x20109060 ^ turn, 0xc0f0f0f0 ^ turn };
	plain_states();
	rectangle(x, y, width, height, none, colors);
}

/* a picture in rows over memory of its own */
static void linear_picture(int which, DWORD format, DWORD side)
{
	DWORD const pitch = 256;
	DWORD const PHYSICAL_ADDRESS_MASK = 0x0fffffffu;
	DWORD *block = (DWORD *)port_video_alloc(pitch * side, PORT_VIDEO_PAGE);
	D3DTexture &t = linear[which];
	for (DWORD i = 0; i < pitch / 4 * side; i++)
		block[i] = i * 2654435761u ^ which * 0x01234567u;
	memset(&t, 0, sizeof(t));
	t.Common = PORT_COMMON_TYPE_TEXTURE | 1;
	t.Data = port_video_physical(block) & PHYSICAL_ADDRESS_MASK;
	t.Format = PORT_FORMAT_BASE | (2 << 4) | (format << 8) | (1 << 16);   /* 2D, one level */
	t.Size = (pitch / 64 - 1) << 24 | (side - 1) << 12 | (side - 1);
	if (which == SURFACE || which == SURFACE_SQUARE)
	{
		targets[which] = *back;
		targets[which].Data = t.Data;
		targets[which].Format = t.Format;
		targets[which].Size = t.Size;
		targets[which].Parent = NULL;
	}
}

/* Fill all six levels of a 32 by 32 bitmap with a pattern that varies by texel and level. */
static D3DTexture *make_bitmap(D3DFORMAT format)
{
	enum { LEVELS = 6 };
	D3DTexture *bitmap = D3DDevice_CreateTexture2(32, 32, 1, LEVELS, 0, format, D3DRTYPE_TEXTURE);
	for (int i = 0; i < LEVELS; i++)
	{
		D3DLOCKED_RECT r;
		int const texels = (32 >> i) * (32 >> i);
		D3DTexture_LockRect(bitmap, i, &r, NULL, 0);
		if (format == D3DFMT_A8R8G8B8)
			for (int k = 0; k < texels; k++)
				((DWORD *)r.pBits)[k] = (DWORD)(k + 1) * 2246822519u ^ i * 0x00283c50u;
		else
			for (int k = 0; k < texels; k++)
				((WORD *)r.pBits)[k] = (WORD)((DWORD)(k + 1) * 2246822519u >> 16 ^ i * 0x2851u);
		D3DTexture_UnlockRect(bitmap, i);
	}
	return bitmap;
}

static void pictures(void)
{
	linear_picture(SURFACE, LINEAR_ARGB, SIDE);
	linear_picture(SURFACE_SQUARE, LINEAR_ARGB, 64);
	linear_picture(WORDS, LINEAR_ARGB, SIDE);
	linear_picture(WORDS_SQUARE, LINEAR_ARGB, 64);
	linear_picture(WORDS_FOUR, FORMAT_ROWS_4444, 64);
	swizzled_picture[SURFACE_SWIZZLED] = D3DDevice_CreateTexture2(64, 64, 1, 1, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
	level = D3DTexture_GetSurfaceLevel2(swizzled_picture[SURFACE_SWIZZLED], 0);
	swizzled_picture[BITMAP] = make_bitmap(D3DFMT_A8R8G8B8);
	swizzled_picture[BITMAP_565] = make_bitmap((D3DFORMAT)FORMAT_565);
	swizzled_picture[BITMAP_4444] = make_bitmap((D3DFORMAT)FORMAT_4444);
	swizzled_picture[BITMAP_1555] = make_bitmap((D3DFORMAT)FORMAT_1555);
	/* the three the game draws into */
	for (int i = 0; i < 3; i++)
	{
		int const side = i == SURFACE ? SIDE : 64;
		D3DDevice_SetRenderTarget(i == SURFACE_SWIZZLED ? level : &targets[i], NULL);
		set_viewport(0, 0, side, side);
		D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0xff102030, 1.0f, 0);
		colours(0.0f, 0.0f, (float)side, (float)side, i * 0x00301020);
	}
	D3DDevice_SetRenderTarget(back, depth);
	set_viewport(0, 0, WIDTH, HEIGHT);
}

/* whether a pass saves the fog's coverage: it writes blue alone, and the game draws it into the depth buffer's memory */
static bool saves_coverage(kept const &k)
{
	return k.render[0] == 1;
}

/* the depth buffer as the color target over its own memory, for such a pass, or the back buffer again */
static void set_coverage_target(bool on)
{
	static D3DSurface covered;
	memcpy(&covered, depth, sizeof(covered));
	covered.Format = COLOR_SURFACE;
	D3DDevice_SetRenderTarget(on ? &covered : back, depth);
	set_viewport(0, 0, WIDTH, HEIGHT);
}

/* a rectangle with a pass's states, its stages reading the pictures it wants */
static void pass_draw(kept const &k, float x, float y)
{
	static DWORD const colors[4] = { 0xffc08050, 0x9040c0f0, 0x60ffffff, 0xe0208040 };
	D3DPIXELSHADERDEF program = k.program;
	float sides[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	plain_states();
	for (int i = 0; i < STATES; i++)
		D3DDevice_SetRenderState((D3DRENDERSTATETYPE)states[i], k.render[i]);
	D3DDevice_SetRenderState(D3DRS_ALPHAREF, 0x40);
	D3DDevice_SetRenderState(D3DRS_STENCILREF, 1);
	D3DDevice_SetRenderState(D3DRS_BLENDCOLOR, 0x80604020);
	for (int s = 0; s < 4; s++)
	{
		if (!k.format[s])
			continue;
		int const which = picture_of(k, s);
		D3DDevice_SetTexture(s, picture(which));
		for (int i = 0; i < STAGE_STATES; i++)
			D3DDevice_SetTextureStageState(s, (D3DTEXTURESTAGESTATETYPE)kept_stage_states[i], k.stage[s][i]);
		/* Swizzled textures use coordinates from 0 to 1. Linear textures use texels. */
		sides[s] = which == SURFACE_SWIZZLED || which >= BITMAP ? 1.0f :
			which == SURFACE || which == WORDS ? (float)SIDE : 64.0f;
	}

	/* The pass leaves the combiner constants to the draw. Choose values that give visible colours. */
	for (int i = 0; i < 8; i++)
	{
		program.PSConstant0[i] = 0x90a0b0c0u - i * 0x08102018u;
		program.PSConstant1[i] = 0x40302010u + i * 0x10080418u;
	}
	program.PSFinalCombinerConstant0 = 0x80405060;
	program.PSFinalCombinerConstant1 = 0x6090c0f0;
	D3DDevice_SetPixelShaderProgram(&program);
	if (saves_coverage(k))
		set_coverage_target(true);
	rectangle(x, y, 60.0f, 56.0f, sides, colors);
	if (saves_coverage(k))
		set_coverage_target(false);
}

/* Return the number of attempts to make pipelines at draws so far. */
static unsigned long made_at_draws(void)
{
	unsigned long counts[5];
	port_vulkan_shapes_counts(counts);
	return counts[4];
}

enum { ACROSS = 10, DOWN = 8, CELLS = ACROSS * DOWN, CELL_WIDTH = WIDTH / ACROSS, CELL_HEIGHT = HEIGHT / DOWN };

/* Locate the cell for both the draw and its checksum in this frame. */
static inline __attribute__((always_inline)) void cell_origin(int cell, int &left, int &top)
{
	left = cell % ACROSS * CELL_WIDTH;
	top = cell / ACROSS * CELL_HEIGHT;
}

/* Draws every pass in a cell of its own and returns the total number of
   attempts to make pipelines at these draws. For each pass it records the cell's
   checksum in sums (of the depth buffer's words for a pass that saves coverage
   there) and the number of attempts at its draw in made. */
static unsigned long draw_all(DWORD sums[MOST], unsigned long made[MOST])
{
	unsigned long at_draws = 0;
	for (int first = 0; first < pass_count; first += CELLS)
	{
		int const last = first + CELLS < pass_count ? first + CELLS : pass_count;
		D3DDevice_Clear(0, NULL, CLEAR_ALL, 0xff203040, 1.0f, 0);
		colours(0.0f, 0.0f, (float)WIDTH, (float)HEIGHT, 0);
		for (int i = first; i < last; i++)
		{
			unsigned long const before = made_at_draws();
			int x, y;
			cell_origin(i - first, x, y);
			if (saves_coverage(passes[i]))
			{
				/* (each cell starts with stencils of its own, as each has other colors behind it) */
				set_viewport(x, y, CELL_WIDTH, CELL_HEIGHT);
				D3DDevice_Clear(0, NULL, 2, 0, 1.0f, (DWORD)(i - first + 1));
			}
			pass_draw(passes[i], (float)x, (float)y);
			made[i] = made_at_draws() - before;
			at_draws += made[i];
		}
		port_backend_read_back_buffer((unsigned char *)g_pixels, sizeof(g_pixels));
		port_backend_read_depth_buffer((unsigned char *)g_depth_words, sizeof(g_depth_words));
		D3DDevice_Swap(0);
		for (int i = first; i < last; i++)
		{
			DWORD const *drawn = saves_coverage(passes[i]) ? g_depth_words : g_pixels;
			int left, top;
			cell_origin(i - first, left, top);
			DWORD hash = 2166136261u;
			for (int y = top; y < top + CELL_HEIGHT; y++)
				for (int x = left; x < left + CELL_WIDTH; x++)
					hash = (hash ^ drawn[y * WIDTH + x]) * 16777619u;
			sums[i] = hash;
		}
	}
	return at_draws;
}

static int few;

/* Let the passes' pipelines age without using them. Unless "few" is set,
   each frame draws 156 other shapes (13 channel masks and 12 blends).
   These fill the smaller pipeline tables and stay in use, so the passes'
   pipelines are the ones eligible for release. */
static void quiet(int presents)
{
	static DWORD const channel_masks[] = { 0x1, 0x100, 0x101, 0x10000, 0x10001, 0x10100, 0x1000000, 0x1000001, 0x1000100,
		0x1000101, 0x1010000, 0x1010001, 0x1010100 };
	static DWORD const blends[] = { D3DBLEND_ONE, D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA, D3DBLEND_CONSTANTALPHA };
	static float const none[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	static DWORD const colors[4] = { 0xff4060a0, 0x80e0c020, 0x20109060, 0xc0f0f0f0 };
	for (int i = 0; i < presents; i++)
	{
		plain_states();
		D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
		int number = 0;
		/* Only the destination uses the fourth blend factor, constant alpha. */
		for (int source = 0; !few && source < 3; source++)
			for (DWORD destination : blends)
				for (DWORD mask : channel_masks)
				{
					D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, mask);
					D3DDevice_SetRenderState(D3DRS_SRCBLEND, blends[source]);
					D3DDevice_SetRenderState(D3DRS_DESTBLEND, destination);
					rectangle((float)(number * 4), 0.0f, 2.0f, 2.0f, none, colors);
					number++;
				}
		D3DDevice_Swap(0);
		usleep(4000);
	}
}

/* Open the device and prepare the pictures the passes will read.
   At the first clear with a depth buffer, Vulkan starts preparing the passes
   through the rank its settings select, unless preparation is off. */
static bool prepare_device(bool skip_extra_draws)
{
	D3DPRESENT_PARAMETERS parameters = present_parameters(WIDTH, HEIGHT);
	few = skip_extra_draws;
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters, (D3DDevice **)&g_device);
	if (!g_device)
	{
		printf("FAIL own no device\n");
		return false;
	}
	printf("backend %s\n", port_backend_name());
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
	D3DDevice_GetDepthStencilSurface(&depth);
	D3DDevice_SetRenderTarget(back, depth);
	use_own_program();
	set_viewport(0, 0, WIDTH, HEIGHT);
	D3DDevice_Clear(0, NULL, CLEAR_ALL, 0xff000000, 1.0f, 0);
	D3DDevice_Swap(0);
	pictures();
	return true;
}

struct device_states
{
	DWORD render[sizeof(D3D__RenderState) / 4], stages[4][32];
};

/* Save the device's states and collect the passes through the requested rank.
   Return the number of calls to keep_pass, including the call that stops
   collection if the table fills up. */
static int collect_passes(int rank, device_states &before)
{
	memcpy(before.render, D3D__RenderState, sizeof(before.render));
	memcpy(before.stages, D3D__TextureState, sizeof(before.stages));
	return port_own_passes(PORT_OWN_ALWAYS, rank, keep_pass, NULL);
}

/* Check that the callback saved as many passes as the table reported. */
static void every_pass_is_reported(int told)
{
	TEST_CHECK("own", "every pass is told of", told == pass_count && told > 0);
}

/* Check that collecting the passes restored both render and texture states. */
static void device_states_are_unchanged(device_states const &before)
{
	TEST_CHECK("own", "the device's states are as they were", !memcmp(before.render, D3D__RenderState, sizeof(before.render)) &&
		!memcmp(before.stages, D3D__TextureState, sizeof(before.stages)));
}

/* Compare each saved pass with all earlier passes. */
static void no_pass_appears_twice(void)
{
	int duplicates = 0;
	for (int i = 0; i < pass_count; i++)
		for (int k = 0; k < i; k++)
			duplicates += memcmp(&passes[i], &passes[k], sizeof(passes[i])) == 0;
	TEST_CHECK("own", "no pass is in the table twice", duplicates == 0);
}

/* Report how far the file's list has progressed when the game's own shapes are ready or the wait ends. */
static void report_shape_progress(void)
{
	enum { WAIT_MS = 30000, POLL_MS = 5 };
	unsigned long own[3], list[5];
	for (int i = 0; i < WAIT_MS / POLL_MS; i++)
	{
		port_vulkan_own_counts(own);
		if (own[1] == (unsigned long)pass_count)
			break;
		usleep(POLL_MS * 1000);
	}
	port_vulkan_shapes_counts(list);
	printf("turn %d %lu %lu %lu\n", pass_count, own[1], list[0], list[1]);
}

/* Draw the passes for the first time and report each picture's checksum and the pipeline counts. */
static void draw_first_pictures(DWORD sums[MOST], unsigned long made[MOST])
{
	unsigned long own[3];
	unsigned long const at_draws = draw_all(sums, made);
	for (int i = 0; i < pass_count; i++)
		printf("pass %d %08lx %lu\n", i, (unsigned long)sums[i], made[i]);
	port_vulkan_own_counts(own);
	printf("own %d %lu %lu %lu %lu\n", pass_count, own[0], own[1], own[2], at_draws);
}

/* Let port_own_passes count every level pass without saving another copy. */
static int __cdecl count_pass(level_pass const *, void *) { return 1; }

/* Count the passes used in levels and simulate loading a level without materials. */
static int load_empty_level(int rank)
{
	int const levels = port_own_passes(PORT_OWN_LEVELS, rank, count_pass, NULL);
	g_tag_instances = (s_tag_instance *)port_video_alloc(PORT_VIDEO_PAGE, PORT_VIDEO_PAGE);
	memset(g_tag_instances, 0, PORT_VIDEO_PAGE);
	g_loaded_level_section = (s_structure_bsp_tag *)g_tag_instances;
	g_scenario = (s_loaded_scenario *)g_tag_instances;
	return levels;
}

/* Simulate another level loading before 30 unused frames make the pipelines eligible for release.
   A clear with no tags tells port_level_arrived that the previous level has gone. The next clear sees the restored tags. */
static void load_next_level(void)
{
	quiet(24);
	s_tag_instance *tags = g_tag_instances;
	g_tag_instances = NULL;
	D3DDevice_Clear(0, NULL, CLEAR_ALL, 0, 1.0f, 0);
	D3DDevice_Swap(0);
	g_tag_instances = tags;
	D3DDevice_Clear(0, NULL, CLEAR_ALL, 0, 1.0f, 0);
	quiet(16);
}

/* Compare the original pictures with the first pictures drawn after each level loads.
   The extra draw in the first level measures pipeline creation. Its pictures are not checked. */
static void every_redrawn_pass_keeps_its_picture(int rank)
{
	static DWORD sums[MOST], sums_again[MOST];
	unsigned long made[MOST], given[PIPELINE_COUNTS];

	/* Let unused pipelines go before the first draws. */
	quiet(64);
	port_vulkan_pipeline_counts(given);
	unsigned long const unused_released = given[RELEASED_UNUSED];
	unsigned long const used_released = given[RELEASED_USED];
	draw_first_pictures(sums, made);

	/* Let used pipelines go too, then draw twice in the first level. */
	quiet(64);
	port_vulkan_pipeline_counts(given);
	int const levels = load_empty_level(rank);
	unsigned long const second = draw_all(sums_again, made);
	bool const changed = memcmp(sums, sums_again, sizeof(sums)) != 0;
	D3DDevice_Swap(0);
	unsigned long const third = draw_all(sums_again, made);
	printf("again %d %lu %lu %lu %lu\n", levels, unused_released, given[RELEASED_USED] - used_released, second, third);

	load_next_level();
	printf("still %lu\n", draw_all(sums_again, made));
	TEST_CHECK("own", "every pass drawn again has the picture it had",
		!changed && !memcmp(sums, sums_again, sizeof(sums)));
}

/* Check the pass table, then either measure preparation progress or compare pictures across levels. */
int main(int count, char **words)
{
	static device_states before;
	int const rank = count > 1 ? atoi(words[1]) : 1;
	if (!prepare_device(count > 2))
		return 1;
	/* Before the first depth layer the port draws a test of its own on some cards (depth_test.cpp checks it).
	   Its shapes are made at their draws. Leave it out, so that only the game's passes are counted. */
	port_pixel_layers_nearer_choose(0.0f);

	int const told = collect_passes(rank, before);
	every_pass_is_reported(told);
	device_states_are_unchanged(before);
	no_pass_appears_twice();

	if (count > 2 && !strcmp(words[2], "turn"))
		report_shape_progress();
	else
		every_redrawn_pass_keeps_its_picture(rank);
	printf("done %d\n", test_failures);
	return test_end();
}
