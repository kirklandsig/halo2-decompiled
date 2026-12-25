/* port/graphics/merge_test.cpp: draws next to each other with the same state made as one (vulkan/like_draws.h's
   port_vk_held_takes). A scene of many small quads, each blended over what is under it, so the order they are
   drawn in shows. Between two draws the state stays as it is (two times in three), or one part of it changes:
   the viewport, the texture, its filter, the pixel program's constant, the blend's factors, its constant
   colour, the depth test, the stencil test and its reference, the colour write mask; or something else comes
   between them: a clear of a small rectangle, of all channels or of some, a draw into each of two textures of
   one size, or a draw a visibility test counts. Each scene is drawn with the merging and again with every draw
   its own command: the two pictures, the two depth and stencil buffers, the textures' pixels and the tests'
   counts must be the same, and the draws added to the one before them must be exactly those that follow a draw
   of the same state (counted here as they are given), none with the merging off. Last, more textures than the
   backend keeps images for, each read by one draw: the ones let go to make room must still be there for the
   draws that read them; one picture of 96 squares whose texel reads all differ, for the shaders that hold those
   as constants; one of small triangles whose texels change with the last bits of their edges; and how many
   render passes the backend takes for clears, draws and textures that come in between, with what each left.
   test.py runs it on the Vulkan backend and there with the backend's check, where the memory's twin of each
   draw is the software path's own and each presented frame is compared. */

#include "test_drawing.h"

enum
{
	WIDTH = 640, HEIGHT = 480,
	DRAWS = 1500, SCENES = 3,
	PARTS = 10,          /* the parts of the state that change */
	SMALL = 64           /* the texture drawn into */
};

/* a quad of the window's places, blended by its colour's alpha */
static void quad(float x0, float y0, float x1, float y1, float z, DWORD color)
{
	float const xs[4] = { x0, x1, x1, x0 }, ys[4] = { y0, y0, y1, y1 };
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
	{
		D3DDevice_SetVertexDataColor(9, color);
		D3DDevice_SetVertexData4f(2, i == 1 || i == 2 ? 1.0f : 0.0f, i >= 2 ? 1.0f : 0.0f, 0.0f, 1.0f);
		D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (xs[i] - 320.0f) / 320.0f, (240.0f - ys[i]) / 240.0f, z, 1.0f);
	}
	D3DDevice_End();
}

/* a quad anywhere, some of it always inside both viewports (part 0), so
   that every quad is drawn */
static void random_quad(void)
{
	float const x = (float)(20 + next() % 510), y = (float)(10 + next() % 410);
	quad(x, y, x + 24 + next() % 50, y + 24 + next() % 50, 0.1f + (next() % 80) / 100.0f, 0x60000000u | (next() >> 8));
}

static D3DTexture *textures[2], *small_texture[2];
static D3DSurface *small_level[2], *back, *depth;

static void sampler_states(DWORD filter)
{
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSU, 3);
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSV, 3);
	D3DDevice_SetTextureStageState(0, D3DTSS_MAGFILTER, filter);
	D3DDevice_SetTextureStageState(0, D3DTSS_MINFILTER, filter);
	D3DDevice_SetTextureStageState(0, D3DTSS_MIPFILTER, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_MAXANISOTROPY, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_MIPMAPLODBIAS, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_MAXMIPLEVEL, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_COLORSIGN, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_ALPHAKILL, 0);
}

/* the state's parts, each 0 or 1 */
static void set_part(int part, int value)
{
	/* the final combiner's sum: the texture's colour times the vertex
	   colour, plus the constant; its alpha the vertex colour's (V0) */
	static D3DPIXELSHADERDEF program[2];
	switch (part)
	{
	case 0:
	{
		D3DVIEWPORT8 whole = { 0, 0, WIDTH, HEIGHT, 0.0f, 1.0f }, inner = { 40, 30, 500, 400, 0.0f, 1.0f };
		D3DDevice_SetViewport(value ? &inner : &whole);
		break;
	}
	case 1:
		D3DDevice_SetTexture(0, textures[value]);
		break;
	case 3:
		program[value].PSTextureModes = 1;
		program[value].PSCombinerCount = 0x11100;
		program[value].PSFinalCombinerInputsABCD = 0x08040001;
		program[value].PSFinalCombinerInputsEFG = 0x1400;
		program[value].PSFinalCombinerConstant0 = value ? 0xff081830 : 0xff301008;
		D3DDevice_SetPixelShaderProgram(&program[value]);
		break;
	case 2:
		sampler_states(value ? D3DTEXF_POINT : D3DTEXF_LINEAR);
		break;
	case 4:
		D3DDevice_SetRenderState(D3DRS_SRCBLEND, value ? 32769 : 770);
		D3DDevice_SetRenderState(D3DRS_DESTBLEND, value ? 32770 : 771);
		break;
	case 5:
		D3DDevice_SetRenderState(D3DRS_BLENDCOLOR, value ? 0x40a06020 : 0xc02060a0);
		break;
	case 6:
		D3DDevice_SetRenderState(D3DRS_ZENABLE, value);
		D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
		D3DDevice_SetRenderState(D3DRS_ZFUNC, 0x203);
		break;
	case 7:
		D3DDevice_SetRenderState(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
		D3DDevice_SetRenderState(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
		D3DDevice_SetRenderState(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
		D3DDevice_SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE);
		D3DDevice_SetRenderState(D3DRS_STENCILMASK, 255);
		D3DDevice_SetRenderState(D3DRS_STENCILWRITEMASK, 255);
		D3DDevice_SetRenderState(D3DRS_STENCILREF, value ? 5 : 9);
		break;
	case 8:
		D3DDevice_SetRenderState(D3DRS_STENCILENABLE, value);
		break;
	default:
		D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, value ? 0x1000101 : 0x1010101);
		break;
	}
}

/* a draw a visibility test counts (frames_test.cpp's, as visibility_slots_draw
   makes one), its pixels written like any other's */
static void counted_quad(DWORD index)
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
	random_quad();
	D3DDevice_EndVisibilityTest(index);
}

