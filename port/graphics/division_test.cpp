/* port/graphics/division_test.cpp: what hangs on a quotient of the pixel
   stage. A graphics card may round a division a step or two of the last
   place off. Where the quotient is a texel's place, the number of a level or
   the depth a shadow is compared with, that step can read another texel
   (graphics_shader.c's port_over). Each frame here is one kind of read
   made so that it shows all over: a place that lies on the line between two
   texels at every pixel, on slanted rectangles whose corners have a w and a
   fourth coordinate of their own, read with the nearest filter from textures
   whose neighbours have nothing in common; a change across a pixel that lies
   between two levels; a shadow compared with the depth the map holds. A
   blended colour never lies on the line between two bytes, but some of many
   lie within a step of it, so one frame blends some two million filtered
   texels with others. The same shows whether a card joined, or its compiler
   turned round, the sums and products of the colour combiners, so one frame
   has forty combiner programs of any kind.

   test.py runs it on both paths, and on the backend as a card without a
   divider would draw it (HALO2_PORT_VULKAN_DIVISION): the pictures have to
   be the same. */

#include "test.h"

enum { WIDTH = 640, HEIGHT = 480, SIDE = 64, LEVELS = 5, SOLID = 16, MAP = 128, DRAWS = 40 };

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

/* a corner at a window place with its w, its colour and its four texture
   coordinates */
struct corner_of { float x, y, w, sets[4][4]; DWORD colour; };

static void corner(corner_of const &c)
{
	static int const registers[4] = { 8, 10, 11, 12 };
	for (int i = 0; i < 4; i++)
		D3DDevice_SetVertexData4f(registers[i], c.sets[i][0], c.sets[i][1], c.sets[i][2], c.sets[i][3]);
	D3DDevice_SetVertexDataColor(9, c.colour);
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (c.x - 320.5f) * c.w / 320.0f, (c.y - 240.5f) * c.w / -240.0f, 0.0f, c.w);
}

static void quad(corner_of const corners[4])
{
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
		corner(corners[i]);
	D3DDevice_End();
}

/* a texel's place in the swizzled order of a volume with equal sides */
static DWORD swizzled3(DWORD x, DWORD y, DWORD z, DWORD side)
{
	DWORD offset = 0;
	int place = 0;
	for (DWORD bit = 1; bit < side; bit <<= 1)
	{
		offset |= ((x & bit) ? 1u : 0u) << place++;
		offset |= ((y & bit) ? 1u : 0u) << place++;
		offset |= ((z & bit) ? 1u : 0u) << place++;
	}
	return offset;
}

/* the reads, a frame each */
enum kind { FLAT, VOLUME, CUBE, SHADOW, PRODUCTS, REFLECTED, PUSHED, ONE_W, BLENDED, LEVEL, FAR_LEVEL, CUBE_LEVEL,
	MIRROR_LEVEL, COMBINED, KINDS };
static char const *const kind_names[KINDS] = { "flat", "volume", "cube", "shadow", "products", "reflected", "pushed", "one-w",
	"blended", "level", "far-level", "cube-level", "mirror-level",
	"combined" };

static D3DTexture *flat, *vectors, *up, *target_memory, *map_memory;
static D3DVolumeTexture *volume;
static D3DCubeTexture *cube;
static D3DTexture target, map;      /* the same memory as a texture to read, */
static D3DSurface target_surface;   /* and as a target to clear */

