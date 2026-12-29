/* port/graphics/merge_test.cpp: test when Vulkan can merge adjacent draws
   (port_vk_held_takes in vulkan/like_draws.h) or keep a render pass open.
   test.py also runs these tests with each presented frame checked against
   the software path.

     scene_both_ways        Draw blended quads with merging on and off. Vary
                            the state and insert clears, target changes and
                            visibility tests. Compare colours, depths, stencil
                            values and visibility counts.
     textures_let_go        Fill the texture cache and check that every draw
                            can still read its texture.
     squares_and_triangles  Vary texture sampling on squares and test how
                            edge precision affects texel choice on tiny triangles.
                            The squares exercise shaders that treat filters
                            and address modes as constants.
     clears_and_passes      Count render passes and check the results of clears,
                            draws, visibility tests and texture uploads. */

#include "test_scenes.h"
#include "graphics_pixel.h"

enum
{
	WIDTH = 640, HEIGHT = 480,
	DRAWS = 1500, SCENES = 3,
	SMALL = 64,          /* a side of the textures drawn into */
	ADDED = 0x301008     /* what the pixel program adds to a texel's colour */
};

/* Write enables use the low bit of each ARGB byte. Clear flags use four adjacent bits. */
enum { WRITE_EXCEPT_RED = WRITE_ALL & ~0x00010000, CLEAR_RED_BLUE = 0x10 | 0x40 };

/* the parts of the state that change, each one of two values */
enum
{
	PART_VIEWPORT, PART_TEXTURE, PART_FILTER, PART_PROGRAM, PART_BLEND, PART_BLEND_COLOUR, PART_DEPTH_TEST,
	PART_STENCIL_VALUE, PART_STENCIL_TEST, PART_CHANNELS, PARTS
};

/* Draw a quad in window coordinates using the current blend state. */
static void quad(float x0, float y0, float x1, float y1, float z, DWORD color)
{
	float const xs[4] = { x0, x1, x1, x0 }, ys[4] = { y0, y0, y1, y1 };
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
	{
		D3DDevice_SetVertexDataColor(TEST_COLOR_INPUT, color);
		D3DDevice_SetVertexData4f(texture_program[0].from, i == 1 || i == 2 ? 1.0f : 0.0f, i >= 2 ? 1.0f : 0.0f, 0.0f, 1.0f);
		send_position(D3DVSDE_VERTEX, xs[i], ys[i], z);
	}
	D3DDevice_End();
}

/* a quad anywhere, some of it always inside both viewports, so that every
   quad is drawn */
static void random_quad(void)
{
	float const x = (float)(20 + next() % 510), y = (float)(10 + next() % 410);
	quad(x, y, x + 24 + next() % 50, y + 24 + next() % 50, 0.1f + (next() % 80) / 100.0f, 0x60000000u | (next() >> 8));
}

static D3DTexture *textures[2], *small_texture[2];
static D3DSurface *small_level[2], *back, *depth;

static D3DVIEWPORT8 whole_view = { 0, 0, WIDTH, HEIGHT, 0.0f, 1.0f }, part_view = { 100, 80, 40, 30, 0.0f, 1.0f };
static D3DVIEWPORT8 upper_view = { 0, 0, WIDTH, HEIGHT / 2, 0.0f, 1.0f }, little_view = { 0, 0, SMALL, SMALL, 0.0f, 1.0f };

/* Make stage 0 read its texture with this filter and clamp U and V to the edges. */
static void read_with(DWORD filter)
{
	stage_states(filter, D3DTADDRESS_CLAMP);
}

/* Multiply the texture by the vertex colour, add a constant and keep the vertex alpha. */
static inline __attribute__((always_inline)) void init_texture_program(D3DPIXELSHADERDEF &program, DWORD mode, DWORD added)
{
	program.PSTextureModes = mode;
	program.PSCombinerCount = FINAL_COMBINER_ONLY;
	program.PSFinalCombinerInputsABCD = combiner_inputs(T0, V0, 0, C0);
	program.PSFinalCombinerInputsEFG = (ALPHA_INPUT | V0) << 8;
	program.PSFinalCombinerConstant0 = added;
}

