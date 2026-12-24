/* port/graphics/own_test.cpp: the shapes of the game's own passes made
   before their draws (round 378: graphics_own.c, graphics_vulkan.c's
   port_vk_own_begin). test.py runs it on both paths, with a list of shapes
   from an earlier run and with none.

   The program asks graphics_own.c for every pass, keeps the states each
   one sets, and later draws a rectangle with each through the device's own
   calls, its stages reading real pictures: targets it has drawn into,
   words and bitmaps. So it says of each row that the device can draw with
   it, that the pipeline made ahead is the one the draw wants, and (by the
   pictures' sums, compared by test.py) that the pixels are those of the
   software path.

     own RANK [few | turn]
                the passes of at most that rank. A line "own" with how many
                passes there are, how many shapes went on the list, were
                made and were taken, and how many pipelines were made at a
                draw; a line "pass" for each draw with its picture's sum and
                whether a pipeline was made at it. Some presents go by
                before those draws, and some after them, long enough for
                every pipeline to be given back where the room is small;
                then a level comes, and all are drawn once more: a line
                "again" with how many of the passes are a level's, how many
                pipelines made ahead were given back before the first draws,
                how many drawn with after them, how many were made at the
                second draws, and how many at a third time right after.
                A line "still" with how many were made after another level
                came to pipelines that were there, unused for a while.
                "few": the presents without a draw, so that the list the run
                leaves is that of the passes alone. "turn": no draw, but a
                line with how many passes there are and are made, and of the
                shapes on the file's list how many there are and were made
                by then */
#include "test.h"

enum { WIDTH = 640, HEIGHT = 480, MOST = 192, SIDE = 60 };

extern "C" void *__cdecl memset(void *block, int value, unsigned int size);
extern "C" int __cdecl atoi(const char *text);
extern "C" int __cdecl strcmp(const char *a, const char *b);

/* graphics.h's, in this program's words */
struct level_pass
{
	int layer, stipple;
	unsigned uses, rank, surfaces;
	int one_level;
	unsigned chance;
};
extern "C" int __cdecl port_own_passes(int when, int most_rank, int (__cdecl *pass)(level_pass const *, void *), void *context);
extern "C" void __cdecl port_vulkan_own_counts(unsigned long counts[3]);
extern "C" void __cdecl port_vulkan_shapes_counts(unsigned long counts[5]);
extern "C" void __cdecl port_level_state_of(D3DPIXELSHADERDEF *program, D3DBaseTexture *textures[4]);

/* the game's pointers to a level (graphics_level.c names them weakly):
   here one without a material */
struct s_tag_instance;
struct s_match_globals;
struct s_palette_source_globals;
s_tag_instance *g_tag_instances;
s_match_globals *g_loaded_level_section;
s_palette_source_globals *g_scenario;
extern "C" void __cdecl port_vulkan_pipeline_counts(unsigned long counts[5]);

static void *g_device;
static D3DSurface *back, *depth;
static DWORD g_pixels[WIDTH * HEIGHT];

/* ---- the passes, as the table sets them ---- */

static DWORD const states[] = {
	D3DRS_COLORWRITEENABLE, D3DRS_ALPHABLENDENABLE, D3DRS_SRCBLEND, D3DRS_DESTBLEND, D3DRS_BLENDOP, D3DRS_ZENABLE, D3DRS_ZFUNC,
	D3DRS_ZWRITEENABLE, D3DRS_SOLIDOFFSETENABLE, D3DRS_FOGENABLE, D3DRS_STIPPLEENABLE, D3DRS_ALPHATESTENABLE, D3DRS_ALPHAFUNC,
	D3DRS_STENCILENABLE, D3DRS_STENCILFAIL, D3DRS_STENCILZFAIL, D3DRS_STENCILPASS, D3DRS_STENCILFUNC, D3DRS_STENCILMASK,
	D3DRS_STENCILWRITEMASK };
static DWORD const stage_states[] = {
	D3DTSS_ADDRESSU, D3DTSS_ADDRESSV, D3DTSS_ADDRESSW, D3DTSS_MAGFILTER, D3DTSS_MINFILTER, D3DTSS_MIPFILTER, D3DTSS_MIPMAPLODBIAS,
	D3DTSS_MAXMIPLEVEL, D3DTSS_COLORSIGN, D3DTSS_ALPHAKILL };