static void fill_textures(void)
{
	D3DLOCKED_RECT locked;
	D3DLOCKED_BOX box;
	seed = 0x2545f491u;
	flat = D3DDevice_CreateTexture2(SIDE, SIDE, 1, LEVELS, 0, (D3DFORMAT)6, D3DRTYPE_TEXTURE);
	cube = (D3DCubeTexture *)D3DDevice_CreateTexture2(SIDE, SIDE, 1, LEVELS, 0, (D3DFORMAT)6, D3DRTYPE_CUBETEXTURE);
	for (int level = 0; level < LEVELS; level++)
		for (int face = -1; face < 6; face++)
		{
			DWORD const side = SIDE >> level;
			if (face < 0)
				D3DTexture_LockRect(flat, level, &locked, NULL, 0);
			else
				D3DCubeTexture_LockRect(cube, (D3DCUBEMAP_FACES)face, level, &locked, NULL, 0);
			for (DWORD i = 0; i < side * side; i++)
				((DWORD *)locked.pBits)[i] = next() | 0xff000000u;
			if (face < 0)
				D3DTexture_UnlockRect(flat, level);
			else
				D3DCubeTexture_UnlockRect(cube, (D3DCUBEMAP_FACES)face, level);
		}
	volume = (D3DVolumeTexture *)D3DDevice_CreateTexture2(SOLID, SOLID, SOLID, 1, 0, (D3DFORMAT)6, D3DRTYPE_VOLUMETEXTURE);
	D3DVolumeTexture_LockBox(volume, 0, &box, NULL, 0);
	for (DWORD z = 0; z < SOLID; z++)
		for (DWORD y = 0; y < SOLID; y++)
			for (DWORD x = 0; x < SOLID; x++)
				((DWORD *)box.pBits)[swizzled3(x, y, z, SOLID)] = next() | 0xff000000u;
	D3DVolumeTexture_UnlockBox(volume, 0);
	/* vectors: any bytes at all; and one that points along the third axis
	   (0, 0, 1 where a byte less 128 is taken over 127) */
	vectors = D3DDevice_CreateTexture2(SIDE, SIDE, 1, 1, 0, (D3DFORMAT)6, D3DRTYPE_TEXTURE);
	D3DTexture_LockRect(vectors, 0, &locked, NULL, 0);
	for (DWORD i = 0; i < SIDE * SIDE; i++)
		((DWORD *)locked.pBits)[i] = next();
	D3DTexture_UnlockRect(vectors, 0);
	up = D3DDevice_CreateTexture2(2, 2, 1, 1, 0, (D3DFORMAT)6, D3DRTYPE_TEXTURE);
	D3DTexture_LockRect(up, 0, &locked, NULL, 0);
	for (DWORD i = 0; i < 4; i++)
		((DWORD *)locked.pBits)[i] = 0xff8080ffu;
	D3DTexture_UnlockRect(up, 0);
	/* a target, cleared in squares of any colour, and a shadow map whose
	   neighbours hold two depths: the memory of a linear texture each */
	target_memory = D3DDevice_CreateTexture2(SIDE, SIDE, 1, 1, 0, (D3DFORMAT)0x12, D3DRTYPE_TEXTURE);
	target_surface.Common = 0x50001;
	target_surface.Data = target_memory->Data;
	target_surface.Format = 0x11229;
	target_surface.Size = ((SIDE * 4 / 64 - 1) << 24) | ((SIDE - 1) << 12) | (SIDE - 1);
	target.Common = 0x40001;
	target.Data = target_memory->Data;
	target.Format = 0x11229;
	target.Size = target_surface.Size;
	map_memory = D3DDevice_CreateTexture2(MAP, MAP, 1, 1, 0, (D3DFORMAT)0x12, D3DRTYPE_TEXTURE);
	map.Common = 0x40001;
	map.Data = map_memory->Data;
	map.Format = 0x12e29;
	map.Size = ((MAP * 4 / 64 - 1) << 24) | ((MAP - 1) << 12) | (MAP - 1);
}

static D3DVIEWPORT8 const whole_window = { 0, 0, WIDTH, HEIGHT, 0.0f, 1.0f };

static void draw_target(D3DSurface *back, D3DSurface *depth)
{
	D3DDevice_SetRenderTarget(&target_surface, NULL);
	for (DWORD y = 0; y < SIDE; y += 4)
		for (DWORD x = 0; x < SIDE; x += 4)
		{
			D3DVIEWPORT8 const square = { x, y, 4, 4, 0.0f, 1.0f };
			D3DDevice_SetViewport(&square);
			D3DDevice_Clear(0, NULL, 0xf0, next(), 1.0f, 0);
		}
	D3DDevice_SetRenderTarget(back, depth);
	D3DDevice_SetViewport(&whole_window);
}

static void sampler_states(DWORD stage, DWORD mip, DWORD address)
{
	D3DDevice_SetTextureStageState(stage, D3DTSS_ADDRESSU, address);
	D3DDevice_SetTextureStageState(stage, D3DTSS_ADDRESSV, address);
	D3DDevice_SetTextureStageState(stage, D3DTSS_ADDRESSW, address);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MAGFILTER, D3DTEXF_POINT);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MINFILTER, D3DTEXF_POINT);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MIPFILTER, mip);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MAXANISOTROPY, 0);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MIPMAPLODBIAS, 0);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MAXMIPLEVEL, 0);
	D3DDevice_SetTextureStageState(stage, D3DTSS_COLORSIGN, 0);
	D3DDevice_SetTextureStageState(stage, D3DTSS_ALPHAKILL, 0);
}

