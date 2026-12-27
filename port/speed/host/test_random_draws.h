/* port/speed/host/test_random_draws.h: random draws of a few triangles over
   random textures, and random colour programs, for the host tests of what a
   draw's plan makes of its program.

   Start with test_textures_made to fill the textures. test_random_draw
   builds a complete draw. A test can also assemble its own draw from the
   parts below. Call test_memory_before for each draw to set the initial
   color and depth words and occasionally change a texture. */

#ifndef PORT_SPEED_TEST_RANDOM_DRAWS_H
#define PORT_SPEED_TEST_RANDOM_DRAWS_H

#include "test_twice.h"

#define TEST_TEXTURES 42
#define TEST_KINDS 14
#define TEST_ROOM (70u * 1024u)

static BYTE __attribute__((aligned(64))) test_bytes[TEST_TEXTURES][TEST_ROOM];
static DWORD test_palettes[TEST_TEXTURES][256];
static struct port_sampler test_textures[TEST_TEXTURES];

/* Fills texture WHICH in the format its number selects. The formats include
   words and half words, gray values, palette indices, compressed blocks and
   pairs, any of whose four parts may be signed.
   The layout is in rows, in swizzled order or in blocks.
   One texture in five repeats its first texel or compressed block. A block
   can contain several colors. The others use random bytes or zeros. For
   some formats the test also sets some or all alpha values to zero.
   With DARK, most textures get extra stretches of zeros. */
static void test_texture(unsigned which, int dark)
{
	static int const kinds[TEST_KINDS] = { PORT_TEXEL_ARGB8888, PORT_TEXEL_ARGB8888, PORT_TEXEL_ARGB4444, PORT_TEXEL_ARGB1555,
		PORT_TEXEL_AY8, PORT_TEXEL_A8, PORT_TEXEL_A8Y8, PORT_TEXEL_P8, PORT_TEXEL_DXT1, PORT_TEXEL_DXT3, PORT_TEXEL_DXT5,
		PORT_TEXEL_XRGB8888, PORT_TEXEL_Y8, PORT_TEXEL_PAIR };
	static unsigned const bytes[TEST_KINDS] = { 4, 4, 2, 2, 1, 1, 2, 1, 0, 0, 0, 4, 1, 2 };
	struct port_sampler *s = &test_textures[which];
	unsigned kind = which % TEST_KINDS, blocks = !bytes[kind], unit = blocks ? kinds[kind] == PORT_TEXEL_DXT1 ? 8 : 16 : bytes[kind];
	unsigned i, one_colour = test_next(5) == 0, zeros = dark && test_next(4);
	DWORD past;
	memset(s, 0, sizeof(*s));
	s->on = 1;
	s->kind = kinds[kind] + (kinds[kind] == PORT_TEXEL_PAIR ? (int)test_next(16) : 0);
	s->bits = test_bytes[which];
	s->palette = test_palettes[which];
	s->linear = kind == 0;
	s->swizzled = !blocks && !s->linear;
	s->bytes = blocks ? 0 : unit;
	s->width = s->linear ? 40 + test_next(100) : 4u << test_next(5);
	s->height = s->linear ? 20 + test_next(60) : 4u << test_next(5);
	s->depth = 1;
	s->mip_levels = s->linear ? 1 : 1 + test_next(3);
	past = test_levels_in_memory(s, unit);
	for (i = 0; i < 256; i++)
	{
		DWORD const word = test_word();
		test_palettes[which][i] = word & (test_next(2) ? 0xffffffffu : 0x00ffffffu);
	}
	for (i = 0; i + unit <= past; i += unit)
	{
		BYTE *to = &test_bytes[which][i];
		unsigned part, like = test_next(zeros ? 12 : 3);        /* 1 requests zero alpha where handled below. 2 clears all bytes. */
		if (one_colour && i)
		{
			memcpy(to, test_bytes[which], unit);
			continue;
		}
		for (part = 0; part < unit; part++)
			to[part] = like == 2 || (zeros && i % (past / 4 + 1) < past / 8) ? 0 : (BYTE)test_next(256);
		if (like == 1 && kinds[kind] == PORT_TEXEL_ARGB8888)
			to[3] = 0;
		else if (like == 1 && unit == 2)
			to[1] &= kinds[kind] == PORT_TEXEL_ARGB1555 ? 0x7f : kinds[kind] == PORT_TEXEL_A8Y8 || kinds[kind] == PORT_TEXEL_PAIR ? 0 : 0x0f;
		else if (like == 1 && kinds[kind] == PORT_TEXEL_DXT1)
		{
			/* the second colour the larger, and four texels of the last
			   index, which then is an alpha of 0 */
			to[1] &= 0x7f;
			to[3] |= 0x80;
			to[4 + test_next(4)] = 0xff;
		}
		else if (like == 1 && unit == 16)
			memset(to, 0, 8);
	}
}