/* one part of the state set to its first value or its second (0, 1) */
static void set_part(int part, int value)
{
	static D3DPIXELSHADERDEF program[2];
	switch (part)
	{
	case PART_VIEWPORT:
	{
		D3DVIEWPORT8 inner = { 40, 30, 500, 400, 0.0f, 1.0f };
		D3DDevice_SetViewport(value ? &inner : &whole_view);
		break;
	}
	case PART_TEXTURE:
		D3DDevice_SetTexture(0, textures[value]);
		break;
	case PART_PROGRAM:
		init_texture_program(program[value], MODE_FLAT, value ? 0xff081830 : 0xff000000 | ADDED);
		D3DDevice_SetPixelShaderProgram(&program[value]);
		break;
	case PART_FILTER:
		read_with(value ? D3DTEXF_POINT : D3DTEXF_LINEAR);
		break;
	case PART_BLEND:
		D3DDevice_SetRenderState(D3DRS_SRCBLEND, value ? D3DBLEND_CONSTANTCOLOR : D3DBLEND_SRCALPHA);
		D3DDevice_SetRenderState(D3DRS_DESTBLEND, value ? PORT_BLEND_INV_CONSTANT_COLOR : D3DBLEND_INVSRCALPHA);
		break;
	case PART_BLEND_COLOUR:
		D3DDevice_SetRenderState(D3DRS_BLENDCOLOR, value ? 0x40a06020 : 0xc02060a0);
		break;
	case PART_DEPTH_TEST:
		D3DDevice_SetRenderState(D3DRS_ZENABLE, value);
		D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
		D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
		break;
	case PART_STENCIL_VALUE:
		D3DDevice_SetRenderState(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
		D3DDevice_SetRenderState(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
		D3DDevice_SetRenderState(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
		D3DDevice_SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE);
		D3DDevice_SetRenderState(D3DRS_STENCILMASK, 255);
		D3DDevice_SetRenderState(D3DRS_STENCILWRITEMASK, 255);
		D3DDevice_SetRenderState(D3DRS_STENCILREF, value ? 5 : 9);
		break;
	case PART_STENCIL_TEST:
		D3DDevice_SetRenderState(D3DRS_STENCILENABLE, value);
		break;
	default:   /* PART_CHANNELS */
		D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, value ? WRITE_EXCEPT_RED : WRITE_ALL);
		break;
	}
}

/* Count the pixels of one random quad without changing what it draws. */
static void counted_quad(DWORD index)
{
	begin_pixel_count(PORT_LOAD(void *, D3D__pDevice));
	random_quad();
	D3DDevice_EndVisibilityTest(index);
}

enum : UINT { FAILED_PIXEL_COUNT = 0xfffffffeu };

/* Return the visibility test's pixel count, or FAILED_PIXEL_COUNT if the call fails. */
static UINT count_of(DWORD index)
{
	UINT pixels = 0xffffffffu;
	ULONGLONG timestamp = 0;
	return D3DDevice_GetVisibilityTestResult(index, &pixels, &timestamp) == S_OK ? pixels : FAILED_PIXEL_COUNT;
}

/* Replay the scene selected by number. Return how many draws can merge
   with the preceding draw and store a hash of the visibility counts in *counted. */
static int scene(DWORD number, DWORD *counted)
{
	int state[PARTS], alike = 0;
	bool can_merge = false;   /* true when a draw of the same state can merge with the draw before it */
	seed = 0x9e3779b9u + number * 7919u;
	*counted = PORT_HASH32;
	for (int t = 0; t < 2; t++)
	{
		D3DDevice_SetRenderTarget(small_level[t], NULL);
		D3DDevice_SetViewport(&little_view);   /* (the clear stays in it) */
		D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0xff203040, 1.0f, 0);
	}
	D3DDevice_SetRenderTarget(back, depth);
	D3DDevice_SetViewport(&whole_view);
	D3DDevice_Clear(0, NULL, CLEAR_ALL, 0xff203040, 1.0f, 0);
	load_own_program(texture_program, 1);
	set_window_constants(WIDTH, HEIGHT, DEPTH_STEPS);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
	for (int part = 0; part < PARTS; part++)
		set_part(part, state[part] = 0);
	for (int i = 0; i < DRAWS; i++)
	{
		DWORD const what = next() % 64;
		if (what < 20)
		{
			/* one part changes (the stencil's value only while there is a
			   test of it: without one it is no part of the draw's) */
			int const part = what % PARTS == PART_STENCIL_VALUE && !state[PART_STENCIL_TEST] ? PART_STENCIL_TEST :
				(int)(what % PARTS);
			set_part(part, state[part] ^= 1);
			can_merge = false;
		}
		else if (what == 20 || what == 21)
		{
			/* a clear of a small rectangle: every channel, or two */
			D3DVIEWPORT8 view = { 60 + next() % 400, 50 + next() % 300, 24, 16, 0.0f, 1.0f };
			D3DDevice_SetViewport(&view);
			D3DDevice_Clear(0, NULL, what == 20 ? CLEAR_COLOR : CLEAR_RED_BLUE, 0xff000000u | (next() >> 8), 1.0f, 0);
			set_part(PART_VIEWPORT, state[PART_VIEWPORT]);
			can_merge = false;
		}
		else if (what == 22)
		{
			/* Draw a different quad into each texture. Changing the target
			   must prevent merging even when the other draw state matches. */
			for (int t = 0; t < 2; t++)
			{
				D3DDevice_SetRenderTarget(small_level[t], NULL);
				D3DDevice_SetViewport(&little_view);
				quad(8.0f + 4 * t, 8, 40, 40, 0.5f, 0x60000000u | (next() >> 8));
			}
			D3DDevice_SetRenderTarget(back, depth);
			set_part(PART_VIEWPORT, state[PART_VIEWPORT]);
			can_merge = false;
		}
		else if (what == 23)
		{
			counted_quad(number * 3);
			*counted = checksum_step(*counted, count_of(number * 3));
			can_merge = false;
		}
		random_quad();
		alike += can_merge;
		can_merge = true;
	}
	return alike;
}

/* Return a hash of the surface's words: colors, or depths with stencils.
   Store in *drawn how many words differ from the first pixel, which no draw of a scene reaches.
   The scan in outside_test.cpp also counts draws per pixel from the low byte. Here that byte can be a stencil. */
static DWORD checksum(D3DSurface *surface, int *drawn)
{
	int changed = 0;
	D3DLOCKED_RECT locked;
	DWORD sum = PORT_HASH32;
	D3DSurface_LockRect(surface, &locked, NULL, 0);
	for (int y = 0; y < HEIGHT; y++)
	{
		DWORD const *row = (DWORD const *)((BYTE const *)locked.pBits + y * locked.Pitch);
		for (int x = 0; x < WIDTH; x++)
		{
			sum = checksum_step(sum, row[x]);
			changed += row[x] != *(DWORD const *)locked.pBits;
		}
	}
	*drawn = changed;
	D3DSurface_UnlockRect(surface);
	return sum;
}

/* Return an opaque texel of a random color. Red, green and blue are at most 0x7f each,
   so adding ADDED cannot saturate any of them. */
static inline __attribute__((always_inline)) DWORD random_texel(void)
{
	return 0xff000000u | (next() & 0x7f7f7f);
}

/* Fill a 4 by 4 texture of 32-bit texels with one color. */
static inline __attribute__((always_inline)) void paint(D3DTexture *texture, DWORD color)
{
	D3DLOCKED_RECT locked;
	D3DTexture_LockRect(texture, 0, &locked, NULL, 0);
	for (int i = 0; i < 16; i++)
		((DWORD *)locked.pBits)[i] = color;
	D3DTexture_UnlockRect(texture, 0);
}