/* and its count */
static UINT count_of(DWORD index)
{
	UINT pixels = 0xffffffffu;
	ULONGLONG timestamp = 0;
	return D3DDevice_GetVisibilityTestResult(index, &pixels, &timestamp) == S_OK ? pixels : 0xfffffffeu;
}

/* the scene; the draws that follow one of the same state with nothing
   between them, and the sum over the visibility tests' counts */
static int scene(DWORD number, DWORD *counted)
{
	int state[PARTS], alike = 0;
	bool after = false;   /* the draw before is one a like draw goes into */
	D3DVIEWPORT8 whole = { 0, 0, WIDTH, HEIGHT, 0.0f, 1.0f };
	seed = 0x9e3779b9u + number * 7919u;
	*counted = 2166136261u;
	for (int t = 0; t < 2; t++)
	{
		D3DVIEWPORT8 view = { 0, 0, SMALL, SMALL, 0.0f, 1.0f };
		D3DDevice_SetRenderTarget(small_level[t], NULL);
		D3DDevice_SetViewport(&view);   /* (the clear stays in it) */
		D3DDevice_Clear(0, NULL, 0xf0, 0xff203040, 1.0f, 0);
	}
	D3DDevice_SetRenderTarget(back, depth);
	D3DDevice_SetViewport(&whole);
	D3DDevice_Clear(0, NULL, 0xf3, 0xff203040, 1.0f, 0);
	load_own_program(texture_program, 1);
	set_window_constants(WIDTH, HEIGHT, DEPTH_STEPS);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_BLENDOP, 32774);
	for (int part = 0; part < PARTS; part++)
		set_part(part, state[part] = 0);
	for (int i = 0; i < DRAWS; i++)
	{
		DWORD const what = next() % 64;
		if (what < 20)
		{
			/* one part changes (the reference only while there is a
			   stencil test: without one it is no part of the draw's) */
			int const part = what % PARTS == 7 && !state[8] ? 8 : (int)(what % PARTS);
			set_part(part, state[part] ^= 1);
			after = false;
		}
		else if (what == 20 || what == 21)
		{
			/* a clear of a small rectangle: every channel, or two */
			D3DVIEWPORT8 view = { 60 + next() % 400, 50 + next() % 300, 24, 16, 0.0f, 1.0f };
			D3DDevice_SetViewport(&view);
			D3DDevice_Clear(0, NULL, what == 20 ? 0xf0 : 0x50, 0xff000000u | (next() >> 8), 1.0f, 0);
			set_part(0, state[0]);
			after = false;
		}
		else if (what == 22)
		{
			/* a draw into one texture, the same into another, and back:
			   nothing but the target differs between the two */
			D3DVIEWPORT8 view = { 0, 0, SMALL, SMALL, 0.0f, 1.0f };
			for (int t = 0; t < 2; t++)
			{
				D3DDevice_SetRenderTarget(small_level[t], NULL);
				D3DDevice_SetViewport(&view);
				quad(8.0f + 4 * t, 8, 40, 40, 0.5f, 0x60000000u | (next() >> 8));
			}
			D3DDevice_SetRenderTarget(back, depth);
			set_part(0, state[0]);
			after = false;
		}
		else if (what == 23)
		{
			counted_quad(number * 3);
			*counted = (*counted ^ count_of(number * 3)) * 16777619u;
			after = false;
		}
		random_quad();
		alike += after;
		after = true;
	}
	return alike;
}