static void test_textures_made(int dark)
{
	unsigned k;
	for (k = 0; k < TEST_TEXTURES; k++)
		test_texture(k, dark);
}

/* the memory before draw D: every word another, the depths near or far. Now
   and then a texture's bytes change, as the device tells the drawing */
static void test_memory_before(unsigned d, int dark)
{
	unsigned k;
	if (d % 64 == 63)
	{
		test_texture(test_next(TEST_TEXTURES), dark);
		port_memory_epoch++;
	}
	for (k = 0; k < TEST_WORDS; k++)
	{
		test_before[k] = (k + d) * 2654435761u;
		test_depth_before[k] = (test_next(2) ? 0xffffffu : 400u) << 8 | (k & 3);
	}
}

/* ---- the parts of a draw */

enum { TEST_CMP_NEVER = 0x200, TEST_CMP_LESS = 0x201, TEST_ADDRESS_MIRROR = 2 };

/* Flat mode reads a 2D texture. Coordinate mode uses the coordinates themselves as the color. */
enum { TEST_MODE_FLAT = 1, TEST_MODE_COORDINATES = 4 };

static void test_random_alpha_test(void)
{
	test_pixel.alpha_test = 1;
	test_pixel.alpha_function = TEST_CMP_NEVER + test_next(8);
	test_pixel.alpha_reference = test_next(256);
}

static void test_random_depth_and_stencil(void)
{
	if (test_next(3))
	{
		test_pixel.depth = D3DZB_USEW;
		test_pixel.depth_function = TEST_CMP_LESS + test_next(7);   /* exclude never */
		test_pixel.writes_depth = test_next(3) != 0;
		test_near_and_far(&test_pixel);
	}
	if (test_next(5) == 0)
	{
		test_pixel.stencil = 1;
		test_pixel.stencil_function = TEST_CMP_NEVER + test_next(8);
		test_pixel.stencil_reference = test_next(4);
		test_pixel.stencil_mask = 3;
		test_pixel.stencil_write_mask = 0xff;
		test_pixel.stencil_fail = test_pixel.stencil_depth_fail = D3DSTENCILOP_KEEP;
		test_pixel.stencil_pass = test_next(2) ? D3DSTENCILOP_REPLACE : D3DSTENCILOP_KEEP;
	}
}

/* any texture in STAGE, by any address modes and filters */
static struct port_sampler *test_random_sampler(unsigned stage)
{
	static DWORD const address[] = { D3DTADDRESS_WRAP, D3DTADDRESS_WRAP, D3DTADDRESS_WRAP, D3DTADDRESS_CLAMP, D3DTADDRESS_CLAMP,
		TEST_ADDRESS_MIRROR, D3DTADDRESS_BORDER, D3DTADDRESS_BORDER };
	struct port_sampler *s = &test_pixel.samplers[stage];
	*s = test_textures[test_next(TEST_TEXTURES)];
	s->address_u = address[test_next(8)];
	s->address_v = address[test_next(8)];
	s->address_w = D3DTADDRESS_WRAP;
	s->border = test_next(2) ? test_next(0x10000) : test_next(0x10000) * 0x10001u;
	/* Give both magnification filters equal weight and usually match them for minification. */
	s->mag_filter = D3DTEXF_POINT + test_next(2);
	s->min_filter = test_next(4) ? s->mag_filter : D3DTEXF_POINT + D3DTEXF_LINEAR - s->mag_filter;
	s->mip_reads = s->mip_levels > 1 && test_next(4);
	s->mip_filter = s->mip_reads ? D3DTEXF_POINT + test_next(2) : D3DTEXF_NONE;
	s->lod_bias = test_next(3) ? 0.0f : 3.0f * test_part() - 0.5f;
	test_pixel.texture_modes[stage] = TEST_MODE_FLAT;
	return s;
}

/* triangles anywhere, WEIGHED through 1/w or not; with DARK some have a
   colour of 0. Now and then a coordinate is NaN, or very far */