enum { STATES = sizeof(states) / sizeof(states[0]), STAGE_STATES = sizeof(stage_states) / sizeof(stage_states[0]) };

struct kept
{
	level_pass told;
	D3DPIXELSHADERDEF program;
	DWORD render[STATES], stage[4][STAGE_STATES], format[4], size[4];
};
static kept passes[MOST];
static int pass_count;

static int __cdecl keep(level_pass const *told, void *)
{
	kept &k = passes[pass_count];
	D3DBaseTexture *textures[4];
	if (pass_count == MOST)
		return 0;
	memset(&k, 0, sizeof(k));
	k.told = *told;
	port_level_state_of(&k.program, textures);
	for (int i = 0; i < STATES; i++)
		k.render[i] = D3D__RenderState[states[i]];
	for (int s = 0; s < 4; s++)
	{
		for (int i = 0; i < STAGE_STATES; i++)
			k.stage[s][i] = D3D__TextureState[s][stage_states[i]];
		k.format[s] = textures[s] ? ((D3DPixelContainer *)textures[s])->Format : 0;
		k.size[s] = textures[s] ? ((D3DPixelContainer *)textures[s])->Size : 0;
	}
	pass_count++;
	return 1;
}

/* ---- the pictures the stages read ---- */

enum { SURFACE, SURFACE_SQUARE, SURFACE_SWIZZLED, WORDS, WORDS_SQUARE, WORDS_FOUR, BITMAP, BITMAP_565, BITMAP_4444, BITMAP_1555,
	PICTURES };
static D3DTexture linear[PICTURES], *swizzled[PICTURES];
static D3DSurface targets[PICTURES], *level;

static D3DBaseTexture *picture(int which)
{
	return (D3DBaseTexture *)(swizzled[which] ? swizzled[which] : &linear[which]);
}

/* which picture a pass's stage has: from the header its row set and
   whether it is one the game has drawn into */
static int picture_of(kept const &k, int stage)
{
	bool const drawn = (k.told.surfaces >> stage & 1) != 0, square = (k.size[stage] & 0xfff) == 63;
	DWORD const format = k.format[stage] >> 8 & 0xff;
	if (!k.size[stage])
		return drawn ? SURFACE_SWIZZLED : format == 0x05 ? BITMAP_565 : format == 0x04 ? BITMAP_4444 : format == 0x02 ? BITMAP_1555 :
			BITMAP;
	if (format == 0x1d)
		return WORDS_FOUR;
	return drawn ? (square ? SURFACE_SQUARE : SURFACE) : square ? WORDS_SQUARE : WORDS;
}

static void viewport(DWORD width, DWORD height)
{
	D3DVIEWPORT8 v = { 0, 0, width, height, 0.0f, 1.0f };
	D3DDevice_SetViewport(&v);
}

/* ---- drawing ---- */

/* a vertex program that ends as the game's programs do: the place, v2 to
   v5 to the four texture coordinates, v9 to both colours */
static void use_own_program(void)
{
	enum { MOVES = 6, INSTRUCTIONS = MOVES + 3 };
	static DWORD own[1 + 4 * INSTRUCTIONS];
	static int const from[MOVES] = { 2, 3, 4, 5, 9, 9 }, to[MOVES] = { 9, 10, 11, 12, 3, 4 };
	DWORD *words = own + 1;
	float constants[48];
	own[0] = INSTRUCTIONS << 16;
	for (int i = 0; i < MOVES; i++, words += 4)
	{
		words[0] = 0;
		words[1] = (1u << 21) | ((DWORD)from[i] << 9) | 0x1bu;
		words[2] = 2u << 26;
		words[3] = (0xfu << 12) | (1u << 11) | ((DWORD)to[i] << 3);
	}
	/* the place, times the scale over its w, plus the centre */
	words[0] = 0;
	words[1] = (1u << 21) | (0u << 9) | 0x1bu;
	words[2] = 2u << 26;
	words[3] = (0xfu << 24) | (12u << 20);
	words[4] = 0;
	words[5] = (3u << 25) | (2u << 21) | (10u << 13) | 0x1bu;
	words[6] = (12u << 28) | (1u << 26) | (3u << 11) | (0x1bu << 17) | (0xffu << 2) | 3u;
	words[7] = (1u << 28) | (1u << 16) | (0xeu << 12) | (1u << 11) | (0u << 3);
	words[8] = 0;
	words[9] = (4u << 21) | (11u << 13) | 0x1bu;
	words[10] = (12u << 28) | (1u << 26) | (1u << 11) | (1u << 13) | (0xffu << 17) | (0x1bu << 2);
	words[11] = (3u << 28) | (0xeu << 12) | (1u << 11) | (0u << 3) | 1u;
	D3DDevice_LoadVertexShaderProgram(own, 0);
	D3DDevice_SelectVertexShaderDirect(NULL, 0);
	memset(constants, 0, sizeof(constants));
	constants[40] = 1.0f;
	constants[41] = 1.0f;
	constants[42] = 16777215.0f;
	constants[44] = 0.5f;
	constants[45] = 0.5f;
	D3DDevice_SetVertexShaderConstant(-96, constants, 12);
}