static DWORD checksum(D3DSurface *surface, int *drawn)
{
	int changed = 0;
	D3DLOCKED_RECT locked;
	DWORD sum = 2166136261u;
	D3DSurface_LockRect(surface, &locked, NULL, 0);
	for (int y = 0; y < HEIGHT; y++)
	{
		DWORD const *row = (DWORD const *)((BYTE const *)locked.pBits + y * locked.Pitch);
		for (int x = 0; x < WIDTH; x++)
		{
			sum = (sum ^ row[x]) * 16777619u;
			changed += row[x] != *(DWORD const *)locked.pBits;
		}
	}
	*drawn = changed;
	D3DSurface_UnlockRect(surface);
	return sum;
}

/* count textures of one colour each, made anew, each read by one draw into
   a square of two pixels of a small texture (from its square first on),
   frame of them between two presents, with draws before them in each frame
   that keep the host busy; whether every square has its texture's colour */
static bool many_textures(int target, int first, int count, int frame)
{
	enum { ACROSS = SMALL / 2 };
	static D3DTexture *many[1024];
	static DWORD colors[1024];
	D3DVIEWPORT8 view = { 0, 0, SMALL, SMALL, 0.0f, 1.0f }, whole = { 0, 0, WIDTH, HEIGHT, 0.0f, 1.0f };
	D3DLOCKED_RECT locked;
	bool right = true;
	for (int i = 0; i < count; i++)
	{
		many[i] = D3DDevice_CreateTexture2(4, 4, 1, 1, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
		colors[i] = 0xff000000u | (next() & 0x7f7f7f);
		D3DTexture_LockRect(many[i], 0, &locked, NULL, 0);
		for (int k = 0; k < 16; k++)
			((DWORD *)locked.pBits)[k] = colors[i];
		D3DTexture_UnlockRect(many[i], 0);
	}
	for (int i = 0; i < count; i += frame)
	{
		D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
		D3DDevice_SetRenderTarget(back, depth);
		D3DDevice_SetViewport(&whole);
		D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
		D3DDevice_SetTexture(0, textures[0]);
		for (int q = 0; q < 200; q++)
			quad(0, 0, WIDTH, HEIGHT, 0.5f, 0x60123456u + q);
		D3DDevice_SetRenderTarget(small_level[target], NULL);
		D3DDevice_SetViewport(&view);
		D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
		for (int k = i; k < i + frame && k < count; k++)
		{
			float const x = (float)((first + k) % ACROSS * 2), y = (float)((first + k) / ACROSS * 2);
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
		/* (small_texture is swizzled like every texture: its first two
		   coordinates' bits taken in turn) */
		DWORD const x = (DWORD)((first + i) % ACROSS * 2), y = (DWORD)((first + i) / ACROSS * 2);
		DWORD at = 0;
		for (int b = 0; b < 6; b++)
			at |= (x >> b & 1) << 2 * b | (y >> b & 1) << (2 * b + 1);
		right = right && ((DWORD *)locked.pBits)[at] == colors[i] + 0x301008u;
	}
	D3DTexture_UnlockRect(small_texture[target], 0);
	D3DDevice_SetTexture(0, textures[0]);
	for (int i = 0; i < count; i++)
		D3DResource_Release(many[i]);
	return right;
}

/* the sampled squares: how many, a side of one, how many in a row of them, and their textures' levels */
enum { SQUARES = 96, SQUARE_SIZE = 46, SQUARES_ACROSS = 13, LEVELS = 4 };

/* a texel of a random colour that hides nothing */
static DWORD random_texel(void)
{
	return 0xff000000u | (next() & 0x7f7f7f);
}

/* the volume, the texture of four levels and the one of rows, every texel with a colour of its own */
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
	D3DTexture *rows = D3DDevice_CreateTexture2(7, 5, 1, 1, 0, (D3DFORMAT)0x12, D3DRTYPE_TEXTURE);
	D3DLOCKED_RECT locked;
	D3DTexture_LockRect(rows, 0, &locked, NULL, 0);
	for (int y = 0; y < 5; y++)
		for (int x = 0; x < 7; x++)
			((DWORD *)((BYTE *)locked.pBits + y * locked.Pitch))[x] = random_texel();
	D3DTexture_UnlockRect(rows, 0);
	return rows;
}

/* square i's texel reads: its address modes, filters, and on a texture with levels their choice */
static void square_sampler(int i, bool of_rows)
{
	static float const biases[3] = { 0.0f, 1.0f, -0.75f };
	sampler_states(1);
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSU, 1 + (i & 3));
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSV, 1 + (i >> 2 & 3));
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSW, 1 + ((i >> 1 ^ i >> 3) & 3));
	D3DDevice_SetTextureStageState(0, D3DTSS_BORDERCOLOR, 0xff205080u);
	/* (each pair of address modes under both filters, both ways) */
	D3DDevice_SetTextureStageState(0, D3DTSS_MAGFILTER, 1 + ((i >> 4 ^ i) & 1));
	D3DDevice_SetTextureStageState(0, D3DTSS_MINFILTER, 1 + ((i >> 5 ^ i >> 1) & 1));
	if (!of_rows)
	{
		DWORD word;
		memcpy(&word, &biases[i / 6 % 3], sizeof(word));
		D3DDevice_SetTextureStageState(0, D3DTSS_MIPFILTER, i % 3);
		D3DDevice_SetTextureStageState(0, D3DTSS_MAXMIPLEVEL, i / 3 & 1);
		D3DDevice_SetTextureStageState(0, D3DTSS_MIPMAPLODBIAS, word);
	}
}