/* Locate the top left pixel of a 2 by 2 square in a small render target. */
static inline __attribute__((always_inline)) void texture_square_origin(int i, int &x, int &y)
{
	enum { ACROSS = SMALL / 2 };
	x = i % ACROSS * 2;
	y = i / ACROSS * 2;
}

/* Draw count single-color textures into 2 by 2 squares of small_texture[target].
   Start at square first and draw up to per_frame textures per present.
   Large draws keep the host busy. Return true if the top-left pixel of
   every square has its texture's color plus ADDED. */
static bool many_textures(int target, int first, int count, int per_frame)
{
	static D3DTexture *many[1024];
	static DWORD colors[1024];
	D3DLOCKED_RECT locked;
	bool right = true;
	for (int i = 0; i < count; i++)
	{
		many[i] = D3DDevice_CreateTexture2(4, 4, 1, 1, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
		colors[i] = random_texel();
		paint(many[i], colors[i]);
	}
	for (int i = 0; i < count; i += per_frame)
	{
		D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
		D3DDevice_SetRenderTarget(back, depth);
		D3DDevice_SetViewport(&whole_view);
		D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
		D3DDevice_SetTexture(0, textures[0]);
		for (int q = 0; q < 200; q++)
			quad(0, 0, WIDTH, HEIGHT, 0.5f, 0x60123456u + q);
		D3DDevice_SetRenderTarget(small_level[target], NULL);
		D3DDevice_SetViewport(&little_view);
		D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
		for (int k = i; k < i + per_frame && k < count; k++)
		{
			int x, y;
			texture_square_origin(first + k, x, y);
			D3DDevice_SetTexture(0, many[k]);
			quad(x, y, x + 2, y + 2, 0.5f, 0xffffffffu);
		}
		D3DDevice_SetRenderTarget(back, depth);
		D3DDevice_Swap(0);
		D3DResource_Release(back);
	}
	D3DTexture_LockRect(small_texture[target], 0, &locked, NULL, 0);
	for (int i = 0; i < count; i++)
	{
		int x, y;
		texture_square_origin(first + i, x, y);
		right = right && ((DWORD *)locked.pBits)[swizzled(x, y, SMALL, SMALL)] == colors[i] + ADDED;
	}
	D3DTexture_UnlockRect(small_texture[target], 0);
	D3DDevice_SetTexture(0, textures[0]);
	for (int i = 0; i < count; i++)
		D3DResource_Release(many[i]);
	return right;
}

/* the sampled squares: how many, a side of one, how many in a row of them, and their textures' levels */
enum { SQUARES = 96, SQUARE_SIZE = 46, SQUARES_ACROSS = 13, LEVELS = 4 };

/* Creates the mipmapped volume the squares sample and fills every level with random opaque texels. */
static D3DVolumeTexture *random_volume(void)
{
	D3DVolumeTexture *volume = (D3DVolumeTexture *)D3DDevice_CreateTexture2(8, 8, 8, LEVELS, 0, D3DFMT_A8R8G8B8,
		D3DRTYPE_VOLUMETEXTURE);
	for (int level = 0; level < LEVELS; level++)
	{
		D3DLOCKED_BOX box;
		D3DVolumeTexture_LockBox(volume, level, &box, NULL, 0);
		for (int i = 0; i < (8 >> level) * (8 >> level) * (8 >> level); i++)
			((DWORD *)box.pBits)[i] = random_texel();
		D3DVolumeTexture_UnlockBox(volume, level);
	}
	return volume;
}

static D3DTexture *random_mipped(void)
{
	D3DTexture *mipped = D3DDevice_CreateTexture2(16, 16, 1, LEVELS, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
	for (int level = 0; level < LEVELS; level++)
	{
		D3DLOCKED_RECT locked;
		D3DTexture_LockRect(mipped, level, &locked, NULL, 0);
		for (int i = 0; i < (16 >> level) * (16 >> level); i++)
			((DWORD *)locked.pBits)[i] = random_texel();
		D3DTexture_UnlockRect(mipped, level);
	}
	return mipped;
}

static D3DTexture *random_rows(void)
{
	D3DTexture *rows = D3DDevice_CreateTexture2(7, 5, 1, 1, 0, LINEAR_ARGB, D3DRTYPE_TEXTURE);
	D3DLOCKED_RECT locked;
	D3DTexture_LockRect(rows, 0, &locked, NULL, 0);
	for (int y = 0; y < 5; y++)
		for (int x = 0; x < 7; x++)
			((DWORD *)((BYTE *)locked.pBits + y * locked.Pitch))[x] = random_texel();
	D3DTexture_UnlockRect(rows, 0);
	return rows;
}

/* Set how stage 0 samples square i's texture: its address modes, border color and filters.
   A texture with levels also gets a level filter, a maximum mip level and a level bias. */
static void square_sampler(int i, bool of_rows)
{
	static float const biases[3] = { 0.0f, 1.0f, -0.75f };
	read_with(D3DTEXF_POINT);
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSU, D3DTADDRESS_WRAP + (i & 3));
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSV, D3DTADDRESS_WRAP + (i >> 2 & 3));
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSW, D3DTADDRESS_WRAP + ((i >> 1 ^ i >> 3) & 3));
	D3DDevice_SetTextureStageState(0, D3DTSS_BORDERCOLOR, 0xff205080u);
	/* (over the 48 squares of the mipmapped texture each pair of U and V modes meets both filters, magnified and minified) */
	D3DDevice_SetTextureStageState(0, D3DTSS_MAGFILTER, D3DTEXF_POINT + ((i >> 4 ^ i) & 1));
	D3DDevice_SetTextureStageState(0, D3DTSS_MINFILTER, D3DTEXF_POINT + ((i >> 5 ^ i >> 1) & 1));
	if (!of_rows)
	{
		DWORD word;
		memcpy(&word, &biases[i / 6 % 3], sizeof(word));
		D3DDevice_SetTextureStageState(0, D3DTSS_MIPFILTER, i % 3);
		D3DDevice_SetTextureStageState(0, D3DTSS_MAXMIPLEVEL, i / 3 & 1);
		D3DDevice_SetTextureStageState(0, D3DTSS_MIPMAPLODBIAS, word);
	}
}