/* the four stages' modes; the pixel is the texel of stage `shown` */
static void use_pixel_program(DWORD modes, DWORD mappings, DWORD shown)
{
	static D3DPIXELSHADERDEF program;
	unsigned char *bytes = (unsigned char *)&program;
	for (unsigned i = 0; i < sizeof(program); i++)
		bytes[i] = 0;
	program.PSTextureModes = modes;
	program.PSDotMapping = mappings;
	program.PSCombinerCount = 0x11100;
	program.PSFinalCombinerInputsABCD = 8 + shown;
	program.PSFinalCombinerInputsEFG = (0x18 + shown) << 8;
	D3DDevice_SetPixelShaderProgram(&program);
}

/* an input of a combiner: a register that holds something (nothing, the
   constants, the vertex's colours, two texels, the two temporaries), its
   alpha or not, and one of so many mappings */
static DWORD any_input(DWORD mappings)
{
	static DWORD const registers[9] = { 0, 1, 2, 4, 5, 8, 9, 12, 13 };
	DWORD const from = registers[next() % 9], alpha = next() % 4 == 0;
	return from | alpha << 4 | next() % mappings << 5;
}

static DWORD four_inputs(DWORD mappings)
{
	DWORD word = 0;
	for (int i = 0; i < 4; i++)
		word = word << 8 | any_input(mappings);
	return word;
}

/* three stages and a final combiner of any inputs, over two texels and the
   vertex's colour: the first product goes to one temporary, the sum (or one
   of the two products, or a sum of three) to the other */
static void use_any_combiners(void)
{
	static D3DPIXELSHADERDEF program;
	unsigned char *bytes = (unsigned char *)&program;
	for (unsigned i = 0; i < sizeof(program); i++)
		bytes[i] = 0;
	program.PSTextureModes = 1 | 1 << 5;
	program.PSCombinerCount = 0x11103;
	for (int stage = 0; stage < 3; stage++)
	{
		DWORD const kind = next() % 6;
		program.PSRGBInputs[stage] = four_inputs(8);
		program.PSAlphaInputs[stage] = four_inputs(8);
		program.PSRGBOutputs[stage] = 0xcd0 | (kind == 0 ? 0x2000 : kind == 1 ? 0x4000 : 0) | next() % 5 << 15;
		program.PSAlphaOutputs[stage] = 0xcd0 | next() % 5 << 15;
		program.PSConstant0[stage] = next();
		program.PSConstant1[stage] = next();
	}
	program.PSC0Mapping = program.PSC1Mapping = 0xfffff210;
	program.PSFinalCombinerConstants = 0x1ff;
	program.PSFinalCombinerConstant0 = next();
	program.PSFinalCombinerConstant1 = next();
	program.PSFinalCombinerInputsABCD = four_inputs(2);
	program.PSFinalCombinerInputsEFG = 0x1c00;
	D3DDevice_SetPixelShaderProgram(&program);
}

