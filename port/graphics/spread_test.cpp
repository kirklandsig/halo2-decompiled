/* port/graphics/spread_test.cpp: textures seen at a slant, read several
   times along it (the anisotropic filter: graphics_pixel.c's
   port_spread_of, graphics_shader.c's port_sample_spread_ids). Random draws
   over floors and walls: rectangles whose corners have w of their own, or
   one w and a texture squeezed one way; one, two, three or four reads at
   most and any other filter, one level or all of them, any address mode,
   one stage or the product of two. A frame of them after another; test.py
   runs them on the backend with its check, which holds each frame against
   the software path's bit for bit, and once more with
   HALO2_PORT_PIXEL_SPREAD=0, one read each, whose pictures have to be
   others. With the word "mean" the program first holds single pixels to
   what the console's reads give: a texture that shrinks one to sixteen
   times one way and not the other, against the mean of its reads worked out
   here, and the level the reads come from. */

#include "test.h"

enum { WIDTH = 640, HEIGHT = 480, FRAMES = 6, FEW = 2 /* after the mean */, MOST = 4 /* reads */, DRAWS = 60, SIDE = 128, LEVELS = 8 };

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

/* the program: registers 8, 10, 11 and 12 to the four texture outputs (9
   to 12), then the tail (pixel_test.cpp's frame 7) */
static void use_own_program(void)
{
	static DWORD own[1 + 8 * 4];
	static int const registers[4] = { 8, 10, 11, 12 };
	float constants[48];
	own[0] = 8u << 16;
	for (int i = 0; i < 4; i++)
	{
		own[1 + 4 * i] = 0;
		own[2 + 4 * i] = (1u << 21) | ((DWORD)registers[i] << 9) | 0x1bu;
		own[3 + 4 * i] = 2u << 26;
		own[4 + 4 * i] = (0xfu << 12) | (1u << 11) | ((9u + (DWORD)i) << 3);
	}
	own_program_tail(own + 17);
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

#define VERTEX_COLOR 0xff0055aau

/* every stage reads flat; the pixel is the texel of stage `one` times that
   of stage `two`, or the one's alone where they are the same */
static void use_pixel_program(DWORD one, DWORD two)
{
	static D3DPIXELSHADERDEF program;
	unsigned char *bytes = (unsigned char *)&program;
	for (unsigned i = 0; i < sizeof(program); i++)
		bytes[i] = 0;
	for (DWORD stage = 0; stage < 4; stage++)
		program.PSTextureModes |= 1u << (5 * stage);
	program.PSCombinerCount = 0x11100;
	program.PSFinalCombinerInputsABCD = one == two ? 8 + one : (8 + one) << 24 | (8 + two) << 16;
	program.PSFinalCombinerInputsEFG = (0x18 + one) << 8;
	D3DDevice_SetPixelShaderProgram(&program);
}

static void sampler_states(DWORD stage, DWORD filter, DWORD most, DWORD mip, DWORD address_u, DWORD address_v)
{
	D3DDevice_SetTextureStageState(stage, D3DTSS_ADDRESSU, address_u);
	D3DDevice_SetTextureStageState(stage, D3DTSS_ADDRESSV, address_v);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MAGFILTER, filter);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MINFILTER, filter);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MIPFILTER, mip);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MAXANISOTROPY, most);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MIPMAPLODBIAS, 0);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MAXMIPLEVEL, 0);
	D3DDevice_SetTextureStageState(stage, D3DTSS_COLORSIGN, 0);
	D3DDevice_SetTextureStageState(stage, D3DTSS_ALPHAKILL, 0);
}

/* a corner at a window place with its w and its four texture coordinates */
struct corner_of { float x, y, w, sets[4][4]; };

static void corner(corner_of const &c)
{
	static int const registers[4] = { 8, 10, 11, 12 };
	for (int i = 0; i < 4; i++)
		D3DDevice_SetVertexData4f(registers[i], c.sets[i][0], c.sets[i][1], c.sets[i][2], c.sets[i][3]);
	D3DDevice_SetVertexDataColor(9, VERTEX_COLOR);
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (c.x - 320.5f) * c.w / 320.0f, (c.y - 240.5f) * c.w / -240.0f, 0.0f, c.w);
}

static void quad(corner_of const corners[4])
{
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
		corner(corners[i]);
	D3DDevice_End();
}