/* Locate the top left pixel of square i, leaving three pixels between squares. */
static inline __attribute__((always_inline)) void square_origin(int i, int &left, int &top)
{
	left = i % SQUARES_ACROSS * (SQUARE_SIZE + 3) + 1;
	top = i / SQUARES_ACROSS * (SQUARE_SIZE + 3) + 1;
}

static void sampled_square(int i, bool of_rows)
{
	int x, y;
	square_origin(i, x, y);
	float const left = (float)x, top = (float)y;
	float const xs[4] = { left, left + SQUARE_SIZE, left + SQUARE_SIZE, left };
	float const ys[4] = { top, top, top + SQUARE_SIZE, top + SQUARE_SIZE };
	float const far_w = i % 5 ? 4.0f : 1.0f;
	square_sampler(i, of_rows);
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int k = 0; k < 4; k++)
	{
		float const w = k == 1 || k == 2 ? far_w : 1.0f;
		float const u = k == 1 || k == 2 ? 2.4f : -1.3f, v = k >= 2 ? 2.2f : -1.6f;
		D3DDevice_SetVertexDataColor(TEST_COLOR_INPUT, 0xffffffffu);
		D3DDevice_SetVertexData4f(texture_program[0].from, of_rows ? u * 7 : u, of_rows ? v * 5 : v,
			k & 1 ? 1.9f : -0.8f, 1.0f);
		send_position(D3DVSDE_VERTEX, xs[k], ys[k], 0.5f * w, w);
	}
	D3DDevice_End();
}

/* Each square must have more than 60 pairs of horizontally adjacent pixels
   that differ in colour. */
static bool squares_have_transitions(void)
{
	D3DLOCKED_RECT locked;
	enum { MIN_CHANGES = 61 };
	bool right = true;
	D3DSurface_LockRect(back, &locked, NULL, 0);
	for (int i = 0; i < SQUARES; i++)
	{
		int left, top;
		square_origin(i, left, top);
		int changes = 0;
		for (int y = top; y < top + SQUARE_SIZE; y++)
			for (int x = left + 1; x < left + SQUARE_SIZE; x++)
			{
				DWORD const *at = (DWORD const *)((BYTE const *)locked.pBits + y * locked.Pitch) + x;
				changes += at[0] != at[-1];
			}
		if (changes < MIN_CHANGES)
			printf("square %d: %d changes of color, its corner %08lx\n", i, changes,
				(unsigned long)((DWORD const *)((BYTE const *)locked.pBits + top * locked.Pitch))[left]);
		right = right && changes >= MIN_CHANGES;
	}
	D3DSurface_UnlockRect(back);
	return right;
}

/* Draw 48 squares from a mipmapped texture, 16 from a 7 by 5 texture in
   rows and 32 from a mipmapped volume. Return true if every square passes
   the color change check in squares_have_transitions.
   Exercise every pair of U and V address modes and vary the filters,
   level bias and W address mode. Most squares vary w across the screen
   so the shader computes the level of detail per pixel. Present the frame
   so the caller can check the comparison with the software path. */
static bool sampled_squares(void)
{
	enum { FIRST_ROW_SQUARE = 48, FIRST_VOLUME_SQUARE = FIRST_ROW_SQUARE + 16 };
	/* (set_part's first pixel program, with a volume's texture mode) */
	static D3DPIXELSHADERDEF volumes;
	D3DVolumeTexture *volume = random_volume();
	D3DTexture *mipped = random_mipped(), *rows = random_rows();
	init_texture_program(volumes, MODE_VOLUME, 0xff000000 | ADDED);
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
	D3DDevice_SetRenderTarget(back, depth);
	D3DDevice_SetViewport(&whole_view);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0xff000000u, 1.0f, 0);
	for (int i = 0; i < SQUARES; i++)
	{
		bool const of_volume = i >= FIRST_VOLUME_SQUARE, of_rows = i >= FIRST_ROW_SQUARE && !of_volume;
		if (i == FIRST_VOLUME_SQUARE)
			D3DDevice_SetPixelShaderProgram(&volumes);
		D3DDevice_SetTexture(0, of_volume ? (D3DBaseTexture *)volume : of_rows ? rows : mipped);
		sampled_square(i, of_rows);
	}
	bool const right = squares_have_transitions();
	D3DDevice_Swap(0);
	D3DResource_Release(back);
	set_part(PART_PROGRAM, 0);
	read_with(D3DTEXF_POINT);
	D3DDevice_SetTexture(0, textures[0]);
	D3DResource_Release(mipped);
	D3DResource_Release(rows);
	D3DResource_Release(volume);
	return right;
}

/* Draw 3,072 tiny triangles with random w and texture coordinates from
   0 to just under 200. The 64 by 64 texture repeats, so a small error
   in an edge can select a different texel. Present for comparison with
   the software path. Return whether more than three quarters of the
   triangles colour the centre of their cell. */