static void sampled_square(int i, bool of_rows)
{
	float const left = (float)(i % SQUARES_ACROSS * (SQUARE_SIZE + 3) + 1), top = (float)(i / SQUARES_ACROSS * (SQUARE_SIZE + 3) + 1);
	float const xs[4] = { left, left + SQUARE_SIZE, left + SQUARE_SIZE, left };
	float const ys[4] = { top, top, top + SQUARE_SIZE, top + SQUARE_SIZE };
	float const far_w = i % 5 ? 4.0f : 1.0f;
	square_sampler(i, of_rows);
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int k = 0; k < 4; k++)
	{
		float const w = k == 1 || k == 2 ? far_w : 1.0f;
		float const u = k == 1 || k == 2 ? 2.4f : -1.3f, v = k >= 2 ? 2.2f : -1.6f;
		D3DDevice_SetVertexDataColor(9, 0xffffffffu);
		D3DDevice_SetVertexData4f(2, of_rows ? u * 7 : u, of_rows ? v * 5 : v,
			k & 1 ? 1.9f : -0.8f, 1.0f);
		D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (xs[k] - 320.0f) / 320.0f * w, (240.0f - ys[k]) / 240.0f * w, 0.5f * w, w);
	}
	D3DDevice_End();
}

/* whether each square shows more than a few colours */
static bool squares_have_colours(void)
{
	D3DLOCKED_RECT locked;
	bool right = true;
	D3DSurface_LockRect(back, &locked, NULL, 0);
	for (int i = 0; i < SQUARES; i++)
	{
		int const left = i % SQUARES_ACROSS * (SQUARE_SIZE + 3) + 1, top = i / SQUARES_ACROSS * (SQUARE_SIZE + 3) + 1;
		int changes = 0;
		for (int y = top; y < top + SQUARE_SIZE; y++)
			for (int x = left + 1; x < left + SQUARE_SIZE; x++)
			{
				DWORD const *at = (DWORD const *)((BYTE const *)locked.pBits + y * locked.Pitch) + x;
				changes += at[0] != at[-1];
			}
		right = right && changes > 60;
	}
	D3DSurface_UnlockRect(back);
	return right;
}

/* 96 squares, each with its own texel reads: every pair of the first two
   address modes four times, on a texture of four levels (three times in four;
   its filters, mip filter, level bias and largest level taken in turn) and on
   one of rows whose sizes are no powers of two, then twice more on a volume of
   four levels with a third address mode in turn; most lean into the depth, so
   that the level changes from pixel to pixel and the shader works it out. Every
   texel has a colour of its own, and every coordinate goes past both edges.
   Presented, so that the backend's check compares the picture with the software
   path's; whether each square shows more than a few colours */
static bool sampled_squares(void)
{
	/* the program of set_part's third part with a volume's texture mode */
	static D3DPIXELSHADERDEF volumes;
	D3DVIEWPORT8 whole = { 0, 0, WIDTH, HEIGHT, 0.0f, 1.0f };
	D3DVolumeTexture *volume = random_volume();
	D3DTexture *mipped = random_mipped(), *rows = random_rows();
	volumes.PSTextureModes = 2;
	volumes.PSCombinerCount = 0x11100;
	volumes.PSFinalCombinerInputsABCD = 0x08040001;
	volumes.PSFinalCombinerInputsEFG = 0x1400;
	volumes.PSFinalCombinerConstant0 = 0xff301008;
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
	D3DDevice_SetRenderTarget(back, depth);
	D3DDevice_SetViewport(&whole);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_Clear(0, NULL, 0xf0, 0xff000000u, 1.0f, 0);
	for (int i = 0; i < SQUARES; i++)
	{
		bool const of_rows = i >= 48 && i < 64, of_volume = i >= 64;
		if (i == 64)
			D3DDevice_SetPixelShaderProgram(&volumes);
		D3DDevice_SetTexture(0, of_volume ? (D3DBaseTexture *)volume : of_rows ? rows : mipped);
		sampled_square(i, of_rows);
	}
	bool const right = squares_have_colours();
	D3DDevice_Swap(0);
	D3DResource_Release(back);
	set_part(3, 0);
	sampler_states(1);
	D3DDevice_SetTexture(0, textures[0]);
	D3DResource_Release(mipped);
	D3DResource_Release(rows);
	D3DResource_Release(volume);
	return right;
}

