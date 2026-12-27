/* port/graphics/division_test.cpp tests whether rounding in the pixel stage
   changes the picture. A small error in a quotient can select another texel
   or mip level, or change the result of a shadow comparison.

   Start with enum kind for the test cases. At the end of the file, main draws
   one frame per case and prints its checksum. For each rectangle, random_draw
   calls use_kind to set up the textures and pixel program and corner_sets to
   choose the coordinates at each corner.

   picture_tests.py compares each Vulkan run with the software path, including
   runs that simulate a card's inexact reciprocals (HALO2_PORT_VULKAN_DIVISION,
   port_inverse in graphics_shader_spirv.c). */

#include "test_drawing.h"

enum
{
	WIDTH = 640, HEIGHT = 480,
	SIDE = 64, LEVELS = 5,   /* of the flat texture with mipmaps and the cube map, */
	SOLID = 16, MAP = 128,   /* the sides of the volume and of the shadow map */
	DRAWS = 40               /* per kind, with another 40 behind the blended draws */
};

/* a corner at a window place with its w, its colour and its four texture
   coordinates */
struct corner_of
{
	float x, y, w, sets[4][4];
	DWORD colour;
	bool right, low;
};

static void corner(corner_of const &c)
{
	for (int i = 0; i < 4; i++)
		D3DDevice_SetVertexData4f(textures_program[i].from, c.sets[i][0], c.sets[i][1], c.sets[i][2], c.sets[i][3]);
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

/* FLAT through PUSHED use nearest-texel sampling. Aim at texel boundaries
   so a rounding error can pick a neighbour with a different colour or depth. */
enum kind
{
	FLAT, VOLUME, CUBE,
	SHADOW,         /* a shadow compared with the very depth the map holds */
	PRODUCTS,       /* a flat texture at the dot products of a texel with two stages' coordinates */
	REFLECTED,      /* a cube map where the eye's reflection points */
	PUSHED,         /* a flat texture at a place moved by a texel of a target */
	ONE_W,          /* a flat texture on a rectangle with one w, whose place comes from the change across a pixel */
	/* of two million blended colors some lie within a step of the line between two bytes */
	BLENDED,
	/* a change across a pixel whose level lies half-way between two: of a flat texture, one repeated thousands of times
	   before the rectangle, a cube map, and a cube map by reflection */
	LEVEL, FAR_LEVEL, CUBE_LEVEL, MIRROR_LEVEL,
	/* combiner programs of any kind: whether a card, or its compiler, joined or turned round their sums and products */
	COMBINED,
	KINDS
};
static char const *const kind_names[KINDS] = { "flat", "volume", "cube", "shadow", "products", "reflected", "pushed", "one-w",
	"blended", "level", "far-level", "cube-level", "mirror-level", "combined" };

static D3DTexture *flat, *vectors, *up, *target_memory, *map_memory;
static D3DVolumeTexture *volume;
static D3DCubeTexture *cube;
static D3DTexture target, map;      /* the same memory as a texture to read, */
static D3DSurface target_surface;   /* and as a target to clear */

/* Pack a linear square's row pitch in units of 64 bytes, height and width, each less one. */
static DWORD linear_square_size(DWORD side)
{
	return ((side * 4 / 64 - 1) << 24) | ((side - 1) << 12) | (side - 1);
}

/* Give the colour target and shadow map a linear texture each for storage.
   draw_target fills the colour squares. fill_shadow_map writes the depths. */
static void make_linear_textures(void)
{
	/* Common identifies the resource with one reference. Format describes one linear 2D level. */
	enum
	{
		SURFACE_HEADER = 0x50001, TEXTURE_HEADER = 0x40001,
		LINEAR_32 = 0x12, SHADOW_FORMAT = 0x2e, ONE_LEVEL_2D = 0x10029,
		COLOR_LEVEL = ONE_LEVEL_2D | (LINEAR_32 << 8), DEPTH_LEVEL = ONE_LEVEL_2D | (SHADOW_FORMAT << 8)
	};
	target_memory = D3DDevice_CreateTexture2(SIDE, SIDE, 1, 1, 0, (D3DFORMAT)LINEAR_32, D3DRTYPE_TEXTURE);
	target_surface.Common = SURFACE_HEADER;
	target_surface.Data = target_memory->Data;
	target_surface.Format = COLOR_LEVEL;
	target_surface.Size = linear_square_size(SIDE);
	target.Common = TEXTURE_HEADER;
	target.Data = target_surface.Data;
	target.Format = target_surface.Format;
	target.Size = target_surface.Size;

	map_memory = D3DDevice_CreateTexture2(MAP, MAP, 1, 1, 0, (D3DFORMAT)LINEAR_32, D3DRTYPE_TEXTURE);
	map.Common = TEXTURE_HEADER;
	map.Data = map_memory->Data;
	map.Format = DEPTH_LEVEL;
	map.Size = linear_square_size(MAP);
}

static void fill_textures(void)
{
	D3DLOCKED_RECT locked;
	D3DLOCKED_BOX box;
	seed = 0x2545f491u;
	flat = D3DDevice_CreateTexture2(SIDE, SIDE, 1, LEVELS, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
	cube = (D3DCubeTexture *)D3DDevice_CreateTexture2(SIDE, SIDE, 1, LEVELS, 0, D3DFMT_A8R8G8B8, D3DRTYPE_CUBETEXTURE);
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
	volume = (D3DVolumeTexture *)D3DDevice_CreateTexture2(SOLID, SOLID, SOLID, 1, 0, D3DFMT_A8R8G8B8, D3DRTYPE_VOLUMETEXTURE);
	D3DVolumeTexture_LockBox(volume, 0, &box, NULL, 0);
	for (DWORD z = 0; z < SOLID; z++)
		for (DWORD y = 0; y < SOLID; y++)
			for (DWORD x = 0; x < SOLID; x++)
				((DWORD *)box.pBits)[swizzled(x, y, z, SOLID, SOLID, SOLID)] = next() | 0xff000000u;
	D3DVolumeTexture_UnlockBox(volume, 0);
	/* vectors: any bytes at all; and one that points along the third axis
	   (0, 0, 1 where a byte less 128 is taken over 127) */
	vectors = D3DDevice_CreateTexture2(SIDE, SIDE, 1, 1, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
	D3DTexture_LockRect(vectors, 0, &locked, NULL, 0);
	for (DWORD i = 0; i < SIDE * SIDE; i++)
		((DWORD *)locked.pBits)[i] = next();
	D3DTexture_UnlockRect(vectors, 0);
	up = D3DDevice_CreateTexture2(2, 2, 1, 1, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
	D3DTexture_LockRect(up, 0, &locked, NULL, 0);
	for (DWORD i = 0; i < 4; i++)
		((DWORD *)locked.pBits)[i] = 0xff8080ffu;
	D3DTexture_UnlockRect(up, 0);
	make_linear_textures();
}

static void draw_target(D3DSurface *back, D3DSurface *depth)
{
	D3DDevice_SetRenderTarget(&target_surface, NULL);
	for (DWORD y = 0; y < SIDE; y += 4)
		for (DWORD x = 0; x < SIDE; x += 4)
		{
			set_viewport(x, y, 4, 4);
			D3DDevice_Clear(0, NULL, 0xf0, next(), 1.0f, 0);
		}
	D3DDevice_SetRenderTarget(back, depth);
	set_viewport(0, 0, WIDTH, HEIGHT);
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

/* Each stage gets its own pair of constants. R0's high alpha bit chooses between products. */
enum { FIRST_TEXEL = 8, STAGE_CONSTANTS = 0x11000, SELECT_BY_HIGH_BIT = 0x100 };

/* Show the texel from stage `shown` after mapping texels to vectors for dot products.
   show_register selects its program immediately, so these stages need their mapping set here first. */
static inline __attribute__((always_inline)) void show_dot_stage(D3DPIXELSHADERDEF &program, DWORD modes,
	DWORD mappings, DWORD shown)
{
	DWORD const texel_register = FIRST_TEXEL + shown;
	memset(&program, 0, sizeof(program));
	program.PSTextureModes = modes;
	program.PSDotMapping = mappings;
	program.PSCombinerCount = STAGE_CONSTANTS | SELECT_BY_HIGH_BIT;
	program.PSFinalCombinerInputsABCD = texel_register;
	program.PSFinalCombinerInputsEFG = (0x10 | texel_register) << 8;
	D3DDevice_SetPixelShaderProgram(&program);
}

/* Returns one random combiner input packed into a byte. The low four bits
   select zero, a constant, a vertex color, a texel or a temporary register.
   Bit 4 selects alpha. The upper three bits hold a mapping number from
   zero through mappings - 1. */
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

/* Sets a pixel program with random combiner stages and a final combiner.
   Each stage sends the first product to R1 and the sum to R0. For RGB it can
   take a dot product or select one product instead of adding the two. */
static void use_any_combiners(void)
{
	static D3DPIXELSHADERDEF program;
	memset(&program, 0, sizeof(program));
	program.PSTextureModes = 1 | 1 << 5;
	enum { STAGES = 3, DOT_PRODUCT_AB = 0x2000, SELECT_PRODUCT = 0x4000 };
	DWORD const outputs = (13 << 4) | (12 << 8);  /* A*B to R1, sum or selected product to R0 */
	program.PSCombinerCount = STAGES | STAGE_CONSTANTS | SELECT_BY_HIGH_BIT;
	for (int stage = 0; stage < STAGES; stage++)
	{
		DWORD const kind = next() % 6;
		DWORD const operation = kind == 0 ? DOT_PRODUCT_AB : kind == 1 ? SELECT_PRODUCT : 0;
		program.PSRGBInputs[stage] = four_inputs(8);
		program.PSAlphaInputs[stage] = four_inputs(8);
		program.PSRGBOutputs[stage] = outputs | operation | (next() % 5 << 15);
		program.PSAlphaOutputs[stage] = outputs | (next() % 5 << 15);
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

/* Choose the program and textures for this kind of read.
   Each stage takes five bits of the texture modes. Mode 1 reads a flat texture, 2 a volume or shadow map, 3 a cube map.
   Mode 6 offsets flat texture coordinates by the previous texel. Mode 17 saves a dot product without a texture
   read. Mode 9 uses two dot products as flat texture coordinates. Mode 12 uses three to reflect the eye vector
   and read a cube map. */
static void use_kind(DWORD kind, DWORD mapping)
{
	static D3DPIXELSHADERDEF program;
	D3DBaseTexture *read[4] = { NULL, NULL, NULL, NULL };
	for (DWORD stage = 0; stage < 4; stage++)
		sampler_states(stage, kind >= LEVEL ? D3DTEXF_POINT : D3DTEXF_NONE,
			kind == SHADOW || ((kind == PUSHED || kind == CUBE || kind == CUBE_LEVEL) && stage == 0) ? D3DTADDRESS_CLAMP :
			D3DTADDRESS_WRAP);
	for (DWORD stage = 0; stage < 2 && (kind == BLENDED || kind == COMBINED); stage++)
	{
		D3DDevice_SetTextureStageState(stage, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
		D3DDevice_SetTextureStageState(stage, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
		D3DDevice_SetTextureStageState(stage, D3DTSS_MIPFILTER, D3DTEXF_NONE);
	}
	/* the texel added to the target's colour, or taken from it (0x800b), both whole */
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, kind == BLENDED);
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
	D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
	D3DDevice_SetRenderState(D3DRS_BLENDOP, mapping & 1 ? D3DBLENDOP_ADD : 0x800b);
	switch (kind)
	{
	case FLAT: case ONE_W: case BLENDED: case LEVEL: case FAR_LEVEL:
		read[0] = (D3DBaseTexture *)flat;
		show_register(&program, 1, FIRST_TEXEL);
		break;
	case VOLUME:
		read[0] = (D3DBaseTexture *)volume;
		show_register(&program, 2, FIRST_TEXEL);
		break;
	case CUBE: case CUBE_LEVEL:
		read[0] = (D3DBaseTexture *)cube;
		show_register(&program, 3, FIRST_TEXEL);
		break;
	case SHADOW:
		read[0] = (D3DBaseTexture *)&map;
		show_register(&program, 2, FIRST_TEXEL);
		break;
	case PRODUCTS:
		/* stage 0's texel a vector, stage 2 read at the products of stage
		   1's and its own coordinates with it */
		read[0] = (D3DBaseTexture *)vectors;
		read[2] = (D3DBaseTexture *)flat;
		show_dot_stage(program, 1 | 17 << 5 | 9 << 10, mapping | mapping << 4, 2);
		break;
	case REFLECTED: case MIRROR_LEVEL:
		read[0] = (D3DBaseTexture *)up;
		read[3] = (D3DBaseTexture *)cube;
		show_dot_stage(program, 1 | 17 << 5 | 17 << 10 | 12 << 15, 0x111, 3);
		break;
	case COMBINED:
		read[0] = read[1] = (D3DBaseTexture *)flat;
		use_any_combiners();
		break;
	default:
	{
		/* PUSHED: stage 1 read at its own place moved by what stage 0 read
		   out of the target: its blue across, its green down */
		static float const numbers[4] = { 255.0f / SIDE, 0.0f, 0.0f, 255.0f / SIDE };
		read[0] = (D3DBaseTexture *)&target;
		read[1] = (D3DBaseTexture *)flat;
		D3DDevice_SetTextureStageState(1, D3DTSS_BUMPENVMAT00, *(DWORD const *)&numbers[0]);
		D3DDevice_SetTextureStageState(1, D3DTSS_BUMPENVMAT01, *(DWORD const *)&numbers[1]);
		D3DDevice_SetTextureStageState(1, D3DTSS_BUMPENVMAT10, *(DWORD const *)&numbers[2]);
		D3DDevice_SetTextureStageState(1, D3DTSS_BUMPENVMAT11, *(DWORD const *)&numbers[3]);
		show_register(&program, 1 | 6 << 5, FIRST_TEXEL + 1);
	}
	}
	for (DWORD stage = 0; stage < 4; stage++)
		D3DDevice_SetTexture(stage, read[stage]);
	/* 0x200 means the shadow comparison never passes. */
	D3DDevice_SetRenderState(D3DRS_SHADOWFUNC, kind == SHADOW ? D3DCMP_GREATER : 0x200);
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

/* Picks a random interior texel boundary as a fraction of the side length.
   Both side lengths are powers of two, so the fraction is exact in a float. */
static float line_of(DWORD side)
{
	return (float)(1 + next() % (side - 1)) / (float)side;
}

/* what a draw has in common at its four corners */
struct draw_numbers
{
	DWORD kind;
	DWORD mapping;                       /* dot-product mapping, or blend operation by its low bit */
	DWORD turned, flip;                  /* FLAT chooses the fixed axis and whether to fix both */
	                                     /* CUBE chooses the face axis and its sign */
	float wide, high, x0, y0;            /* rectangle size and top left */
	float lines[3];                      /* texel boundaries as fractions of the side length */
	float w, depth, rate;                /* base w, shadow reference and texture coordinate scale */
};

/* a corner's coordinates in the four kinds whose level of detail counts, LEVEL to MIRROR_LEVEL */
static void level_corner(draw_numbers const &d, corner_of &c)
{
	float *s = c.sets[0];
	/* Vary w slightly to force a mip level calculation at each pixel of the first triangle.
	   Along one screen axis, u and v each change by `rate` texels per pixel.
	   Their combined change is sqrt(2) times `rate`, so subtracting log2(rate)
	   in random_draw puts the level near a half-integer.
	   FAR_LEVEL varies w more and adds 8000 to both coordinates to test
	   the small difference between two large values. */
	float const x = (d.turned ? c.y - d.y0 : c.x - d.x0) * d.rate, y = (d.turned ? c.x - d.x0 : c.y - d.y0) * 0.125f;
	float const u = (x + y) / SIDE, v = (x - y) / SIDE;
	if (d.kind == FAR_LEVEL)
		c.w = d.w * (c.right ? 2.0f : 1.0f) * (c.low ? 1.5f : 1.0f);
	else
		c.w = c.right && !c.low ? d.w * 1.0000005f : d.w;
	if (d.kind < CUBE_LEVEL)
	{
		float const away = d.kind == FAR_LEVEL ? 8000.0f : 0.0f;
		s[0] = u + away;
		s[1] = v + away;
	}
	else
	{
		/* (a face goes from -1 to 1 of its largest part) */
		float part[3];
		part[(d.turned + 2) % 3] = d.flip ? -4.0f : 4.0f;
		part[d.turned] = (u * 2.0f - 0.9f) * 4.0f;
		part[(d.turned + 1) % 3] = (v * 2.0f - 0.7f) * 4.0f;
		if (d.kind == CUBE_LEVEL)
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

/* a corner of a draw by two dot products of a texel, whose places are to be texel boundaries */
static void product_corner(draw_numbers const &d, corner_of &c)
{
	/* Divisors used by port_dot_vector for each byte or byte pair. */
	static float const mapping_divisors[6] = { 1.0f, 127.0f, 127.5f, 127.0f, 65535.0f, 32767.0f };
	/* Cancel the mapping divisor to put byte values on texel boundaries.
	   Mapping 2 adds half a unit, so double its scale. For byte pairs,
	   every sixteenth value lands on a boundary of the 64-texel texture. */
	float const coordinate_scale = mapping_divisors[d.mapping] /
		(d.mapping > 3 ? 1024.0f : d.mapping == 2 ? SIDE / 2.0f : (float)SIDE);
	c.sets[0][0] = c.right ? 1.0f : 0.0f;
	c.sets[0][1] = c.low ? 1.0f : 0.0f;
	c.sets[1][0] = c.sets[2][1] = coordinate_scale;
	/* Mapping 5 computes the third component with a square root.
	   Multiply it by 4000 to magnify rounding errors in the first dot product. */
	if (d.mapping == 5)
		c.sets[1][2] = 4000.0f;
}

/* Sets the corner's texture coordinates for this kind of draw.
   For projected reads, q is the fourth coordinate. For CUBE, q is the
   magnitude of the largest component of the direction. Some draws use
   along to cross texels on one axis while another stays on a boundary. */
static void corner_sets(draw_numbers const &d, float q, float along, corner_of &c)
{
	float *s = c.sets[0];
	switch (d.kind)
	{
	case FLAT:
		s[d.turned] = d.lines[0] * q;
		s[1 - d.turned] = (d.flip ? d.lines[1] : along) * q;
		s[3] = q;
		break;
	case VOLUME:
		s[0] = (d.flip ? d.lines[0] : along) * q;
		s[1] = d.lines[1] * q;
		s[2] = d.lines[2] * q;
		s[3] = q;
		break;
	case CUBE:
		/* The component with the largest magnitude selects the cube axis.
		   Its sign selects the face. Its magnitude is q at this corner.
		   Map the two texel boundaries from [0, 1] to [-q, q] to get
		   the other two components. */
		s[(d.turned + 2) % 3] = d.flip ? -q : q;
		s[d.turned] = (d.lines[0] * 2.0f - 1.0f) * q;
		s[(d.turned + 1) % 3] = (d.lines[1] * 2.0f - 1.0f) * q;
		break;
	case SHADOW:
		/* in texels, and the depth that every second texel holds */
		s[0] = (d.flip ? d.lines[0] * MAP : 20.0f + along * 40.0f) * q;
		s[1] = d.lines[1] * MAP * q;
		s[2] = d.depth * q;
		s[3] = q;
		break;
	case PRODUCTS:
		product_corner(d, c);
		break;
	case REFLECTED:
		/* The normal points along the positive z axis. Give it a different
		   length at each corner. Reflection about this normal reverses
		   the eye vector's x and y components and keeps z. The result
		   points at texel boundaries on the positive z face. */
		s[0] = s[1] = 0.5f;
		c.sets[1][3] = (d.lines[0] * 2.0f - 1.0f) * q;
		c.sets[2][3] = (d.lines[1] * 2.0f - 1.0f) * q;
		c.sets[3][2] = between(0.4f, 2.5f);
		c.sets[3][3] = q;
		break;
	case PUSHED:
		s[0] = c.right ? (float)SIDE : 0.0f;
		s[1] = c.low ? (float)SIDE : 0.0f;
		c.sets[1][0] = d.lines[0] * q;
		c.sets[1][1] = d.lines[1] * q;
		c.sets[1][3] = q;
		break;
	case ONE_W:
		/* Keep w constant and cross many texels per pixel. A small rounding
		   error in the coordinate change per pixel can then add up to a
		   substantial fraction of a texel at the far end of the rectangle. */
		c.w = d.w;
		s[0] = (c.x - d.x0) * d.rate * 5.0f;
		s[1] = (c.y - d.y0) * d.rate * 5.0f;
		if (d.turned)
		{
			float const other = s[0];
			s[0] = s[1];
			s[1] = other;
		}
		break;
	case BLENDED: case COMBINED:
		c.x = d.x0 * 0.5f + (c.right ? d.wide * 3.0f : 0.0f);
		c.y = d.y0 * 0.5f + (c.low ? d.high * 3.0f : 0.0f);
		s[0] = (c.right ? 1.7f : 0.1f) * q;
		s[1] = (c.low ? 1.4f : 0.2f) * q;
		s[3] = q;
		c.sets[1][0] = 0.7f * s[1];
		c.sets[1][1] = 0.7f * s[0];
		c.sets[1][2] = 0.7f * s[1];
		c.sets[1][3] = s[3];
		break;
	default:         /* (LEVEL to MIRROR_LEVEL) */
		level_corner(d, c);
	}
}

/* depths to compare with: every second texel has the draw's own, the others up to two steps more */
static void fill_shadow_map(float depth)
{
	D3DLOCKED_RECT locked;
	D3DTexture_LockRect(map_memory, 0, &locked, NULL, 0);
	for (DWORD y = 0; y < MAP; y++)
		for (DWORD x = 0; x < MAP; x++)
			((DWORD *)((BYTE *)locked.pBits + y * locked.Pitch))[x] = ((DWORD)depth + (((x ^ y) & 1) ? 0 : next() % 3)) << 8;
	D3DTexture_UnlockRect(map_memory, 0);
}

static void random_draw(DWORD kind)
{
	draw_numbers d;
	corner_of corners[4];
	d.kind = kind;
	d.mapping = 1 + next() % 5;
	d.turned = next() % 2;
	d.flip = next() % 2;
	/* Start the cube mip tests and COMBINED at 60 by 60 pixels.
	   ONE_W adds a random fraction to each dimension. */
	d.wide = kind >= CUBE_LEVEL ? 60.0f : (float)(30 + next() % 200) + (kind == ONE_W ? between(0.0f, 1.0f) : 0.0f);
	d.high = kind >= CUBE_LEVEL ? 60.0f : (float)(20 + next() % 160) + (kind == ONE_W ? between(0.0f, 1.0f) : 0.0f);
	d.x0 = (float)(next() % 520);
	d.y0 = (float)(next() % 400);
	d.lines[0] = line_of(kind == VOLUME ? SOLID : SIDE);
	d.lines[1] = line_of(kind == VOLUME ? SOLID : SIDE);
	d.lines[2] = line_of(SOLID);
	d.w = between(100.0f, 2000.0f);
	d.depth = (float)(1000 + next() % 16000000);
	d.rate = between(0.6f, 1.6f);
	use_kind(kind, d.mapping);
	if (kind >= LEVEL && kind <= MIRROR_LEVEL)
	{
		/* the bias that puts the level of so many texels a pixel half-way
		   between two */
		float const bias = -log2_of(d.rate) + (float)(next() % 3);
		D3DDevice_SetTextureStageState(kind == MIRROR_LEVEL ? 3 : 0, D3DTSS_MIPMAPLODBIAS, *(DWORD const *)&bias);
	}
	for (int i = 0; i < 4; i++)
	{
		corner_of &c = corners[i];
		c.right = i == 1 || i == 2;
		c.low = i >= 2;
		float const q = between(0.6f, 1.8f), along = between(-0.3f, 0.3f) + (c.low ? 1.5f : 0.0f);
		c.x = d.x0 + (c.right ? d.wide : 0.0f);
		c.y = d.y0 + (c.low ? d.high : 0.0f);
		c.w = d.w * between(0.5f, 3.0f);
		c.colour = kind == COMBINED ? next() : 0xff0055aau;
		for (int set = 0; set < 4; set++)
			for (int k = 0; k < 4; k++)
				c.sets[set][k] = k == 3 ? 1.0f : 0.0f;
		corner_sets(d, q, along, c);
	}
	if (kind == SHADOW)
		fill_shadow_map(d.depth);
	quad(corners);
}

int main()
{
	D3DPRESENT_PARAMETERS parameters = present_parameters(WIDTH, HEIGHT);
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
	load_own_program(textures_program, 4);
	set_window_constants(WIDTH, HEIGHT, DEPTH_STEPS);
	for (DWORD kind = 0; kind < KINDS; kind++)
	{
		DWORD sum;
		D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
		seed = 0x9e3779b9u + kind * 7919u;
		if (kind == PUSHED)
			draw_target(back, depth);
		D3DDevice_SetRenderTarget(back, depth);
		set_viewport(0, 0, WIDTH, HEIGHT);
		D3DDevice_Clear(0, NULL, 0xf0, 0xff000000, 1.0f, 0);
		for (int i = 0; kind == BLENDED && i < DRAWS; i++)
			random_draw(FLAT);           /* (what it is blended with) */
		for (int i = 0; i < DRAWS; i++)
			random_draw(kind);
		for (DWORD stage = 0; stage < 4; stage++)
			D3DDevice_SetTexture(stage, NULL);
		sum = checksum(back, WIDTH, HEIGHT);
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
	return test_end();
}