static void test_random_triangles(unsigned stages, int weighed, int dark)
{
	unsigned k, i, part, stage;
	for (k = 0; k < TEST_TRIANGLES; k++)
	{
		struct port_triangle *t = &test_triangles[k];
		float ox = TEST_WIDTH * test_part(), oy = TEST_HEIGHT * test_part(), size = 10.0f + 150.0f * test_part();
		float w = 100.0f + 1000.0f * test_part(), reach = test_next(2) ? 10.0f : 100.0f;
		for (i = 0; i < 3; i++)
		{
			t->x[i] = ox + size * (test_part() - 0.5f);
			t->y[i] = oy + size * (test_part() - 0.5f);
			t->w[i] = weighed ? 100.0f + 1000.0f * test_part() : w;
			t->z[i] = 1000.0f;
			t->fog[i] = 1.0f;
			for (part = 0; part < 4; part++)
			{
				t->color[i][part] = !dark || k & 1 ? test_part() : 0.0f;
				t->specular[i][part] = !dark || k & 2 ? test_part() : 0.0f;
			}
			for (stage = 0; stage < stages; stage++)
			{
				struct port_sampler const *s = &test_pixel.samplers[stage];
				t->texture[i][stage][0] = reach * (test_part() - 0.3f) / (s->linear ? 1.0f : (float)s->width);
				t->texture[i][stage][1] = reach * (test_part() - 0.3f) / (s->linear ? 1.0f : (float)s->height);
				t->texture[i][stage][3] = 1.0f;
			}
		}
	}
	if (test_next(12) == 0)
	{
		float const odd = test_next(2) ? __builtin_nanf("") : 1.0e30f;
		struct port_triangle *t = &test_triangles[test_next(TEST_TRIANGLES)];
		unsigned const corner = test_next(3), of = test_next(stages);
		t->texture[corner][of][test_next(2)] = odd;
	}
}

/* ---- a draw of a random program

   A stage of a colour program takes four inputs, A to D, a byte each: the
   register in bits 0 to 3, 0x10 for its alpha, and in bits 5 to 7 a mapping
   (1 turns a number into what it lacks to 1, so 0x20, that of register 0, is a
   1). Its results are A times B, C times D and their sum. The registers
   are 0 nothing, 1 and 2 the constants, 3 the fog's colour, 4 and 5 the first
   and the second colour, 8 to 11 the texels, 12 (0xc) R0 and 13 R1. The final
   step also has 14, the second colour and R0 added, and 15, its own E times F.
   graphics_pixel_colour.c works a program out. */

/* a register an input may read: often a texel */
static unsigned test_register(void)
{
	static unsigned char const others[] = { 0, 1, 2, 3, 4, 4, 5, 12, 12, 12, 13, 13 };
	return test_next(5) < 2 ? 8 + test_next(4) : others[test_next(12)];
}

/* four inputs: any mapping in one of four, else the number as it is */
static DWORD test_inputs(unsigned alpha)
{
	DWORD out = 0;
	int k;
	for (k = 0; k < 4; k++)
		out = out << 8 | (test_next(4) ? 0 : test_next(8)) << 5 | (alpha || test_next(5) == 0 ? 16u : 0u) | test_register();
	return out;
}

enum { TEST_SELECT_PRODUCT = 1u << 14 };

/* where a stage's results go: C times D in bits 0 to 3, A times B in 4 to 7, the
   sum in 8 to 11 */
static DWORD test_outputs(int alpha)
{
	static unsigned char const to[] = { 0, 12, 12, 13, 13, 8, 9, 4 };
	DWORD ab = to[test_next(8)], cd = to[test_next(8)], sum = test_next(3) ? 12 : 0, out;
	/* (each result a register of its own) */
	if (cd == ab)
		cd = 0;
	if (sum == ab || sum == cd)
		sum = 0;
	out = cd | ab << 4 | sum << 8;
	if (test_next(5) == 0)
		out |= test_next(6) << 15;              /* scaled, or half taken off */
	if (!alpha && test_next(6) == 0 && !sum)
		out |= 1u << (12 + test_next(2));       /* one of the products a dot product */
	if (test_next(8) == 0)
		out |= TEST_SELECT_PRODUCT;             /* R0's alpha selects one of the two products in place of their sum */
	return out;
}

/* Builds a color program with one to four stages and a final calculation.
   Ways 0 and 1 multiply texels and colors in R0 as the game's lights do.
   The second stage sometimes adds a texel to the first product instead.
   Ways 2 and 3 choose random inputs and outputs for each stage.
   Ways 0 through 2 use a simple final calculation based on R0.
   Way 3 chooses the final inputs at random. */