/* 3,072 triangles of a few pixels, each corner at a w of its own, with
   coordinates that cross a texture of 64 by 64 random texels over a hundred
   times, read unfiltered. A pixel's texel is right only where the shader's
   edges are right to their last bits: on a triangle of three pixels the lowest
   eight bits of an edge move the place by a texel and more. Presented, so that
   the backend's check compares the picture with the software path's; whether
   most triangles drew something */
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
	D3DDevice_Clear(0, NULL, 0xf0, 0xff000000u, 1.0f, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	D3DDevice_SetTexture(0, noise);
	sampler_states(1);
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSU, 1);
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSV, 1);
	D3DDevice_Begin(D3DPT_TRIANGLELIST);
	for (int i = 0; i < ACROSS * DOWN; i++)
		for (int k = 0; k < 3; k++)
		{
			/* (the corners turn round the cell's middle, 2 to 5 pixels from it) */
			static float const turn[3][2] = { { -0.6f, -1.0f }, { 1.0f, 0.1f }, { -0.5f, 0.9f } };
			float const reach = 2.0f + (float)(next() % 768) / 256.0f, w = 1.0f + (float)(next() % 768) / 256.0f;
			float const x = (float)(i % ACROSS * CELL + CELL / 2) + turn[k][0] * reach;
			float const y = (float)(i / ACROSS * CELL + CELL / 2) + turn[k][1] * reach;
			D3DDevice_SetVertexDataColor(9, 0xffffffffu);
			D3DDevice_SetVertexData4f(2, (float)(next() % 25600) / 128.0f, (float)(next() % 25600) / 128.0f, 0.0f, 1.0f);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (x - 320.0f) / 320.0f * w, (240.0f - y) / 240.0f * w, 0.5f * w, w);
		}
	D3DDevice_End();
	D3DSurface_LockRect(back, &locked, NULL, 0);
	for (int i = 0; i < ACROSS * DOWN; i++)
		drawn += (((DWORD const *)((BYTE const *)locked.pBits + (i / ACROSS * CELL + CELL / 2) * locked.Pitch))
			[i % ACROSS * CELL + CELL / 2] & 0xffffff) != 0;
	D3DSurface_UnlockRect(back);
	D3DDevice_Swap(0);
	D3DResource_Release(back);
	sampler_states(1);
	D3DDevice_SetTexture(0, textures[0]);
	D3DResource_Release(noise);
	printf("small triangles: %d of %d drew their cell's middle\n", drawn, ACROSS * DOWN);
	return drawn > ACROSS * DOWN * 3 / 4;
}