static bool small_triangles(void)
{
	enum { ACROSS = 64, DOWN = 48, CELL = 10, TEXELS = 64 };
	D3DTexture *noise = D3DDevice_CreateTexture2(TEXELS, TEXELS, 1, 1, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
	D3DLOCKED_RECT locked;
	int drawn = 0;
	D3DTexture_LockRect(noise, 0, &locked, NULL, 0);
	for (int i = 0; i < TEXELS * TEXELS; i++)
		((DWORD *)locked.pBits)[i] = 0xff010101u | next();
	D3DTexture_UnlockRect(noise, 0);
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
	D3DDevice_SetRenderTarget(back, depth);
	D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0xff000000u, 1.0f, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	D3DDevice_SetTexture(0, noise);
	read_with(D3DTEXF_POINT);
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSU, D3DTADDRESS_WRAP);
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSV, D3DTADDRESS_WRAP);
	D3DDevice_Begin(D3DPT_TRIANGLELIST);
	for (int i = 0; i < ACROSS * DOWN; i++)
		for (int k = 0; k < 3; k++)
		{
			/* (the corners turn round the cell's middle, each direction scaled by 2 to just under 5) */
			static float const turn[3][2] = { { -0.6f, -1.0f }, { 1.0f, 0.1f }, { -0.5f, 0.9f } };
			float const reach = 2.0f + (float)(next() % 768) / 256.0f, w = 1.0f + (float)(next() % 768) / 256.0f;
			float const x = (float)(i % ACROSS * CELL + CELL / 2) + turn[k][0] * reach;
			float const y = (float)(i / ACROSS * CELL + CELL / 2) + turn[k][1] * reach;
			D3DDevice_SetVertexDataColor(TEST_COLOR_INPUT, 0xffffffffu);
			D3DDevice_SetVertexData4f(texture_program[0].from,
				(float)(next() % 25600) / 128.0f, (float)(next() % 25600) / 128.0f, 0.0f, 1.0f);
			send_position(D3DVSDE_VERTEX, x, y, 0.5f * w, w);
		}
	D3DDevice_End();
	D3DSurface_LockRect(back, &locked, NULL, 0);
	for (int i = 0; i < ACROSS * DOWN; i++)
		drawn += (((DWORD const *)((BYTE const *)locked.pBits + (i / ACROSS * CELL + CELL / 2) * locked.Pitch))
			[i % ACROSS * CELL + CELL / 2] & 0xffffff) != 0;
	D3DSurface_UnlockRect(back);
	D3DDevice_Swap(0);
	D3DResource_Release(back);
	read_with(D3DTEXF_POINT);
	D3DDevice_SetTexture(0, textures[0]);
	D3DResource_Release(noise);
	printf("small triangles: %d of %d drew their cell's middle\n", drawn, ACROSS * DOWN);
	return drawn > ACROSS * DOWN * 3 / 4;
}

/* The render passes begun since the last call. A present ends the pass that is
   open, so what follows it begins one */
static unsigned long passes_since(void)
{
	static unsigned long before;
	unsigned long const now = port_time_passes(), begun = now - before;
	before = now;
	return begun;
}

/* Check that uploading a texture at the first draw that reads it does not
   end the render pass. Thirty textures are filled before the frame and each
   is drawn once. The last is then written anew, and the draw before that
   must keep the old color. See clears_and_passes for when to check the pass count. */
static void filled_and_passes(bool check_pass_count)
{
	enum { COUNT = 30 };
	D3DTexture *coming[COUNT];
	bool right = true;
	for (int i = 0; i < COUNT; i++)
		paint(coming[i] = D3DDevice_CreateTexture2(4, 4, 1, 1, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE), 0xff000000 + 0x030201 * i);
	D3DDevice_Swap(0);
	passes_since();
	D3DDevice_Clear(0, NULL, CLEAR_ALL, 0xff102030, 1.0f, 0);
	for (int i = 0; i < COUNT; i++)
	{
		D3DDevice_SetTexture(0, coming[i]);
		quad(20.0f * i, 0, 20.0f * i + 20, 20, 0.5f, 0xffffffff);
	}
	unsigned long const begun = passes_since();
	paint(coming[COUNT - 1], 0xff405060);
	quad(0, 40, 20, 60, 0.5f, 0xffffffff);
	for (int i = 0; i < COUNT; i++)
		right = right && surface_word_at(back, 20 * i + 10, 10) == (0xff000000 | ADDED) + 0x030201 * i;
	TEST_CHECK("merge", "thirty textures that come in a frame, each at its draw: one pass",
		right && (!check_pass_count || begun == 1));
	TEST_CHECK("merge", "one written anew between two draws that read it: each has its own colour",
		surface_word_at(back, 10, 50) == (0xff000000 | ADDED) + 0x405060 &&
		surface_word_at(back, 20 * COUNT - 10, 10) == (0xff000000 | ADDED) + 0x030201 * (COUNT - 1));
	D3DDevice_SetTexture(0, textures[0]);
	for (int i = 0; i < COUNT; i++)
		D3DResource_Release(coming[i]);
}

/* places in the frame of clears_and_passes: one that no draw reaches, and one inside part_view */
enum { FAR_X = 630, FAR_Y = 470, IN_X = 110, IN_Y = 90 };
/* At depth 0.5 the upper 24 bits round to 0x800000. Allow any stencil in the low byte. */
static DWORD const MAX_HALF_DEPTH_WORD = 0x800000ffu;

/* Check a clear before the first draw and full and partial clears between draws.
   Here and below, check_pass_count means the pass totals include only the drawing itself.
   The software comparison can add passes of its own. */