/* the program and the textures of a kind of read */
static void use_kind(DWORD kind, DWORD mapping)
{
	D3DBaseTexture *read[4] = { NULL, NULL, NULL, NULL };
	for (DWORD stage = 0; stage < 4; stage++)
		sampler_states(stage, kind >= LEVEL ? D3DTEXF_POINT : D3DTEXF_NONE,
			kind == SHADOW || ((kind == PUSHED || kind == CUBE || kind == CUBE_LEVEL) && stage == 0) ? 3 : 1);
	for (DWORD stage = 0; stage < 2 && (kind == BLENDED || kind == COMBINED); stage++)
	{
		D3DDevice_SetTextureStageState(stage, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
		D3DDevice_SetTextureStageState(stage, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
		D3DDevice_SetTextureStageState(stage, D3DTSS_MIPFILTER, D3DTEXF_NONE);
	}
	/* (added to the target, or taken from it: the target's byte over 255
	   counts whole) */
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, kind == BLENDED);
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, 1);
	D3DDevice_SetRenderState(D3DRS_DESTBLEND, 1);
	D3DDevice_SetRenderState(D3DRS_BLENDOP, mapping & 1 ? 0x8006 : 0x800b);
	switch (kind)
	{
	case FLAT: case ONE_W: case BLENDED: case LEVEL: case FAR_LEVEL:
		read[0] = (D3DBaseTexture *)flat;
		use_pixel_program(1, 0, 0);
		break;
	case VOLUME:
		read[0] = (D3DBaseTexture *)volume;
		use_pixel_program(2, 0, 0);
		break;
	case CUBE: case CUBE_LEVEL:
		read[0] = (D3DBaseTexture *)cube;
		use_pixel_program(3, 0, 0);
		break;
	case SHADOW:
		read[0] = (D3DBaseTexture *)&map;
		use_pixel_program(2, 0, 0);
		break;
	case PRODUCTS:
		/* stage 0's texel a vector, stage 2 read at the products of stage
		   1's and its own coordinates with it */
		read[0] = (D3DBaseTexture *)vectors;
		read[2] = (D3DBaseTexture *)flat;
		use_pixel_program(1 | 17 << 5 | 9 << 10, mapping | mapping << 4, 2);
		break;
	case REFLECTED: case MIRROR_LEVEL:
		read[0] = (D3DBaseTexture *)up;
		read[3] = (D3DBaseTexture *)cube;
		use_pixel_program(1 | 17 << 5 | 17 << 10 | 12 << 15, 0x111, 3);
		break;
	case COMBINED:
		read[0] = read[1] = (D3DBaseTexture *)flat;
		use_any_combiners();
		break;
	default:
	{
		/* stage 1 read at its own place moved by what stage 0 read out of
		   the target: its blue across, its green down */
		static float const numbers[4] = { 255.0f / SIDE, 0.0f, 0.0f, 255.0f / SIDE };
		read[0] = (D3DBaseTexture *)&target;
		read[1] = (D3DBaseTexture *)flat;
		D3DDevice_SetTextureStageState(1, D3DTSS_BUMPENVMAT00, *(DWORD const *)&numbers[0]);
		D3DDevice_SetTextureStageState(1, D3DTSS_BUMPENVMAT01, *(DWORD const *)&numbers[1]);
		D3DDevice_SetTextureStageState(1, D3DTSS_BUMPENVMAT10, *(DWORD const *)&numbers[2]);
		D3DDevice_SetTextureStageState(1, D3DTSS_BUMPENVMAT11, *(DWORD const *)&numbers[3]);
		use_pixel_program(1 | 6 << 5, 0, 1);
	}
	}
	for (DWORD stage = 0; stage < 4; stage++)
		D3DDevice_SetTexture(stage, read[stage]);
	D3DDevice_SetRenderState(D3DRS_SHADOWFUNC, kind == SHADOW ? 0x204 : 0x200);
}

/* the logarithm to the base 2 of a number from 0.5 to 2 */
static float log2_of(double x)
{
	double sum = 0.0, part = 1.0;
	for (int i = 0; i < 40; i++, part *= 0.5)
	{
		if (x >= 2.0)
		{
			x *= 0.5;
			sum += part;
		}
		else if (x < 1.0)
		{
			x *= 2.0;
			sum -= part;
		}
		x *= x;
	}
	return (float)sum;
}

/* one over so many texels, any line of them: exact in a float */
static float line_of(DWORD side)
{
	return (float)(1 + next() % (side - 1)) / (float)side;
}

