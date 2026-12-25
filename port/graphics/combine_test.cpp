/* port/graphics/combine_test.cpp: the colour programs' arithmetic, bit for
   bit. Random programs of one to four combiner stages and the final one, over
   random colours and textures drawn large, so that nearly every pixel has
   numbers of its own; every other draw blends with what is there, some with
   an alpha test. Both paths have to come to the same byte for each pixel. The
   steps of the card's shader are marked to be done as they are written: a
   driver that puts two of them together, or in another order, changes a
   number's last bit, and about one pixel in a million with it. */

#include "test.h"

enum { WIDTH = 640, HEIGHT = 480, FRAMES = 8, DRAWS = 24, SIDE = 64 };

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

/* a corner at a window place with its w and its four texture coordinates */
struct corner_of { float x, y, w, sets[4][4]; DWORD color; };

static void corner(corner_of const &c)
{
	static int const registers[4] = { 8, 10, 11, 12 };
	for (int i = 0; i < 4; i++)
		D3DDevice_SetVertexData4f(registers[i], c.sets[i][0], c.sets[i][1], c.sets[i][2], c.sets[i][3]);
	D3DDevice_SetVertexDataColor(9, c.color);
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

static void fill_textures(void)
{
	D3DLOCKED_RECT locked;
	seed = 0x2545f491u;
	for (int stage = 0; stage < 4; stage++)
	{
		colors[stage] = D3DDevice_CreateTexture2(SIDE, SIDE, 1, 1, 0, (D3DFORMAT)6, D3DRTYPE_TEXTURE);
		D3DTexture_LockRect(colors[stage], 0, &locked, NULL, 0);
		for (DWORD y = 0; y < SIDE; y++)
			for (DWORD x = 0; x < SIDE; x++)
				((DWORD *)locked.pBits)[swizzled(x, y, SIDE)] = next();
		D3DTexture_UnlockRect(colors[stage], 0);
		D3DDevice_SetTexture(stage, colors[stage]);
		D3DDevice_SetTextureStageState(stage, D3DTSS_ADDRESSU, 1);
		D3DDevice_SetTextureStageState(stage, D3DTSS_ADDRESSV, 1);
		D3DDevice_SetTextureStageState(stage, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
		D3DDevice_SetTextureStageState(stage, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
		D3DDevice_SetTextureStageState(stage, D3DTSS_MIPFILTER, 0);
		D3DDevice_SetTextureStageState(stage, D3DTSS_MAXANISOTROPY, 1);
		D3DDevice_SetTextureStageState(stage, D3DTSS_MIPMAPLODBIAS, 0);
		D3DDevice_SetTextureStageState(stage, D3DTSS_MAXMIPLEVEL, 0);
		D3DDevice_SetTextureStageState(stage, D3DTSS_COLORSIGN, 0);
		D3DDevice_SetTextureStageState(stage, D3DTSS_ALPHAKILL, 0);
	}
}

/* the registers a program reads: the two constants, the fog colour, the
   corners' two colours, the four texels and the two it keeps numbers in */
static DWORD readable(void)
{
	static DWORD const registers[11] = { 1, 2, 3, 4, 5, 8, 9, 10, 11, 12, 13 };
	return registers[next() % 11];
}

/* four inputs of a stage: a register, its colour or its alpha, and one of the
   eight ways to take it */
static DWORD inputs(void)
{
	DWORD word = 0;
	for (int i = 0; i < 4; i++)
		word = word << 8 | (next() % 8) << 5 | (next() % 4 == 0 ? 0x10 : 0) | (next() % 8 ? readable() : 0);
	return word;
}

/* where a stage's two products and their sum go, how they are scaled, and now
   and then a dot product or a choice in place of the sum */
static DWORD outputs(bool color)
{
	static DWORD const kept[4] = { 12, 13, 12, 8 };
	static DWORD const scales[6] = { 0, 1, 2, 3, 4, 6 };
	DWORD word = kept[next() % 4] << 8 | scales[next() % 6] << 15;
	if (next() % 3 == 0)
		word |= 13u << 4;
	if (next() % 3 == 0)
		word |= 9u;
	if (next() % 6 == 0)
		word |= 0x4000;
	if (color && next() % 5 == 0)
		word = (word & ~0xf00u) | 0x2000 | 13u << 4;
	return word;
}

static void random_program(void)
{
	static D3DPIXELSHADERDEF program;
	unsigned char *bytes = (unsigned char *)&program;
	DWORD const stages = 1 + next() % 4;
	for (unsigned i = 0; i < sizeof(program); i++)
		bytes[i] = 0;
	for (DWORD stage = 0; stage < 4; stage++)
		program.PSTextureModes |= 1u << (5 * stage);
	program.PSCombinerCount = stages | 0x11000 | (next() % 2 ? 0x100 : 0);
	for (DWORD k = 0; k < stages; k++)
	{
		program.PSRGBInputs[k] = inputs();
		program.PSAlphaInputs[k] = inputs();
		program.PSRGBOutputs[k] = outputs(true);
		program.PSAlphaOutputs[k] = outputs(false);
		program.PSConstant0[k] = next();
		program.PSConstant1[k] = next();
	}
	program.PSFinalCombinerConstant0 = next();
	program.PSFinalCombinerConstant1 = next();
	/* A x B + (1 - A) x C + D, of two of which the sum and the product */
	for (int i = 0; i < 4; i++)
		program.PSFinalCombinerInputsABCD = program.PSFinalCombinerInputsABCD << 8 | (next() % 4 == 0 ? 0x20 : 0) |
			(next() % 5 == 0 ? 14 + next() % 2 : i == 3 && next() % 2 ? 0 : readable());
	program.PSFinalCombinerInputsEFG = readable() << 24 | readable() << 16 | (0x10 | readable()) << 8 |
		(next() % 2 ? 0x80 : 0) | (next() % 4 == 0 ? 0x40 : 0) | (next() % 4 == 0 ? 0x20 : 0);
	D3DDevice_SetPixelShaderProgram(&program);
}

static void random_draw(void)
{
	static DWORD const factors[8] = { 0, 1, 0x300, 0x301, 0x302, 0x303, 0x306, 0x307 };
	static DWORD const operations[5] = { 0x8006, 0x8006, 0x8006, 0x800a, 0x800b };
	corner_of corners[4];
	float const x0 = between(0.0f, 300.0f), y0 = between(0.0f, 200.0f), x1 = x0 + between(150.0f, 340.0f),
		y1 = y0 + between(120.0f, 280.0f);
	random_program();
	D3DDevice_SetRenderState(D3DRS_FOGCOLOR, next());
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, next() % 2);
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, factors[next() % 8]);
	D3DDevice_SetRenderState(D3DRS_DESTBLEND, factors[next() % 8]);
	D3DDevice_SetRenderState(D3DRS_BLENDOP, operations[next() % 5]);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, next() % 4 == 0);
	D3DDevice_SetRenderState(D3DRS_ALPHAFUNC, 0x204);
	D3DDevice_SetRenderState(D3DRS_ALPHAREF, next() % 128);
	for (int i = 0; i < 4; i++)
	{
		corner_of &c = corners[i];
		c.x = i == 1 || i == 2 ? x1 : x0;
		c.y = i < 2 ? y0 : y1;
		c.w = between(500.0f, 1500.0f);
		c.color = next();
		for (int set = 0; set < 4; set++)
		{
			c.sets[set][0] = (i == 1 || i == 2 ? 0.4f : 0.0f) + between(0.0f, 0.3f);
			c.sets[set][1] = (i < 2 ? 0.0f : 0.4f) + between(0.0f, 0.3f);
			c.sets[set][2] = 0.0f;
			c.sets[set][3] = 1.0f;
		}
	}
	quad(corners);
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

int main()
{
	D3DPRESENT_PARAMETERS parameters = present_parameters();
	D3DVIEWPORT8 viewport = { 0, 0, WIDTH, HEIGHT, 0.0f, 1.0f };
	void *device = NULL;
	D3DSurface *back = NULL, *depth = NULL;
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters,
		(D3DDevice **)&device);
	if (!device)
	{
		printf("FAIL combine no device\n");
		return 1;
	}
	printf("backend %s\n", port_backend_name());
	D3DDevice_GetDepthStencilSurface(&depth);
	fill_textures();
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
	use_own_program();
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
	D3DDevice_SetRenderTarget(back, depth);
	D3DDevice_SetViewport(&viewport);
	D3DDevice_Swap(0);
	D3DResource_Release(back);
	for (int frame = 0; frame < FRAMES; frame++)
	{
		DWORD sum;
		D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
		D3DDevice_SetRenderTarget(back, depth);
		D3DDevice_Clear(0, NULL, 0xf0, 0xff406080, 1.0f, 0);
		seed = 0x9e3779b9u + frame * 6007u;
		for (int i = 0; i < DRAWS; i++)
			random_draw();
		sum = checksum(back);
		printf("combine %d %08lx\n", frame, (unsigned long)sum);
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