static void clears_among_draws(bool check_pass_count)
{
	unsigned long begun;
	D3DDevice_Swap(0);
	passes_since();
	D3DDevice_Clear(0, NULL, CLEAR_ALL, 0xff102030, 1.0f, 7);
	quad(200, 200, 300, 300, 0.5f, 0xffffffff);
	begun = passes_since();
	TEST_CHECK("merge", "a frame's clears of the colours and the depths and the draw after them: one pass, the rest of both as cleared",
		(!check_pass_count || begun == 1) && surface_word_at(back, FAR_X, FAR_Y) == 0xff102030 &&
		surface_word_at(depth, FAR_X, FAR_Y) == 0xffffff07 &&
		surface_word_at(back, 250, 250) != 0xff102030 && surface_word_at(depth, 250, 250) <= MAX_HALF_DEPTH_WORD);

	D3DDevice_Swap(0);
	passes_since();
	quad(200, 200, 300, 300, 0.5f, 0xffffffff);
	D3DDevice_Clear(0, NULL, CLEAR_ALL, 0xff405060, 1.0f, 3);
	quad(300, 300, 400, 400, 0.5f, 0xffffffff);
	D3DDevice_SetViewport(&part_view);
	D3DDevice_Clear(0, NULL, CLEAR_COLOR | CLEAR_DEPTH, 0xff708090, 0.0f, 0);
	D3DDevice_SetViewport(&whole_view);
	quad(400, 300, 500, 400, 0.5f, 0xffffffff);
	begun = passes_since();
	TEST_CHECK("merge", "clears of everything and of a rectangle between draws: in the draws' pass, in the order they were made",
		(!check_pass_count || begun == 1) && surface_word_at(back, 250, 250) == 0xff405060 &&
		surface_word_at(depth, 250, 250) == 0xffffff03 &&
		surface_word_at(back, 350, 350) != 0xff405060 && surface_word_at(back, 450, 350) != 0xff405060 &&
		surface_word_at(back, IN_X, IN_Y) == 0xff708090 && surface_word_at(depth, IN_X, IN_Y) == 0x00000003);
}

/* clears with no draw between them */
static void clears_in_a_row(bool check_pass_count)
{
	unsigned long begun;
	/* (a game with a split screen clears each player's half on its own) */
	D3DDevice_Swap(0);
	D3DDevice_Clear(0, NULL, CLEAR_ALL, 0xff102030, 1.0f, 7);
	/* (a clear can wait for the next use of its target: reading both makes these run before the count starts) */
	surface_word_at(back, 0, 0);
	surface_word_at(depth, 0, 0);
	passes_since();
	D3DDevice_SetViewport(&upper_view);
	D3DDevice_Clear(0, NULL, CLEAR_ALL, 0xff405060, 1.0f, 3);
	D3DDevice_SetViewport(&whole_view);
	quad(200, 200, 300, 300, 0.5f, 0xffffffff);
	begun = passes_since();
	TEST_CHECK("merge", "clears of the upper half and a draw over both: one pass, each half as cleared",
		(!check_pass_count || begun == 1) && surface_word_at(back, FAR_X, 0) == 0xff405060 &&
		surface_word_at(depth, FAR_X, 0) == 0xffffff03 &&
		surface_word_at(back, FAR_X, FAR_Y) == 0xff102030 && surface_word_at(depth, FAR_X, FAR_Y) == 0xffffff07 &&
		surface_word_at(back, 250, 220) != 0xff405060 && surface_word_at(back, 250, 280) != 0xff102030);

	D3DDevice_Swap(0);
	passes_since();
	set_part(PART_DEPTH_TEST, 0);
	D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0xff111111, 1.0f, 0);
	D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0xff222222, 1.0f, 0);
	D3DDevice_SetViewport(&part_view);
	D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0xff333333, 1.0f, 0);
	D3DDevice_SetViewport(&whole_view);
	quad(200, 200, 300, 300, 0.5f, 0xffffffff);
	begun = passes_since();
	TEST_CHECK("merge", "clears one after another: the last one's colour, a rectangle's over it, one pass",
		(!check_pass_count || begun == 1) && surface_word_at(back, FAR_X, FAR_Y) == 0xff222222 &&
		surface_word_at(back, IN_X, IN_Y) == 0xff333333);

	D3DDevice_Swap(0);
	passes_since();
	D3DDevice_Clear(0, NULL, CLEAR_ALL, 0xff102030, 1.0f, 7);
	D3DDevice_Clear(0, NULL, CLEAR_DEPTH, 0, 0.0f, 9);
	begun = passes_since();
	DWORD const depths_alone = surface_word_at(depth, FAR_X, FAR_Y);
	D3DDevice_Clear(0, NULL, CLEAR_STENCIL, 0, 1.0f, 9);
	TEST_CHECK("merge", "a clear of the depths alone keeps the stencils, and one of the stencils the depths",
		(!check_pass_count || begun <= 1) && depths_alone == 0x00000007 && surface_word_at(depth, FAR_X, FAR_Y) == 0x00000009 &&
		surface_word_at(back, FAR_X, FAR_Y) == 0xff102030);
}

/* A counted quad must cover at least one pixel and cannot cover more than the frame. */
static constexpr bool valid_pixel_count(UINT pixels)
{
	return pixels > 0 && pixels <= WIDTH * HEIGHT;
}

static_assert(!valid_pixel_count(0) && valid_pixel_count(1) && valid_pixel_count(WIDTH * HEIGHT) &&
	!valid_pixel_count(WIDTH * HEIGHT + 1) && !valid_pixel_count(FAILED_PIXEL_COUNT), "Visibility count bounds and failed query");

static void counted_draws(bool check_pass_count)
{
	enum { DRAWS_COUNTED = 40 };
	unsigned long begun;
	D3DDevice_Swap(0);
	passes_since();
	D3DDevice_Clear(0, NULL, CLEAR_ALL, 0xff102030, 1.0f, 0);
	for (int i = 0; i < DRAWS_COUNTED; i++)
	{
		counted_quad(20 + i);
		random_quad();
	}
	begun = passes_since();
	int seen = 0;
	for (int i = 0; i < DRAWS_COUNTED; i++)
		seen += valid_pixel_count(count_of(20 + i));
	TEST_CHECK("merge", "forty draws counted by a visibility test each, with others between: one pass, and a count of each",
		(!check_pass_count || !port_vulkan_queries_precise() || begun == 1) && seen == DRAWS_COUNTED);
}