/* a texel's place in the swizzled order of a square texture */
static DWORD swizzled(DWORD x, DWORD y, DWORD side)
{
	DWORD offset = 0;
	int place = 0;
	for (DWORD bit = 1; bit < side; bit <<= 1)
	{
		offset |= ((x & bit) ? 1u : 0u) << place++;
		offset |= ((y & bit) ? 1u : 0u) << place++;
	}
	return offset;
}

static D3DTexture *colors[4];

/* a colour of its own at every texel, of all the levels or of one alone */
static void fill_textures(void)
{
	D3DLOCKED_RECT locked;
	seed = 0x2545f491u;
	for (int stage = 0; stage < 4; stage++)
	{
		int const levels = stage == 3 ? 1 : LEVELS;
		D3DTexture *t = colors[stage] = D3DDevice_CreateTexture2(SIDE, SIDE, 1, levels, 0, (D3DFORMAT)6, D3DRTYPE_TEXTURE);
		for (int level = 0; level < levels; level++)
		{
			DWORD const side = SIDE >> level;
			D3DTexture_LockRect(t, level, &locked, NULL, 0);
			for (DWORD y = 0; y < side; y++)
				for (DWORD x = 0; x < side; x++)
					((DWORD *)locked.pBits)[swizzled(x, y, side)] = next();
			D3DTexture_UnlockRect(t, level);
		}
	}
}

static void random_draw(void)
{
	DWORD const one = next() % 4, two = next() % 2 ? one : next() % 4, even = next() % 3 == 0;
	corner_of corners[4];
	float const x0 = between(0.0f, 520.0f), y0 = between(0.0f, 400.0f), x1 = x0 + between(30.0f, 260.0f),
		y1 = y0 + between(20.0f, 200.0f);
	float const w = between(100.0f, 2000.0f);
	for (DWORD stage = 0; stage < 4; stage++)
	{
		DWORD const kind = next() % 6;
		D3DDevice_SetTexture(stage, stage == one || stage == two ? colors[stage] : NULL);
		sampler_states(stage, kind == 0 ? D3DTEXF_POINT : kind == 1 ? D3DTEXF_LINEAR : 3, kind < 2 ? next() % 5 : kind - 1,
			next() % 3, 1 + next() % 4, 1 + next() % 4);
		if (next() % 4 == 0)
		{
			float const bias = between(-1.0f, 1.0f);
			D3DDevice_SetTextureStageState(stage, D3DTSS_MIPMAPLODBIAS, *(DWORD const *)&bias);
		}
	}
	use_pixel_program(one, two);
	for (int i = 0; i < 4; i++)
	{
		corner_of &c = corners[i];
		c.x = (i == 1 || i == 2 ? x1 : x0) + between(-15.0f, 15.0f);
		c.y = (i < 2 ? y0 : y1) + between(-15.0f, 15.0f);
		/* a floor: near below, far above; or all of it as far away */
		c.w = even ? w : i < 2 ? w * between(3.0f, 5.0f) : w * between(0.9f, 1.1f);
	}
	for (int set = 0; set < 4; set++)
	{
		float const across = between(0.2f, 6.0f), down = between(0.2f, 6.0f), turned = next() % 2 ? between(-3.0f, 3.0f) : 0.0f;
		for (int i = 0; i < 4; i++)
		{
			float const u = i == 1 || i == 2 ? 1.0f : 0.0f, v = i < 2 ? 1.0f : 0.0f;
			corners[i].sets[set][0] = u * across + v * turned;
			corners[i].sets[set][1] = v * down - u * turned;
			corners[i].sets[set][2] = 0.0f;
			corners[i].sets[set][3] = 1.0f;
		}
	}
	quad(corners);
}

/* a texture that shrinks a little less than `times` along x and not along
   y (a whole number would lie on the edge between two counts), read up to
   four times: each pixel of a flat strip against the mean of the reads
   worked out here. The columns' colours are their own; the reads lie
   evenly along the pixel's step */