/* a word of a surface in rows: a pixel, or a depth and a stencil */
static DWORD word_at(D3DSurface *surface, int x, int y)
{
	D3DLOCKED_RECT locked;
	D3DSurface_LockRect(surface, &locked, NULL, 0);
	DWORD const word = ((DWORD const *)((BYTE const *)locked.pBits + y * locked.Pitch))[x];
	D3DSurface_UnlockRect(surface);
	return word;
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

/* a texture of one colour, made or written anew */
static void paint(D3DTexture *texture, DWORD color)
{
	D3DLOCKED_RECT locked;
	D3DTexture_LockRect(texture, 0, &locked, NULL, 0);
	for (int i = 0; i < 16; i++)
		((DWORD *)locked.pBits)[i] = color;
	D3DTexture_UnlockRect(texture, 0);
}

/* Textures that come in the middle of a frame, each filled at the draw that
   reads it first: in the draws' one pass. The last is then written anew, and
   the draw before that must keep the old colour */
static void filled_and_passes(bool counts)
{
	enum { COUNT = 30 };
	D3DTexture *coming[COUNT];
	bool right = true;
	for (int i = 0; i < COUNT; i++)
		paint(coming[i] = D3DDevice_CreateTexture2(4, 4, 1, 1, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE), 0xff000000 + 0x030201 * i);
	D3DDevice_Swap(0);
	passes_since();
	D3DDevice_Clear(0, NULL, 0xf3, 0xff102030, 1.0f, 0);
	for (int i = 0; i < COUNT; i++)
	{
		D3DDevice_SetTexture(0, coming[i]);
		quad(20.0f * i, 0, 20.0f * i + 20, 20, 0.5f, 0xffffffff);
	}
	unsigned long const begun = passes_since();
	paint(coming[COUNT - 1], 0xff405060);
	quad(0, 40, 20, 60, 0.5f, 0xffffffff);
	for (int i = 0; i < COUNT; i++)
		right = right && word_at(back, 20 * i + 10, 10) == 0xff301008 + 0x030201 * i;
	TEST_CHECK("merge", "thirty textures that come in a frame, each at its draw: one pass", right && (!counts || begun == 1));
	TEST_CHECK("merge", "one written anew between two draws that read it: each has its own colour",
		word_at(back, 10, 50) == 0xff301008 + 0x405060 && word_at(back, 20 * COUNT - 10, 10) == 0xff301008 + 0x030201 * (COUNT - 1));
	D3DDevice_SetTexture(0, textures[0]);
	for (int i = 0; i < COUNT; i++)
		D3DResource_Release(coming[i]);
}

/* places in the frame of clears_and_passes: one that no draw reaches, and one inside part_view */
enum { FAR_X = 630, FAR_Y = 470, IN_X = 110, IN_Y = 90 };
static D3DVIEWPORT8 whole_view = { 0, 0, WIDTH, HEIGHT, 0.0f, 1.0f }, part_view = { 100, 80, 40, 30, 0.0f, 1.0f };
static D3DVIEWPORT8 upper_view = { 0, 0, WIDTH, HEIGHT / 2, 0.0f, 1.0f }, little_view = { 0, 0, SMALL, SMALL, 0.0f, 1.0f };

/* (counts, here and below: whether the passes are the drawing's own, and not the check's as well) */
static void clears_among_draws(bool counts)
{
	unsigned long begun;
	D3DDevice_Swap(0);
	passes_since();
	D3DDevice_Clear(0, NULL, 0xf3, 0xff102030, 1.0f, 7);
	quad(200, 200, 300, 300, 0.5f, 0xffffffff);
	begun = passes_since();
	TEST_CHECK("merge", "a frame's clears of the colours and the depths and the draw after them: one pass, the rest of both as cleared",
		(!counts || begun == 1) && word_at(back, FAR_X, FAR_Y) == 0xff102030 && word_at(depth, FAR_X, FAR_Y) == 0xffffff07 &&
		word_at(back, 250, 250) != 0xff102030 && word_at(depth, 250, 250) < 0x80000100);

	D3DDevice_Swap(0);
	passes_since();
	quad(200, 200, 300, 300, 0.5f, 0xffffffff);
	D3DDevice_Clear(0, NULL, 0xf3, 0xff405060, 1.0f, 3);
	quad(300, 300, 400, 400, 0.5f, 0xffffffff);
	D3DDevice_SetViewport(&part_view);
	D3DDevice_Clear(0, NULL, 0xf1, 0xff708090, 0.0f, 0);
	D3DDevice_SetViewport(&whole_view);
	quad(400, 300, 500, 400, 0.5f, 0xffffffff);
	begun = passes_since();
	TEST_CHECK("merge", "clears of everything and of a rectangle between draws: in the draws' pass, in the order they were made",
		(!counts || begun == 1) && word_at(back, 250, 250) == 0xff405060 && word_at(depth, 250, 250) == 0xffffff03 &&
		word_at(back, 350, 350) != 0xff405060 && word_at(back, 450, 350) != 0xff405060 &&
		word_at(back, IN_X, IN_Y) == 0xff708090 && word_at(depth, IN_X, IN_Y) == 0x00000003);
}

/* clears with no draw between them */
static void clears_in_a_row(bool counts)
{
	unsigned long begun;
	/* (as a game for two clears its half of the screen for each) */
	D3DDevice_Swap(0);
	D3DDevice_Clear(0, NULL, 0xf3, 0xff102030, 1.0f, 7);
	word_at(back, 0, 0);
	word_at(depth, 0, 0);
	passes_since();
	D3DDevice_SetViewport(&upper_view);
	D3DDevice_Clear(0, NULL, 0xf3, 0xff405060, 1.0f, 3);
	D3DDevice_SetViewport(&whole_view);
	quad(200, 200, 300, 300, 0.5f, 0xffffffff);
	begun = passes_since();
	TEST_CHECK("merge", "clears of the upper half and a draw over both: one pass, each half as cleared",
		(!counts || begun == 1) && word_at(back, FAR_X, 0) == 0xff405060 && word_at(depth, FAR_X, 0) == 0xffffff03 &&
		word_at(back, FAR_X, FAR_Y) == 0xff102030 && word_at(depth, FAR_X, FAR_Y) == 0xffffff07 &&
		word_at(back, 250, 220) != 0xff405060 && word_at(back, 250, 280) != 0xff102030);

	D3DDevice_Swap(0);
	passes_since();
	set_part(6, 0);
	D3DDevice_Clear(0, NULL, 0xf0, 0xff111111, 1.0f, 0);
	D3DDevice_Clear(0, NULL, 0xf0, 0xff222222, 1.0f, 0);
	D3DDevice_SetViewport(&part_view);
	D3DDevice_Clear(0, NULL, 0xf0, 0xff333333, 1.0f, 0);
	D3DDevice_SetViewport(&whole_view);
	quad(200, 200, 300, 300, 0.5f, 0xffffffff);
	begun = passes_since();
	TEST_CHECK("merge", "clears one after another: the last one's colour, a rectangle's over it, one pass",
		(!counts || begun == 1) && word_at(back, FAR_X, FAR_Y) == 0xff222222 && word_at(back, IN_X, IN_Y) == 0xff333333);

	D3DDevice_Swap(0);
	passes_since();
	D3DDevice_Clear(0, NULL, 0xf3, 0xff102030, 1.0f, 7);
	D3DDevice_Clear(0, NULL, 1, 0, 0.0f, 9);
	begun = passes_since();
	DWORD const depths_alone = word_at(depth, FAR_X, FAR_Y);
	D3DDevice_Clear(0, NULL, 2, 0, 1.0f, 9);
	TEST_CHECK("merge", "a clear of the depths alone keeps the stencils, and one of the stencils the depths",
		(!counts || begun <= 1) && depths_alone == 0x00000007 && word_at(depth, FAR_X, FAR_Y) == 0x00000009 &&
		word_at(back, FAR_X, FAR_Y) == 0xff102030);
}

static void counted_draws(bool counts)
{
	enum { DRAWS_COUNTED = 40 };
	unsigned long begun;
	D3DDevice_Swap(0);
	passes_since();
	D3DDevice_Clear(0, NULL, 0xf3, 0xff102030, 1.0f, 0);
	for (int i = 0; i < DRAWS_COUNTED; i++)
	{
		counted_quad(20 + i);
		random_quad();
	}
	begun = passes_since();
	int seen = 0;
	for (int i = 0; i < DRAWS_COUNTED; i++)
		seen += count_of(20 + i) - 1 < WIDTH * HEIGHT;
	TEST_CHECK("merge", "forty draws counted by a visibility test each, with others between: one pass, and a count of each",
		(!counts || !port_vulkan_queries_precise() || begun == 1) && seen == DRAWS_COUNTED);
}

static void clears_of_other_targets(void)
{
	/* the small target's pixels are the texture of a square of the frame */
	D3DDevice_Swap(0);
	D3DDevice_Clear(0, NULL, 0xf0, 0xff000000, 1.0f, 0);
	D3DDevice_SetRenderTarget(small_level[0], NULL);
	D3DDevice_SetViewport(&little_view);
	D3DDevice_Clear(0, NULL, 0xf0, 0xff405060, 1.0f, 0);
	D3DDevice_SetRenderTarget(back, depth);
	D3DDevice_SetViewport(&whole_view);
	D3DDevice_SetTexture(0, small_texture[0]);
	quad(200, 200, 300, 300, 0.5f, 0xffffffff);
	D3DDevice_SetTexture(0, textures[0]);
	TEST_CHECK("merge", "a target cleared, drawn into by nothing and read as a texture: the clear's colour",
		word_at(back, 250, 250) == 0xff000000 + 0x405060 + 0x301008);

	/* a depth buffer larger than the target drawn with it */
	D3DDevice_Swap(0);
	set_part(6, 1);
	D3DDevice_Clear(0, NULL, 3, 0, 1.0f, 5);
	D3DDevice_SetRenderTarget(small_level[0], depth);
	D3DDevice_SetViewport(&little_view);
	quad(0, 0, 10, 10, 0.5f, 0xffffffff);
	D3DDevice_SetRenderTarget(back, depth);
	D3DDevice_SetViewport(&whole_view);
	TEST_CHECK("merge", "a depth buffer cleared, then drawn with on a smaller target: cleared all over",
		word_at(depth, FAR_X, FAR_Y) == 0xffffff05 && word_at(depth, 5, 5) < 0x80000100 && word_at(depth, SMALL, 5) == 0xffffff05);
}

/* Clears and draws in turn. A driver that draws tile by tile loads and stores
   the whole target at a pass's start and end, so neither a clear nor a counted
   draw has a pass of its own: the passes of each case (but with the check, which
   reads the images back in between), and what its clears left, inside the
   rectangle of part_view and outside it, away from the draws */
static void clears_and_passes(void)
{
	bool const counts = port_vulkan_on() && !port_vulkan_checking();
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
	D3DDevice_SetRenderTarget(back, depth);
	for (int i = 0; i < PARTS; i++)
		set_part(i, i == 6);    /* (the depth test on) */
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	clears_among_draws(counts);
	clears_in_a_row(counts);
	counted_draws(counts);
	clears_of_other_targets();
	filled_and_passes(counts);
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

/* a sum gone on with the two small textures' pixels */
static DWORD small_textures_sum(DWORD sum)
{
	for (int t = 0; t < 2; t++)
	{
		D3DLOCKED_RECT locked;
		D3DTexture_LockRect(small_texture[t], 0, &locked, NULL, 0);
		for (int i = 0; i < SMALL * SMALL; i++)
			sum = (sum ^ ((DWORD *)locked.pBits)[i]) * 16777619u;
		D3DTexture_UnlockRect(small_texture[t], 0);
	}
	return sum;
}

/* a scene with the like draws made as one, and with every draw its own */
static void scene_both_ways(int number)
{
	DWORD sums[2][3];
	int drawn[2][2], alike = 0;
	unsigned long long counts[3][3];
	port_vulkan_merge_counts(counts[0]);
	for (int way = 0; way < 2; way++)
	{
		int const kept = port_vulkan_merge_choose(!way);
		D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
		alike = scene((DWORD)number, &sums[way][2]);
		sums[way][0] = checksum(back, &drawn[way][0]);
		sums[way][1] = checksum(depth, &drawn[way][1]);
		/* (after the tests' counts) */
		sums[way][2] = small_textures_sum(sums[way][2]);
		D3DDevice_Swap(0);
		D3DResource_Release(back);
		port_vulkan_merge_choose(kept);
		port_vulkan_merge_counts(counts[1 + way]);
	}
	unsigned long const given = (unsigned long)(counts[1][0] - counts[0][0]);
	unsigned long const added = (unsigned long)(counts[1][1] - counts[0][1]);
	unsigned long const every = (unsigned long)(counts[2][0] - counts[1][0]);
	printf("merge %d: %lu draws in %lu commands, %lu added to the one before (%d follow a like one); %d pixels and %d "
		"depths drawn; %08lx %08lx %08lx\n", number, every, given, added, alike, drawn[0][0], drawn[0][1],
		(unsigned long)sums[0][0], (unsigned long)sums[0][1], (unsigned long)sums[0][2]);
	TEST_CHECK("merge", "the same pixels (of the frame and of two textures), depths, stencils and visibility counts with the like draws made as one and "
		"with every draw its own", sums[0][0] == sums[1][0] && sums[0][1] == sums[1][1] && sums[0][2] == sums[1][2] &&
		drawn[0][0] > WIDTH * HEIGHT / 2 && drawn[0][1] > WIDTH * HEIGHT / 2);
	TEST_CHECK("merge", "each draw that follows one of the same state is added to it and no other, and none with the "
		"switch at 0", added == (unsigned long)alike && given + added == every && added > DRAWS / 3 &&
		counts[2][1] == counts[1][1]);
}

/* textures let go sooner and sooner after their draws */
static void textures_let_go(void)
{
	enum { LETS = 7 /* the waits for everything, a texture let go */ };
	bool const vulkan = port_backend_name()[0] == 'v';
	port_vulkan_waits before, after;
	D3DVIEWPORT8 whole = { 0, 0, WIDTH, HEIGHT, 0.0f, 1.0f };
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
	for (int part = 0; part < PARTS; part++)
		set_part(part, 0);
	D3DDevice_SetViewport(&whole);
	D3DResource_Release(back);
	port_vulkan_waits_of(&before);
	bool right = many_textures(0, 0, 420, 60);
	port_vulkan_waits_of(&after);
	printf("420 textures, 60 a frame: %lu let go with nothing left that reads them, %lu once their draws were "
		"finished, %lu once everything was\n", after.lets[0] - before.lets[0], after.lets[1] - before.lets[1],
		after.lets[2] - before.lets[2]);
	TEST_CHECK("merge", "more textures than the backend keeps, each let go some frames after its draw: every draw has "
		"its texture's colour, and the host is not waited for", right && (!vulkan || (after.lets[0] - before.lets[0] > 100 &&
		after.lets[2] == before.lets[2] && after.drains[LETS] == before.drains[LETS])));
	before = after;
	/* 254 and what the draws before them read fill the table, so the
	   first let go in a frame is one the frame just given reads */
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

/* the pictures that go wrong with the last bits of a texel's place */
static void squares_and_triangles(void)
{
	unsigned long before[8], after[8];
	port_backend_counts(before);
	bool drawn = sampled_squares();
	port_backend_counts(after);
	TEST_CHECK("merge", "96 squares whose texel reads each have their own address modes, filters, levels and bias, 32 of a volume: "
		"all drawn, and with the backend's check the software path's picture", drawn && after[7] == before[7]);
	port_backend_counts(before);
	drawn = small_triangles();
	port_backend_counts(after);
	TEST_CHECK("merge", "3,072 triangles of a few pixels, whose texels change with the last bits of their edges: drawn, and "
		"with the backend's check the software path's picture", drawn && after[7] == before[7]);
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
	printf("frames checked %lu, different %lu\n", counts[6], counts[7]);
	printf("done %d failures\n", test_failures);
	return test_end();
}