static void clears_of_other_targets(void)
{
	/* the small target's pixels are the texture of a square of the frame */
	D3DDevice_Swap(0);
	D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0xff000000, 1.0f, 0);
	D3DDevice_SetRenderTarget(small_level[0], NULL);
	D3DDevice_SetViewport(&little_view);
	D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0xff405060, 1.0f, 0);
	D3DDevice_SetRenderTarget(back, depth);
	D3DDevice_SetViewport(&whole_view);
	D3DDevice_SetTexture(0, small_texture[0]);
	quad(200, 200, 300, 300, 0.5f, 0xffffffff);
	D3DDevice_SetTexture(0, textures[0]);
	TEST_CHECK("merge", "a target cleared, drawn into by nothing and read as a texture: the clear's colour",
		surface_word_at(back, 250, 250) == 0xff000000 + 0x405060 + ADDED);

	/* a depth buffer larger than the target drawn with it */
	D3DDevice_Swap(0);
	set_part(PART_DEPTH_TEST, 1);
	D3DDevice_Clear(0, NULL, CLEAR_DEPTH | CLEAR_STENCIL, 0, 1.0f, 5);
	D3DDevice_SetRenderTarget(small_level[0], depth);
	D3DDevice_SetViewport(&little_view);
	quad(0, 0, 10, 10, 0.5f, 0xffffffff);
	D3DDevice_SetRenderTarget(back, depth);
	D3DDevice_SetViewport(&whole_view);
	TEST_CHECK("merge", "a depth buffer cleared, then drawn with on a smaller target: cleared all over",
		surface_word_at(depth, FAR_X, FAR_Y) == 0xffffff05 && surface_word_at(depth, 5, 5) <= MAX_HALF_DEPTH_WORD &&
		surface_word_at(depth, SMALL, 5) == 0xffffff05);
}

/* Check what clears and draws leave in the targets and how many render passes they use.
   Check the clear values inside part_view and outside it, away from the draws.

   A driver that draws tile by tile loads and stores the whole target at the start
   and end of a pass. A separate pass for a clear or a counted draw costs extra.
   Check pass counts only when Vulkan runs without the software comparison,
   which reads the images back between operations. For counted draws, also
   require precise visibility queries before checking for a single pass. */
static void clears_and_passes(void)
{
	bool const check_pass_count = port_vulkan_on() && !port_vulkan_checking();
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
	D3DDevice_SetRenderTarget(back, depth);
	for (int i = 0; i < PARTS; i++)
		set_part(i, i == PART_DEPTH_TEST);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	clears_among_draws(check_pass_count);
	clears_in_a_row(check_pass_count);
	counted_draws(check_pass_count);
	clears_of_other_targets();
	filled_and_passes(check_pass_count);
	D3DDevice_Swap(0);
	D3DResource_Release(back);
}