static bool strip_right(D3DSurface *back, int times, int *worst)
{
	enum { ACROSS = 32, DOWN = 8 };
	D3DTexture *t = D3DDevice_CreateTexture2(512, 16, 1, 1, 0, (D3DFORMAT)0x12, D3DRTYPE_TEXTURE);
	D3DLOCKED_RECT locked;
	unsigned char greys[512];
	int const count = times < MOST ? times : MOST;
	float const step = (float)times - 0.25f;
	corner_of corners[4];
	*worst = 0;
	seed = 0x1234567u + times;
	D3DTexture_LockRect(t, 0, &locked, NULL, 0);
	for (int x = 0; x < 512; x++)
	{
		greys[x] = (unsigned char)(next() >> 8);
		for (int y = 0; y < 16; y++)
			((DWORD *)((BYTE *)locked.pBits + y * locked.Pitch))[x] = 0xff000000u | greys[x] * 0x10101u;
	}
	D3DTexture_UnlockRect(t, 0);
	for (int stage = 0; stage < 4; stage++)
		D3DDevice_SetTexture(stage, stage ? NULL : t);
	sampler_states(0, 3, 4, 0, 3, 3);
	use_pixel_program(0, 0);
	/* a texel to a pixel down, `times` across: the coordinates are counted in
	   texels here */
	for (int i = 0; i < 4; i++)
	{
		corner_of &c = corners[i];
		c.x = 100.0f + (i == 1 || i == 2 ? ACROSS : 0);
		c.y = 100.0f + (i < 2 ? 0 : DOWN);
		c.w = 1000.0f;
		for (int set = 0; set < 4; set++)
		{
			c.sets[set][0] = i == 1 || i == 2 ? ACROSS * step : 0.0f;
			c.sets[set][1] = (float)(i < 2 ? 0 : DOWN) + 4.0f;
			c.sets[set][2] = 0.0f;
			c.sets[set][3] = 1.0f;
		}
	}
	quad(corners);
	D3DSurface_LockRect(back, &locked, NULL, 0);
	for (int y = 0; y < DOWN; y++)
		for (int x = 0; x < ACROSS; x++)
		{
			double const middle = (x + 0.5) * step;
			double sum = 0.0;
			for (int i = 1; i <= count; i++)
			{
				double at = middle + step * (count > 1 ? (double)i / (count + 1) - 0.5 : 0.0) - 0.5;
				int low = at < 0.0 ? 0 : (int)at;
				double part = at < 0.0 ? 0.0 : at - low;
				int high = low < 511 ? low + 1 : 511;
				sum += greys[low] * (1.0 - part) + greys[high] * part;
			}
			int const wanted = (int)(sum / count + 0.5);
			int const got = ((unsigned char const *)locked.pBits)[(100 + y) * locked.Pitch + 4 * (100 + x)];
			int const apart = got > wanted ? got - wanted : wanted - got;
			if (apart > *worst)
				*worst = apart;
		}
	D3DSurface_UnlockRect(back);
	D3DDevice_SetTexture(0, NULL);
	D3DResource_Release(t);
	return *worst <= 1;
}

/* a floor of a texture whose levels each have a grey of their own, twelve
   times shorter one way: the grey says which level its reads came from */
static int level_read(D3DSurface *back)
{
	D3DTexture *t = D3DDevice_CreateTexture2(SIDE, SIDE, 1, LEVELS, 0, (D3DFORMAT)6, D3DRTYPE_TEXTURE);
	D3DLOCKED_RECT locked;
	corner_of corners[4];
	for (int level = 0; level < LEVELS; level++)
	{
		D3DTexture_LockRect(t, level, &locked, NULL, 0);
		for (int i = 0; i < (SIDE >> level) * (SIDE >> level); i++)
			((DWORD *)locked.pBits)[i] = 0xff000000u | (DWORD)(level * 32) * 0x10101u;
		D3DTexture_UnlockRect(t, level);
	}
	for (int stage = 0; stage < 4; stage++)
		D3DDevice_SetTexture(stage, stage ? NULL : t);
	sampler_states(0, 3, 4, D3DTEXF_LINEAR, 1, 1);
	use_pixel_program(0, 0);
	for (int i = 0; i < 4; i++)
	{
		corner_of &c = corners[i];
		c.x = 200.0f + (i == 1 || i == 2 ? 64 : 0);
		c.y = 200.0f + (i < 2 ? 0 : 64);
		c.w = 1000.0f;
		for (int set = 0; set < 4; set++)
		{
			c.sets[set][0] = i == 1 || i == 2 ? 64.0f * 12.0f / SIDE : 0.0f;
			c.sets[set][1] = i < 2 ? 0.0f : 64.0f / SIDE;
			c.sets[set][2] = 0.0f;
			c.sets[set][3] = 1.0f;
		}
	}
	quad(corners);
	D3DSurface_LockRect(back, &locked, NULL, 0);
	int const grey = ((unsigned char const *)locked.pBits)[230 * locked.Pitch + 4 * 230];
	D3DSurface_UnlockRect(back);
	D3DDevice_SetTexture(0, NULL);
	D3DResource_Release(t);
	return grey;
}