/* a rectangle at a place in the target, each stage's coordinates from 0 to
   its picture's side */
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
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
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

/* a linear picture over memory of its own */
static void linear_picture(int which, DWORD format, DWORD side)
{
	DWORD const pitch = 256;
	DWORD *block = (DWORD *)port_video_alloc(pitch * side, 4096);
	D3DTexture &t = linear[which];
	for (DWORD i = 0; i < pitch / 4 * side; i++)
		block[i] = i * 2654435761u ^ which * 0x01234567u;
	memset(&t, 0, sizeof(t));
	t.Common = 0x40001;
	t.Data = port_video_physical(block) & 0x0fffffff;
	t.Format = 0x10029u | format << 8;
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

static void pictures(void)
{
	linear_picture(SURFACE, 0x12, SIDE);
	linear_picture(SURFACE_SQUARE, 0x12, 64);
	linear_picture(WORDS, 0x12, SIDE);
	linear_picture(WORDS_SQUARE, 0x12, 64);
	linear_picture(WORDS_FOUR, 0x1d, 64);
	swizzled[SURFACE_SWIZZLED] = D3DDevice_CreateTexture2(64, 64, 1, 1, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
	level = D3DTexture_GetSurfaceLevel2(swizzled[SURFACE_SWIZZLED], 0);
	swizzled[BITMAP] = D3DDevice_CreateTexture2(32, 32, 1, 6, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
	for (int i = 0; i < 6; i++)
	{
		D3DLOCKED_RECT r;
		D3DTexture_LockRect(swizzled[BITMAP], i, &r, NULL, 0);
		for (int k = 0; k < (32 >> i) * (32 >> i); k++)
			((DWORD *)r.pBits)[k] = (DWORD)(k + 1) * 2246822519u ^ i * 0x00283c50u;
		D3DTexture_UnlockRect(swizzled[BITMAP], i);
	}
	for (int which = BITMAP_565; which <= BITMAP_1555; which++)
	{
		swizzled[which] = D3DDevice_CreateTexture2(32, 32, 1, 6, 0, (D3DFORMAT)(which == BITMAP_565 ? 0x05 : which == BITMAP_4444 ?
			0x04 : 0x02), D3DRTYPE_TEXTURE);
		for (int i = 0; i < 6; i++)
		{
			D3DLOCKED_RECT r;
			D3DTexture_LockRect(swizzled[which], i, &r, NULL, 0);
			for (int k = 0; k < (32 >> i) * (32 >> i); k++)
				((WORD *)r.pBits)[k] = (WORD)((DWORD)(k + 1) * 2246822519u >> 16 ^ i * 0x2851u);
			D3DTexture_UnlockRect(swizzled[which], i);
		}
	}
	/* the three the game draws into */
	for (int i = 0; i < 3; i++)
	{
		int const side = i == SURFACE ? SIDE : 64;
		D3DDevice_SetRenderTarget(i == SURFACE_SWIZZLED ? level : &targets[i], NULL);
		viewport(side, side);
		D3DDevice_Clear(0, NULL, 0xf0, 0xff102030, 1.0f, 0);
		colours(0.0f, 0.0f, (float)side, (float)side, i * 0x00301020);
	}
	D3DDevice_SetRenderTarget(back, depth);
	viewport(WIDTH, HEIGHT);
}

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
			D3DDevice_SetTextureStageState(s, (D3DTEXTURESTAGESTATETYPE)stage_states[i], k.stage[s][i]);
		D3DDevice_SetTextureStageState(s, D3DTSS_BORDERCOLOR, 0);
		sides[s] = which == SURFACE_SWIZZLED || which >= BITMAP ? 1.0f : which == SURFACE || which == WORDS ? (float)SIDE : 64.0f;
	}
	/* (the constants are the draw's own: some that leave a picture) */
	for (int i = 0; i < 8; i++)
	{
		program.PSConstant0[i] = 0x90a0b0c0u - i * 0x08102018u;
		program.PSConstant1[i] = 0x40302010u + i * 0x10080418u;
	}
	program.PSFinalCombinerConstant0 = 0x80405060;
	program.PSFinalCombinerConstant1 = 0x6090c0f0;
	D3DDevice_SetPixelShaderProgram(&program);
	rectangle(x, y, 60.0f, 56.0f, sides, colors);
}

static unsigned long made_at_draws(void)
{
	unsigned long counts[5];
	port_vulkan_shapes_counts(counts);
	return counts[4];
}

/* every pass drawn, each in a cell of the picture: the cells' sums, and the
   pipelines made at each one's draw; how many in all */
static unsigned long draw_all(DWORD sums[MOST], unsigned long made[MOST])
{
	enum { ACROSS = 10, DOWN = 8, CELLS = ACROSS * DOWN };
	unsigned long at_draws = 0;
	for (int first = 0; first < pass_count; first += CELLS)
	{
		int const last = first + CELLS < pass_count ? first + CELLS : pass_count;
		D3DDevice_Clear(0, NULL, 0xf3, 0xff203040, 1.0f, 0);
		colours(0.0f, 0.0f, (float)WIDTH, (float)HEIGHT, 0);
		for (int i = first; i < last; i++)
		{
			unsigned long const before = made_at_draws();
			pass_draw(passes[i], (float)((i - first) % ACROSS * 64), (float)((i - first) / ACROSS * 60));
			made[i] = made_at_draws() - before;
			at_draws += made[i];
		}
		port_backend_read_back_buffer((unsigned char *)g_pixels, sizeof(g_pixels));
		D3DDevice_Swap(0);
		for (int i = first; i < last; i++)
		{
			DWORD hash = 2166136261u;
			for (int y = 0; y < 60; y++)
				for (int x = 0; x < 64; x++)
					hash = (hash ^ g_pixels[((i - first) / ACROSS * 60 + y) * WIDTH + (i - first) % ACROSS * 64 + x]) * 16777619u;
			sums[i] = hash;
		}
	}
	return at_draws;
}

/* presents enough for a pipeline to count as unused. Each has the same 156
   small draws of shapes no pass has (parts of a colour written, blended in
   twelve ways; none with "few"), so that a room as large as the list is too
   small, and the ones in use are never the ones to go */
static int few;
static void quiet(int presents)
{
	static DWORD const parts[13] = { 0x1, 0x100, 0x101, 0x10000, 0x10001, 0x10100, 0x1000000, 0x1000001, 0x1000100,
		0x1000101, 0x1010000, 0x1010001, 0x1010100 };
	static DWORD const blends[4] = { D3DBLEND_ONE, D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA, D3DBLEND_CONSTANTALPHA };
	static float const none[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	static DWORD const colors[4] = { 0xff4060a0, 0x80e0c020, 0x20109060, 0xc0f0f0f0 };
	for (int i = 0; i < presents; i++)
	{
		plain_states();
		D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
		for (int k = 0; k < 156 && !few; k++)
		{
			D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, parts[k % 13]);
			D3DDevice_SetRenderState(D3DRS_SRCBLEND, blends[k / 52]);
			D3DDevice_SetRenderState(D3DRS_DESTBLEND, blends[k / 13 % 4]);
			rectangle((float)(k * 4), 0.0f, 2.0f, 2.0f, none, colors);
		}
		D3DDevice_Swap(0);
		usleep(4000);
	}
}

static int __cdecl count_pass(level_pass const *, void *) { return 1; }

int main(int count, char **words)
{
	static DWORD render[sizeof(D3D__RenderState) / 4], stages[4][32];
	int const rank = count > 1 ? atoi(words[1]) : 1;
	D3DPRESENT_PARAMETERS parameters;
	static DWORD sums[MOST], sums_again[MOST];
	unsigned long own[3], made[MOST], given[5], early, drawn_early, at_draws, third;
	int unlike = 0, levels;
	few = count > 2;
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
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters, (D3DDevice **)&g_device);
	if (!g_device)
	{
		printf("FAIL own no device\n");
		return 1;
	}
	printf("backend %s\n", port_backend_name());
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
	D3DDevice_GetDepthStencilSurface(&depth);
	D3DDevice_SetRenderTarget(back, depth);
	use_own_program();
	/* (the first clear puts the passes on the backend's list) */
	viewport(WIDTH, HEIGHT);
	D3DDevice_Clear(0, NULL, 0xf3, 0xff000000, 1.0f, 0);
	D3DDevice_Swap(0);
	pictures();

	memcpy(render, D3D__RenderState, sizeof(render));
	memcpy(stages, D3D__TextureState, sizeof(stages));
	int const told = port_own_passes(3, rank, keep, NULL);
	TEST_CHECK("own", "every pass is told of", told == pass_count && told > 0);
	TEST_CHECK("own", "the device's states are as they were", !memcmp(render, D3D__RenderState, sizeof(render)) &&
		!memcmp(stages, D3D__TextureState, sizeof(stages)));
	for (int i = 0; i < pass_count; i++)
		for (int k = 0; k < i; k++)
			unlike += memcmp(&passes[i], &passes[k], sizeof(passes[i])) == 0;
	TEST_CHECK("own", "no pass is in the table twice", unlike == 0);

	/* "turn": how many of the file's shapes are made when the last of the
	   game's own is */
	if (count > 2 && !strcmp(words[2], "turn"))
	{
		unsigned long list[5];
		for (int i = 0; i < 6000; i++)
		{
			port_vulkan_own_counts(own);
			if (own[1] == (unsigned long)pass_count)
				break;
			usleep(5000);
		}
		port_vulkan_shapes_counts(list);
		printf("turn %d %lu %lu %lu\n", pass_count, own[1], list[0], list[1]);
		printf("done %d\n", test_failures);
		return test_end();
	}

	quiet(64);
	port_vulkan_pipeline_counts(given);
	early = given[1];
	drawn_early = given[0];
	at_draws = draw_all(sums, made);
	for (int i = 0; i < pass_count; i++)
		printf("pass %d %08lx %lu\n", i, sums[i], made[i]);
	port_vulkan_own_counts(own);
	printf("own %d %lu %lu %lu %lu\n", pass_count, own[0], own[1], own[2], at_draws);
	quiet(64);
	port_vulkan_pipeline_counts(given);
	levels = port_own_passes(2, rank, count_pass, NULL);
	g_tag_instances = (s_tag_instance *)port_video_alloc(4096, 4096);
	memset(g_tag_instances, 0, 4096);
	g_loaded_level_section = (s_match_globals *)g_tag_instances;
	g_scenario = (s_palette_source_globals *)g_tag_instances;
	at_draws = draw_all(sums_again, made);
	unlike = memcmp(sums, sums_again, sizeof(sums)) != 0;
	D3DDevice_Swap(0);
	third = draw_all(sums_again, made);
	printf("again %d %lu %lu %lu %lu\n", levels, early, given[0] - drawn_early, at_draws, third);
	/* a level come while the pipelines are there, unused for almost as long
	   as they may be */
	quiet(24);
	{
		s_tag_instance *tags = g_tag_instances;
		g_tag_instances = NULL;
		D3DDevice_Clear(0, NULL, 0xf3, 0, 1.0f, 0);
		D3DDevice_Swap(0);
		g_tag_instances = tags;
		D3DDevice_Clear(0, NULL, 0xf3, 0, 1.0f, 0);
	}
	quiet(16);
	printf("still %lu\n", draw_all(sums_again, made));
	TEST_CHECK("own", "every pass drawn again has the picture it had", !unlike && !memcmp(sums, sums_again, sizeof(sums)));
	printf("done %d\n", test_failures);
	return test_end();
}