/* the tests' textures: two of 4 by 4 texels of random colours, and two that are targets as well */
static void make_textures(void)
{
	seed = 20261222;
	for (int t = 0; t < 2; t++)
	{
		D3DLOCKED_RECT locked;
		textures[t] = D3DDevice_CreateTexture2(4, 4, 1, 1, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
		D3DTexture_LockRect(textures[t], 0, &locked, NULL, 0);
		for (int i = 0; i < 16; i++)
			((DWORD *)locked.pBits)[i] = 0xff000000u | next();
		D3DTexture_UnlockRect(textures[t], 0);
	}
	for (int t = 0; t < 2; t++)
	{
		small_texture[t] = D3DDevice_CreateTexture2(SMALL, SMALL, 1, 1, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
		small_level[t] = D3DTexture_GetSurfaceLevel2(small_texture[t], 0);
	}
}

/* Extend the visibility count hash with the pixels of both small textures
   and return the resulting hash. */
static DWORD small_textures_sum(DWORD sum)
{
	for (int t = 0; t < 2; t++)
	{
		D3DLOCKED_RECT locked;
		D3DTexture_LockRect(small_texture[t], 0, &locked, NULL, 0);
		for (int i = 0; i < SMALL * SMALL; i++)
			sum = checksum_step(sum, ((DWORD const *)locked.pBits)[i]);
		D3DTexture_UnlockRect(small_texture[t], 0);
	}
	return sum;
}

/* Draw a scene twice, first with merging on and then with it off. Check that the pixels, depths,
   stencils and visibility counts are the same and that exactly the expected draws merge. */
static void scene_both_ways(int number)
{
	struct scene_result
	{
		DWORD frame, depths, textures_and_counts;
		int pixels_drawn, depths_drawn;
	} results[2];
	int alike = 0;
	enum { COMMANDS, DRAWS_ADDED, TRIANGLES_ADDED, MERGE_COUNTS };
	unsigned long long counts[3][MERGE_COUNTS];
	port_vulkan_merge_counts(counts[0]);
	for (int run = 0; run < 2; run++)
	{
		scene_result &result = results[run];
		int const kept = port_vulkan_merge_choose(run == 0);
		D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
		alike = scene((DWORD)number, &result.textures_and_counts);
		result.frame = checksum(back, &result.pixels_drawn);
		result.depths = checksum(depth, &result.depths_drawn);
		result.textures_and_counts = small_textures_sum(result.textures_and_counts);
		D3DDevice_Swap(0);
		D3DResource_Release(back);
		port_vulkan_merge_choose(kept);
		port_vulkan_merge_counts(counts[1 + run]);
	}
	scene_result const &merged = results[0], &separate = results[1];
	unsigned long const given = (unsigned long)(counts[1][COMMANDS] - counts[0][COMMANDS]);
	unsigned long const added = (unsigned long)(counts[1][DRAWS_ADDED] - counts[0][DRAWS_ADDED]);
	unsigned long const every = (unsigned long)(counts[2][COMMANDS] - counts[1][COMMANDS]);
	printf("merge %d: %lu draws in %lu commands, %lu added to the one before (%d follow a like one); %d pixels and %d "
		"depths drawn; %08lx %08lx %08lx\n", number, every, given, added, alike, merged.pixels_drawn, merged.depths_drawn,
		(unsigned long)merged.frame, (unsigned long)merged.depths, (unsigned long)merged.textures_and_counts);
	TEST_CHECK("merge", "the same pixels (of the frame and of two textures), depths, stencils and visibility counts with "
		"the like draws made as one and with every draw its own",
		merged.frame == separate.frame && merged.depths == separate.depths &&
		merged.textures_and_counts == separate.textures_and_counts &&
		merged.pixels_drawn > WIDTH * HEIGHT / 2 && merged.depths_drawn > WIDTH * HEIGHT / 2);
	TEST_CHECK("merge", "each draw that follows one of the same state is added to it and no other, and none with the "
		"switch at 0", added == (unsigned long)alike && given + added == every && added > DRAWS / 3 &&
		counts[2][DRAWS_ADDED] == counts[1][DRAWS_ADDED]);
}

/* Check that each draw has its texture's color although the backend lets textures
   go to make room for others, sooner and sooner after their draws. The numbers of
   textures below are for a backend with room for 256. test.py sets that room with
   HALO2_PORT_VULKAN_TEXTURE_ROOM. Unset, it is 1,024. */
static void textures_let_go(void)
{
	enum { TEXTURE_DRAIN = 7 };   /* PORT_DRAIN_TEXTURE in vulkan/queries.h */
	bool const vulkan = port_vulkan_on();
	port_vulkan_waits before, after;
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
	for (int part = 0; part < PARTS; part++)
		set_part(part, 0);
	D3DDevice_SetViewport(&whole_view);
	D3DResource_Release(back);
	port_vulkan_waits_of(&before);
	bool right = many_textures(0, 0, 420, 60);
	port_vulkan_waits_of(&after);
	printf("420 textures, 60 a frame: %lu let go with nothing left that reads them, %lu once their draws were "
		"finished, %lu once everything was\n", after.lets[0] - before.lets[0], after.lets[1] - before.lets[1],
		after.lets[2] - before.lets[2]);
	TEST_CHECK("merge", "more textures than the backend keeps, each let go some frames after its draw: every draw has "
		"its texture's colour, and the host is not waited for", right && (!vulkan || (after.lets[0] - before.lets[0] > 100 &&
		after.lets[2] == before.lets[2] && after.drains[TEXTURE_DRAIN] == before.drains[TEXTURE_DRAIN])));
	before = after;
	/* 254 and the texture the draws before them read nearly fill the
	   table, so the next frame lets go textures the frame just given reads */
	right = many_textures(1, 0, 762, 254);
	port_vulkan_waits_of(&after);
	printf("762 textures, 254 a frame: %lu, %lu, %lu\n", after.lets[0] - before.lets[0], after.lets[1] - before.lets[1],
		after.lets[2] - before.lets[2]);
	TEST_CHECK("merge", "let go the frame after its draw: that frame alone is waited for", right && (!vulkan ||
		(after.lets[0] - before.lets[0] + after.lets[1] - before.lets[1] >= 762 && after.lets[2] == before.lets[2])));
	before = after;
	right = many_textures(1, 762, 262, 262);
	port_vulkan_waits_of(&after);
	printf("262 textures in one frame: %lu, %lu, %lu\n", after.lets[0] - before.lets[0], after.lets[1] - before.lets[1],
		after.lets[2] - before.lets[2]);
	TEST_CHECK("merge", "let go in the frame of its draw: everything given is finished first", right && (!vulkan ||
		after.lets[2] - before.lets[2] >= 1));
	TEST_CHECK("merge", "and none is let go while a draw not finished yet may read it", after.lets[3] == 0);
}

/* Return true if no frame differed and, with comparison on, at least one frame was checked. */
static bool frames_match(unsigned long const before[8], unsigned long const after[8])
{
	return after[PORT_BACKEND_FRAMES_DIFFERENT] == before[PORT_BACKEND_FRAMES_DIFFERENT] &&
		(!port_vulkan_checking() || after[PORT_BACKEND_FRAMES_CHECKED] > before[PORT_BACKEND_FRAMES_CHECKED]);
}

/* Check that the sampled squares and tiny triangles draw as expected.
   Small rounding errors can change which texel a pixel reads.
   When the software comparison is on, require it to check each scene
   and report no differences. */
static void squares_and_triangles(void)
{
	unsigned long before[8], after[8];
	port_backend_counts(before);
	bool drawn = sampled_squares();
	port_backend_counts(after);
	TEST_CHECK("merge", "96 squares whose texel reads each have their own address modes, filters, levels and bias, 32 of a volume: "
		"all drawn, and with the backend's check the software path's picture", drawn && frames_match(before, after));
	port_backend_counts(before);
	drawn = small_triangles();
	port_backend_counts(after);
	TEST_CHECK("merge", "3,072 triangles of a few pixels, whose texels change with the last bits of their edges: drawn, and "
		"with the backend's check the software path's picture", drawn && frames_match(before, after));
}

int main()
{
	D3DPRESENT_PARAMETERS parameters = present_parameters(WIDTH, HEIGHT);
	void *device = NULL;
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters,
		(D3DDevice **)&device);
	if (!device)
	{
		printf("FAIL merge no device\n");
		return 1;
	}
	printf("backend %s\n", port_backend_name());
	D3DDevice_GetDepthStencilSurface(&depth);
	make_textures();
	for (int number = 0; number < SCENES; number++)
		scene_both_ways(number);
	textures_let_go();
	squares_and_triangles();
	clears_and_passes();
	unsigned long counts[8];
	port_backend_counts(counts);
	printf("frames checked %lu, different %lu\n", counts[PORT_BACKEND_FRAMES_CHECKED], counts[PORT_BACKEND_FRAMES_DIFFERENT]);
	printf("done %d failures\n", test_failures);
	return test_end();
}
