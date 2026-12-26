/* port/graphics/combine_test.cpp: check that random colour programs produce
   identical pixels on the software path and Vulkan. picture_tests.py compares
   frame checksums and runs the backend's pixel-by-pixel check.

   Each draw uses one to four combiner stages and a final combiner. Random
   colours and enlarged textures give nearly every pixel different inputs.
   About half the draws blend and a quarter test alpha. Combining or reordering
   shader operations can change a last bit and, rarely, a pixel. */

#include "test_drawing.h"

enum { WIDTH = 640, HEIGHT = 480, FRAMES = 8, DRAWS = 24, SIDE = 64 };

/* a corner at a window place with its w and its four texture coordinates */
struct corner_of { float x, y, w, sets[4][4]; DWORD color; };

static void corner(corner_of const &c)
{
	static int const registers[4] = { 8, 10, 11, 12 };
	for (int i = 0; i < 4; i++)
		D3DDevice_SetVertexData4f(registers[i], c.sets[i][0], c.sets[i][1], c.sets[i][2], c.sets[i][3]);
	D3DDevice_SetVertexDataColor(9, c.color);
	/* Undo the vertex program's window transform so the corner lands at (c.x, c.y). */
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (c.x - 320.5f) * c.w / 320.0f,
		(c.y - 240.5f) * c.w / -240.0f, 0.0f, c.w);
}

static void quad(corner_of const corners[4])
{
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
		corner(corners[i]);
	D3DDevice_End();
}

static D3DTexture *colors[4];

static void fill_textures(void)
{
	D3DLOCKED_RECT locked;
	seed = 0x2545f491u;
	for (int stage = 0; stage < 4; stage++)
	{
		colors[stage] = D3DDevice_CreateTexture2(SIDE, SIDE, 1, 1, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
		D3DTexture_LockRect(colors[stage], 0, &locked, NULL, 0);
		for (DWORD y = 0; y < SIDE; y++)
			for (DWORD x = 0; x < SIDE; x++)
				((DWORD *)locked.pBits)[swizzled(x, y, SIDE, SIDE)] = next();
		D3DTexture_UnlockRect(colors[stage], 0);
		D3DDevice_SetTexture(stage, colors[stage]);
		D3DDevice_SetTextureStageState(stage, D3DTSS_ADDRESSU, D3DTADDRESS_WRAP);
		D3DDevice_SetTextureStageState(stage, D3DTSS_ADDRESSV, D3DTADDRESS_WRAP);
		D3DDevice_SetTextureStageState(stage, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
		D3DDevice_SetTextureStageState(stage, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
		D3DDevice_SetTextureStageState(stage, D3DTSS_MIPFILTER, D3DTEXF_NONE);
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

/* Packs random register, channel and mapping choices for a combiner stage's inputs.
   Each input occupies one byte: bits 0 to 3 are the register (0 reads zero), bit 4
   (0x10) selects its alpha, bits 5 to 7 the mapping. With bit 4 clear, the color stage
   reads RGB and the alpha stage reads blue. */
static DWORD inputs(void)
{
	DWORD word = 0;
	for (int i = 0; i < 4; i++)
		word = word << 8 | (next() % 8) << 5 | (next() % 4 == 0 ? 0x10 : 0) | (next() % 8 ? readable() : 0);
	return word;
}

/* Chooses random destinations, scale and bias for a combiner stage's products and sum.
   The low three groups of four bits name the registers for C*D, A*B and their sum, in
   that order, and 0 discards a result. 0x4000 selects one product instead of adding the
   two. For RGB, 0x2000 makes A*B a dot product, and the test discards the sum. Bits 15
   to 17 select the scale and bias. */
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
	/* All four texture stages read 2D textures, however many combiner stages follow. */
	for (DWORD stage = 0; stage < 4; stage++)
		program.PSTextureModes |= 1u << (5 * stage);

	/* 0x11000 gives each stage its own two constants. With 0x100, the high bit
	   of R0's alpha chooses between products. Otherwise the low bit chooses. */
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
	/* The final combiner gets RGB from A*B + (1 - A)*C + D and alpha from G.
	   A through D can also read V1 + R0 (14) or E*F (15). In the low byte of EFG,
	   0x40 inverts V1, 0x20 inverts R0 and 0x80 clamps their sum to 1. */
	for (int i = 0; i < 4; i++)
		program.PSFinalCombinerInputsABCD = program.PSFinalCombinerInputsABCD << 8 | (next() % 4 == 0 ? 0x20 : 0) |
			(next() % 5 == 0 ? 14 + next() % 2 : i == 3 && next() % 2 ? 0 : readable());
	program.PSFinalCombinerInputsEFG = readable() << 24 | readable() << 16 | (0x10 | readable()) << 8 |
		(next() % 2 ? 0x80 : 0) | (next() % 4 == 0 ? 0x40 : 0) | (next() % 4 == 0 ? 0x20 : 0);
	D3DDevice_SetPixelShaderProgram(&program);
}

static void random_draw(void)
{
	/* Zero, one, then each of source colour, source alpha and target colour followed by its complement. */
	static DWORD const factors[8] = { 0, D3DBLEND_ONE, 0x300, 0x301,
		D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA, 0x306, 0x307 };
	/* the sum, more often than the two differences */
	static DWORD const operations[5] = { D3DBLENDOP_ADD, D3DBLENDOP_ADD, D3DBLENDOP_ADD, 0x800a, 0x800b };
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
	D3DDevice_SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATER);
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

int main()
{
	D3DPRESENT_PARAMETERS parameters = present_parameters(WIDTH, HEIGHT);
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
	load_own_program(textures_program, 4);
	set_window_constants(WIDTH, HEIGHT, DEPTH_STEPS);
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
		sum = checksum(back, WIDTH, HEIGHT);
		printf("combine %d %08lx\n", frame, (unsigned long)sum);
		D3DDevice_Swap(0);
		D3DResource_Release(back);
	}
	{
		unsigned long counts[8], drawn[PORT_VULKAN_PIXEL_COUNTS];
		port_backend_counts(counts);
		port_vulkan_pixel_counts(drawn);
		printf("frames checked %lu, different %lu, draws on the backend %lu, left to the software path %lu (%lu %lu %lu %lu)\n",
			counts[6], counts[7], drawn[PORT_VKP_DRAWN],
			drawn[PORT_VKP_SHADER] + drawn[PORT_VKP_TEXTURE] + drawn[PORT_VKP_DEPTH] + drawn[PORT_VKP_OTHER],
			drawn[PORT_VKP_SHADER], drawn[PORT_VKP_TEXTURE], drawn[PORT_VKP_DEPTH], drawn[PORT_VKP_OTHER]);
	}
	D3DResource_Release(depth);
	printf("done %d failures\n", test_failures);
	return test_end();
}