/* the word "mean" */
static void mean_of_reads(D3DSurface *back)
{
	bool right = true;
	int worst, level;
	for (int times = 1; times <= 16; times++)
		if (!strip_right(back, times, &worst))
		{
			printf("note a texture %d times shorter one way: %d steps from the mean of its reads\n", times, worst);
			right = false;
		}
	TEST_CHECK("spread", "a texture one to sixteen times shorter one way: each pixel is the mean of as many reads as the "
		"slant asks for, four at most, laid evenly along the pixel's step", right);
	/* twelve times shorter, four reads: each stands for three texels, so they
	   come from between the first level and the second, log2(3) */
	level = level_read(back);
	printf("note twelve times shorter one way: a grey of %d, 32 a level\n", level);
	TEST_CHECK("spread", "the level the reads come from is that of the part each stands for", level > 49 && level < 53);
}

static DWORD checksum(D3DSurface *surface)
{
	D3DLOCKED_RECT locked;
	DWORD sum = 2166136261u;
	D3DSurface_LockRect(surface, &locked, NULL, 0);
	for (int y = 0; y < HEIGHT; y++)
		for (int x = 0; x < WIDTH; x++)
			sum = (sum ^ *(DWORD const *)((BYTE const *)locked.pBits + y * locked.Pitch + 4 * x)) * 16777619u;
	D3DSurface_UnlockRect(surface);
	return sum;
}

int main(int argc, char **argv)
{
	/* (a number: so many frames, for a run whose shaders take the driver
	   long; the word "mean": the part before them, and FEW after it) */
	int const mean = argc > 1 && argv[1][0] == 'm';
	int const frames = mean ? FEW : argc > 1 && argv[1][0] >= '1' && argv[1][0] <= '0' + FRAMES ? argv[1][0] - '0' : FRAMES;
	D3DPRESENT_PARAMETERS parameters = present_parameters();
	D3DVIEWPORT8 viewport = { 0, 0, WIDTH, HEIGHT, 0.0f, 1.0f };
	void *device = NULL;
	D3DSurface *back = NULL, *depth = NULL;
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters,
		(D3DDevice **)&device);
	if (!device)
	{
		printf("FAIL spread no device\n");
		return 1;
	}
	printf("backend %s\n", port_backend_name());
	D3DDevice_GetDepthStencilSurface(&depth);
	fill_textures();
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
	use_own_program();
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
	D3DDevice_SetRenderTarget(back, depth);
	D3DDevice_SetViewport(&viewport);
	if (mean)
		mean_of_reads(back);
	D3DDevice_Swap(0);
	D3DResource_Release(back);
	for (int frame = 0; frame < frames; frame++)
	{
		DWORD sum;
		D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
		D3DDevice_SetRenderTarget(back, depth);
		D3DDevice_Clear(0, NULL, 0xf0, 0xff000000, 1.0f, 0);
		seed = 0x9e3779b9u + frame * 6007u;
		for (int i = 0; i < DRAWS; i++)
			random_draw();
		sum = checksum(back);
		printf("spread %d %08lx\n", frame, (unsigned long)sum);
		D3DDevice_Swap(0);
		D3DResource_Release(back);
	}
	{
		unsigned long counts[8], drawn[PORT_VULKAN_PIXEL_COUNTS];
		port_backend_counts(counts);
		port_vulkan_pixel_counts(drawn);
		printf("frames checked %lu, different %lu, draws on the backend %lu, left to the software path %lu (%lu %lu %lu %lu)\n", counts[6],
			counts[7], drawn[PORT_VKP_DRAWN], drawn[PORT_VKP_SHADER] + drawn[PORT_VKP_TEXTURE] + drawn[PORT_VKP_DEPTH] + drawn[PORT_VKP_OTHER], drawn[PORT_VKP_SHADER],
			drawn[PORT_VKP_TEXTURE], drawn[PORT_VKP_DEPTH], drawn[PORT_VKP_OTHER]);
	}
	D3DResource_Release(depth);
	printf("done %d failures\n", test_failures);
	return test_end();
}
