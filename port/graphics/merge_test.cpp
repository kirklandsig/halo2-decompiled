/* port/graphics/merge_test.cpp: draws next to each other with the same
   state made as one (graphics_vulkan.c's port_vk_held_takes, round 371).
   A scene of many small quads, each blended over what is under it, so the
   order they are drawn in shows. Between two draws the state stays as it
   is (two times in three), or one part of it changes: the viewport, the
   texture, its filter, the pixel program's constant, the blend's factors,
   its constant colour, the depth test, the stencil test and its
   reference, the colour write mask; or something else comes between
   them: a clear of a small rectangle, of all channels or of some, a draw
   into each of two textures of one size, or a draw a visibility test
   counts. Each scene is drawn with the merging and again with every draw
   its own command: the two pictures, the two depth and stencil buffers,
   the textures' pixels and the tests' counts must be the same, and the
   draws added to the one before them must be exactly those that follow a
   draw of the same state (counted here as they are given), none with the
   switch at 0. test.py runs it on the Vulkan backend and there with the
   backend's check, where the memory's twin of each draw is the software
   path's own and each presented frame is compared. */

#include "test.h"

enum
{
	WIDTH = 640, HEIGHT = 480,
	DRAWS = 1500, SCENES = 3,
	PARTS = 10,          /* the parts of the state that change */
	SMALL = 64           /* the texture drawn into */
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

/* a draw a visibility test counts (frames_test.cpp's, as function_20bb0
   makes one), its pixels written like any other's */
static UINT counted_quad(DWORD index)
{
	DWORD **device = (DWORD **)D3D__pDevice;
	DWORD volatile *push = device[0];
	UINT pixels = 0xffffffffu;
	ULONGLONG timestamp = 0;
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
	use_own_program();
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
			*counted = (*counted ^ counted_quad(number * 3)) * 16777619u;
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

int main()
{
	D3DPRESENT_PARAMETERS parameters = present_parameters();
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
	for (int number = 0; number < SCENES; number++)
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
			/* the two small textures' pixels with the tests' counts */
			for (int t = 0; t < 2; t++)
			{
				D3DLOCKED_RECT locked;
				D3DTexture_LockRect(small_texture[t], 0, &locked, NULL, 0);
				for (int i = 0; i < SMALL * SMALL; i++)
					sums[way][2] = (sums[way][2] ^ ((DWORD *)locked.pBits)[i]) * 16777619u;
				D3DTexture_UnlockRect(small_texture[t], 0);
			}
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
	{
		unsigned long counts[8];
		port_backend_counts(counts);
		printf("frames checked %lu, different %lu\n", counts[6], counts[7]);
	}
	printf("done %d failures\n", test_failures);
	return test_failures != 0;
}