static void test_random_program(void)
{
	D3DPIXELSHADERDEF *p = &test_pixel.definition;
	unsigned i, count = 1 + test_next(4), way = test_next(4), k;
	memset(p, 0, sizeof(*p));
	p->PSCombinerCount = 0x11000 | count;           /* each stage has constants of its own */
	for (i = 0; i < count; i++)
	{
		p->PSRGBInputs[i] = test_inputs(0);
		p->PSAlphaInputs[i] = test_inputs(1);
		p->PSRGBOutputs[i] = test_outputs(0);
		p->PSAlphaOutputs[i] = test_outputs(1);
		p->PSConstant0[i] = test_next(4) ? test_word() : 0;
		p->PSConstant1[i] = test_next(4) ? test_word() : 0;
		if (way < 2)
		{
			/* a light's: one product after another in R0 */
			p->PSRGBInputs[i] = (i ? 0x0cu : 8 + test_next(4)) << 24 | (test_next(4) ? 8 + test_next(4) : 4) << 16;
			p->PSAlphaInputs[i] = (i ? 0x1cu : 0x18 + test_next(4)) << 24 | (test_next(4) ? 0x18 + test_next(4) : 0x14) << 16;
			p->PSRGBOutputs[i] = p->PSAlphaOutputs[i] = 0xc0;
		}
	}
	if (way < 2 && count > 1 && test_next(3) == 0)
	{
		/* two lights' sum: the second stage adds a texel to the product */
		p->PSRGBInputs[1] = 0x0c200020u | (8 + test_next(4)) << 8;
		p->PSRGBOutputs[1] = 0xc00;
	}
	p->PSFinalCombinerInputsABCD = p->PSFinalCombinerInputsEFG = 0;
	for (k = 0; k < 4; k++)
		p->PSFinalCombinerInputsABCD = p->PSFinalCombinerInputsABCD << 8 | (test_next(4) ? 0 : 0x20) |
			(test_next(4) ? 0 : 0x10) | (test_next(4) ? test_register() : 14 + test_next(2));
	p->PSFinalCombinerInputsEFG = test_register() << 24 | test_register() << 16 |
		(0x10u | (test_next(6) ? 0 : 0x20) | test_register()) << 8 | (test_next(4) ? 0x80u : test_next(8) << 5);
	if (way < 3)
	{
		/* R0 itself, or R0 by its alpha with R1 added or not; the alpha is
		   R0's or the first texel's */
		p->PSFinalCombinerInputsABCD = test_next(3) ? 0x0c : 0x0c1c0000 | test_next(2) * 0x0d;
		p->PSFinalCombinerInputsEFG = test_next(3) ? 0x1c80 : 0x1880;
	}
}

/* a random program over dark textures and colours, with any blend and
   channels */
static void test_random_draw(void)
{
	unsigned stages = 1 + test_next(4), stage;
	int weighed = (int)test_next(2);
	test_begin_draw();
	test_random_program();
	if (test_next(12) == 0)
		test_random_alpha_test();
	test_random_depth_and_stencil();
	if (test_next(16))
	{
		enum
		{
			TEST_BLEND_ZERO = 0, TEST_BLEND_SRCCOLOR = 0x300, TEST_BLEND_INVSRCCOLOR,
			TEST_BLEND_DESTALPHA = 0x304, TEST_BLEND_INVDESTALPHA, TEST_BLEND_DESTCOLOR, TEST_BLEND_INVDESTCOLOR,
			TEST_BLEND_MIN = 0x8007, TEST_BLEND_UNUSED = 0x8009
		};
		static DWORD const from[] = { D3DBLEND_ONE, D3DBLEND_ONE, D3DBLEND_SRCALPHA, D3DBLEND_SRCALPHA, D3DBLEND_SRCALPHA,
			TEST_BLEND_INVDESTCOLOR, TEST_BLEND_ZERO, TEST_BLEND_DESTCOLOR, D3DBLEND_CONSTANTCOLOR, TEST_BLEND_DESTALPHA };
		static DWORD const to[] = { D3DBLEND_ONE, D3DBLEND_ONE, D3DBLEND_ONE, D3DBLEND_INVSRCALPHA, D3DBLEND_INVSRCALPHA,
			TEST_BLEND_INVSRCCOLOR, TEST_BLEND_ZERO, TEST_BLEND_SRCCOLOR, D3DBLEND_SRCALPHA, TEST_BLEND_INVDESTALPHA };
		test_pixel.blend = 1;
		test_pixel.source_factor = from[test_next(10)];
		test_pixel.destination_factor = to[test_next(10)];
		/* The five codes from minimum through reverse subtraction have one unused slot. */
		test_pixel.operation = test_next(6) ? D3DBLENDOP_ADD : TEST_BLEND_MIN + test_next(5);
		if (test_pixel.operation == TEST_BLEND_UNUSED)
			test_pixel.operation = D3DBLENDOP_ADD;
		test_pixel.blend_color = test_word();
	}
	test_mask = test_next(2) ? 0xffffffu : test_next(4) ? 0xffffffffu : test_next(2) ? 0xff000000u : 0xff00ff00u;
	test_pixel.fog = test_next(4) == 0;
	D3D__RenderState[D3DRS_FOGCOLOR] = test_word();
	for (stage = 0; stage < stages; stage++)
	{
		struct port_sampler *s = test_random_sampler(stage);
		/* (the reads a pixel takes at most: port_sampler_spread) */
		s->spread = test_next(2) ? 1 + test_next(4) : 0;
		if (s->spread > 1)
			s->mag_filter = s->min_filter = D3DTEXF_LINEAR;
		test_pixel.texture_modes[stage] = test_next(12) ? TEST_MODE_FLAT : TEST_MODE_COORDINATES;
	}
	test_random_triangles(stages, weighed, 1);
}

#endif