static void random_draw(DWORD kind)
{
	/* what a byte, or a pair of them, is over, by the mapping */
	static float const overs[6] = { 1.0f, 127.0f, 127.5f, 127.0f, 65535.0f, 32767.0f };
	DWORD const mapping = 1 + next() % 5, turned = next() % 2, flip = next() % 2;
	/* (a cube map's face is 64 texels and is drawn a texel to a pixel; with
	   one w the area is no whole number) */
	float const wide = kind >= CUBE_LEVEL ? 60.0f : (float)(30 + next() % 200) + (kind == ONE_W ? between(0.0f, 1.0f) : 0.0f);
	float const high = kind >= CUBE_LEVEL ? 60.0f : (float)(20 + next() % 160) + (kind == ONE_W ? between(0.0f, 1.0f) : 0.0f);
	float const x0 = (float)(next() % 520), y0 = (float)(next() % 400);
	float const lines[3] = { line_of(kind == VOLUME ? SOLID : SIDE), line_of(kind == VOLUME ? SOLID : SIDE), line_of(SOLID) };
	float const w = between(100.0f, 2000.0f), depth = (float)(1000 + next() % 16000000), rate = between(0.6f, 1.6f);
	corner_of corners[4];
	use_kind(kind, mapping);
	if (kind >= LEVEL && kind <= MIRROR_LEVEL)
	{
		/* the bias that puts the level of so many texels a pixel half-way
		   between two */
		float const bias = -log2_of(rate) + (float)(next() % 3);
		D3DDevice_SetTextureStageState(kind == MIRROR_LEVEL ? 3 : 0, D3DTSS_MIPMAPLODBIAS, *(DWORD const *)&bias);
	}
	for (int i = 0; i < 4; i++)
	{
		corner_of &c = corners[i];
		bool const right = i == 1 || i == 2, low = i >= 2;
		/* the fourth coordinate, and a coordinate that crosses the texels
		   while the other one stays on its line */
		float const q = between(0.6f, 1.8f), along = between(-0.3f, 0.3f) + (low ? 1.5f : 0.0f);
		float *s = c.sets[0];
		c.x = x0 + (right ? wide : 0.0f);
		c.y = y0 + (low ? high : 0.0f);
		c.w = w * between(0.5f, 3.0f);
		c.colour = kind == COMBINED ? next() : 0xff0055aau;
		for (int set = 0; set < 4; set++)
			for (int k = 0; k < 4; k++)
				c.sets[set][k] = k == 3 ? 1.0f : 0.0f;
		switch (kind)
		{
		case FLAT:
			s[turned] = lines[0] * q;
			s[1 - turned] = (flip ? lines[1] : along) * q;
			s[3] = q;
			break;
		case VOLUME:
			s[0] = (flip ? lines[0] : along) * q;
			s[1] = lines[1] * q;
			s[2] = lines[2] * q;
			s[3] = q;
			break;
		case CUBE:
			/* a face, the largest part its own at each corner, and a place on
			   it: 0 to 1 is -1 to 1 of that part */
			s[(turned + 2) % 3] = flip ? -q : q;
			s[turned] = (lines[0] * 2.0f - 1.0f) * q;
			s[(turned + 1) % 3] = (lines[1] * 2.0f - 1.0f) * q;
			break;
		case SHADOW:
			/* in texels, and the depth that every second texel holds */
			s[0] = (flip ? lines[0] * MAP : 20.0f + along * 40.0f) * q;
			s[1] = lines[1] * MAP * q;
			s[2] = depth * q;
			s[3] = q;
			break;
		case PRODUCTS:
		{
			/* a byte k is k / 127 and so on: times 127 / 64 it is a line of
			   the texture stage 2 reads. A pair of bytes has 1024 to a line
			   (65535 / 1024: every sixteenth lies on one) */
			float const over = overs[mapping] / (mapping > 3 ? 1024.0f : mapping == 2 ? SIDE / 2.0f : (float)SIDE);
			s[0] = right ? 1.0f : 0.0f;
			s[1] = low ? 1.0f : 0.0f;
			c.sets[1][0] = c.sets[2][1] = over;
			/* (two pairs: the third part is a square root, and thousands of
			   times it make a step of it a good part of a texel) */
			if (mapping == 5)
				c.sets[1][2] = 4000.0f;
			break;
		}
		case REFLECTED:
			/* the vector is 0, 0 and a length of its own at each corner; the
			   eye's reflection about it is the eye, its first two parts
			   turned: a place on the line of the face its third part has */
			s[0] = s[1] = 0.5f;
			c.sets[1][3] = (lines[0] * 2.0f - 1.0f) * q;
			c.sets[2][3] = (lines[1] * 2.0f - 1.0f) * q;
			c.sets[3][2] = between(0.4f, 2.5f);
			c.sets[3][3] = q;
			break;
		case PUSHED:
			s[0] = right ? (float)SIDE : 0.0f;
			s[1] = low ? (float)SIDE : 0.0f;
			c.sets[1][0] = lines[0] * q;
			c.sets[1][1] = lines[1] * q;
			c.sets[1][3] = q;
			break;
		case ONE_W:
			/* so many texels a pixel that a step of the change across one
			   is a good part of a texel at the rectangle's other end */
			c.w = w;
			s[0] = (c.x - x0) * rate * 5.0f;
			s[1] = (c.y - y0) * rate * 5.0f;
			if (turned)
			{
				float const other = s[0];
				s[0] = s[1];
				s[1] = other;
			}
			break;
		case BLENDED: case COMBINED:
			c.x = x0 * 0.5f + (right ? wide * 3.0f : 0.0f);
			c.y = y0 * 0.5f + (low ? high * 3.0f : 0.0f);
			s[0] = (right ? 1.7f : 0.1f) * q;
			s[1] = (low ? 1.4f : 0.2f) * q;
			s[3] = q;
			for (int k = 0; k < 4; k++)
				c.sets[1][k] = s[k == 3 ? 3 : 1 - (k & 1)] * (k == 3 ? 1.0f : 0.7f);
			break;
		default:
		{
			/* w's that are not all the same, so that the level is worked out
			   at each pixel, but nearly: so many texels a pixel both ways as x
			   (or y) grows, whose level is half-way between two everywhere.
			   Or the level changes over the rectangle, and the texture is
			   repeated thousands of times before it: the change is then the
			   small difference of two large numbers */
			float const x = (turned ? c.y - y0 : c.x - x0) * rate, y = (turned ? c.x - x0 : c.y - y0) * 0.125f;
			float const u = (x + y) / SIDE, v = (x - y) / SIDE;
			c.w = kind == FAR_LEVEL ? w * (right ? 2.0f : 1.0f) * (low ? 1.5f : 1.0f) : i == 1 ? w * 1.0000005f : w;
			if (kind < CUBE_LEVEL)
			{
				float const away = kind == FAR_LEVEL ? 8000.0f : 0.0f;
				s[0] = u + away;
				s[1] = v + away;
			}
			else
			{
				/* (a face goes from -1 to 1 of its largest part) */
				float part[3];
				part[(turned + 2) % 3] = flip ? -4.0f : 4.0f;
				part[turned] = (u * 2.0f - 0.9f) * 4.0f;
				part[(turned + 1) % 3] = (v * 2.0f - 0.7f) * 4.0f;
				if (kind == CUBE_LEVEL)
					for (int k = 0; k < 3; k++)
						s[k] = part[k];
				else
				{
					/* the same direction as an eye's reflection about a
					   vector of another length at each corner (REFLECTED) */
					s[0] = s[1] = 0.5f;
					c.sets[1][3] = -part[0];
					c.sets[2][3] = -part[1];
					c.sets[3][3] = part[2];
					c.sets[3][2] = between(0.4f, 2.5f);
				}
			}
		}
		}
	}
	if (kind == SHADOW)
	{
		D3DLOCKED_RECT locked;
		D3DTexture_LockRect(map_memory, 0, &locked, NULL, 0);
		for (DWORD y = 0; y < MAP; y++)
			for (DWORD x = 0; x < MAP; x++)
				((DWORD *)((BYTE *)locked.pBits + y * locked.Pitch))[x] = ((DWORD)depth + (((x ^ y) & 1) ? 0 : next() % 3)) << 8;
		D3DTexture_UnlockRect(map_memory, 0);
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
	void *device = NULL;
	D3DSurface *back = NULL, *depth = NULL;
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters,
		(D3DDevice **)&device);
	if (!device)
	{
		printf("FAIL division no device\n");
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
	for (DWORD kind = 0; kind < KINDS; kind++)
	{
		DWORD sum;
		D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
		seed = 0x9e3779b9u + kind * 7919u;
		if (kind == PUSHED)
			draw_target(back, depth);
		D3DDevice_SetRenderTarget(back, depth);
		D3DDevice_SetViewport(&whole_window);
		D3DDevice_Clear(0, NULL, 0xf0, 0xff000000, 1.0f, 0);
		for (int i = 0; kind == BLENDED && i < DRAWS; i++)
			random_draw(FLAT);           /* (what it is blended with) */
		for (int i = 0; i < DRAWS; i++)
			random_draw(kind);
		for (DWORD stage = 0; stage < 4; stage++)
			D3DDevice_SetTexture(stage, NULL);
		sum = checksum(back);
		printf("division %s %08lx\n", kind_names[kind], (unsigned long)sum);
		D3DDevice_Swap(0);
		D3DResource_Release(back);
	}
	{
		unsigned long counts[8], draws[10];
		port_backend_counts(counts);
		port_backend_draw_counts(draws);
		printf("frames checked %lu, different %lu, draws on the backend %lu, not drawn %lu\n", counts[6], counts[7], draws[1],
			draws[2]);
	}
	D3DResource_Release(depth);
	printf("done %d failures\n", test_failures);
	return test_failures != 0;
}
