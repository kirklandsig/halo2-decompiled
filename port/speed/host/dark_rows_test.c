/* port/speed/host/dark_rows_test.c: checks that skipping stretches of a row where the texels
   (texture elements) contribute nothing leaves the picture unchanged. Start at main.
   This host test of port/speed/test.py includes graphics_raster.c in full.
   graphics_pixel_lanes_dark.h finds the stretches by following the row across the texture.

   Each draw runs twice on separate copies of the same starting data. The first run works out every span.
   The second uses the requested setting for skipping stretches. Color, depth, stencil and pixel counts must match.
   The test compares the count of second texture levels blended in only when raster counts are on
   and the wide pixel check is off. Texels in stretches that the rasterizer skips
   do not contribute to that count. The number of pixels skipped can vary between runs
   because a thread can use the shortcut only when the texture level is in the cache.

   A draw is a few triangles, mostly much larger than the target, weighed through 1/w or not, over one or two textures that are
   0 but for dots. Each texel has up to one chance in sixty of a dot. Each level also gets a dot at a random texel. The
   program adds the texels or blends the first texel multiplied by the vertex color, including alpha.
   Before perspective, a step across is about 0.05 to 10 texels per pixel. A step down can be six times as long.
   The rows cross them at any angle, and the textures wrap or stop at the edge. For each texture stage, the triangle has
   a one-in-eight chance of a starting offset of up to 60 million texels. At large offsets a float has little precision
   left for the position within a texel. Some draws have a depth test, write
   the depth or mark the stencil, take several reads a pixel, or have corners that may not take part: a number that is NaN or
   infinite, a q other than 1, coordinates millions of texels away.

   Prints "dark_rows: <draws> draws, <pixels> pixels shaded, <left> of them in stretches left out, <wrong> wrong". */

#include <fenv.h>
#include <math.h>
#include <stdio.h>

/* the pixels in stretches that were left out, and two counts that one_color_test.c takes */
static unsigned long long test_dark_pixels, test_run_pixels, test_groups;
#define PORT_TEST_STILL(count, pixels) __atomic_add_fetch((count), (pixels), __ATOMIC_RELAXED)
#include "../../graphics/graphics_raster.c"
#include "../../graphics/graphics_plan_unchanged.c"
#include "test_random.h"
#include "test_target.h"

#define TEST_WIDTH 512
#define TEST_HEIGHT 24
#define TEST_WORDS (TEST_WIDTH * TEST_HEIGHT)
#define TEST_DOT_TEXTURES 12
#define TEST_SIDE 256
#define TEST_TRIANGLES 3
#define TEST_ARRAY_SIZE(a) ((unsigned)(sizeof(a) / sizeof((a)[0])))

/* the target and the depth buffer: before the draw, and after it either way */
static DWORD test_before[2][TEST_WORDS], test_after[2][2][TEST_WORDS];
static DWORD __attribute__((aligned(64))) test_texels[TEST_DOT_TEXTURES][2 * TEST_SIDE * TEST_SIDE];
static struct port_sampler test_dot_textures[TEST_DOT_TEXTURES];
static struct port_triangle test_triangles[TEST_TRIANGLES];
static struct port_pixel_state test_pixel;
static struct port_pixel_counts test_counts[2];

/* Fill texture WHICH: up to four levels of 0 with dots, all of them of one kind. */
static void test_fill_dot_texture(unsigned which)
{
	static unsigned const dot_spacing[] = { 60, 500, 500, 4000, 4000, TEST_SIDE * TEST_SIDE };
	static DWORD const dot_masks[] = { 0xffffffffu, 0xffu, 0xff000000u }; /* all channels, blue or alpha */
	struct port_sampler *s = &test_dot_textures[which];
	DWORD const lit = dot_masks[test_next(TEST_ARRAY_SIZE(dot_masks))];
	unsigned const between = dot_spacing[which % TEST_ARRAY_SIZE(dot_spacing)];
	unsigned level, k;
	memset(s, 0, sizeof(*s));
	s->on = 1;
	s->kind = PORT_TEXEL_ARGB8888;
	s->bits = (BYTE *)test_texels[which];
	s->format = D3DFMT_A8R8G8B8;
	s->swizzled = 1;
	s->width = TEST_SIDE >> test_next(6);
	s->height = TEST_SIDE >> test_next(6);
	s->depth = 1;
	s->bytes = 4;
	s->mip_levels = 1 + test_next(4);
	test_levels_in_memory(s, 4);
	for (level = 0; level < s->mip_levels; level++)
	{
		DWORD *texels = (DWORD *)(void *)(s->bits + s->mips[level].offset);
		unsigned const count = s->mips[level].width * s->mips[level].height;
		for (k = 0; k < count; k++)
			texels[k] = test_next(between) == 0 ? (test_word() | 0x01010101u) & lit : 0;
		texels[test_next(count)] = lit;
	}
}

/* Choose the textures of STAGES stages and how they are read. */
static void test_choose_textures(unsigned stages)
{
	unsigned stage;
	for (stage = 0; stage < stages; stage++)
	{
		struct port_sampler *s = &test_pixel.samplers[stage];
		*s = test_dot_textures[test_next(TEST_DOT_TEXTURES)];
		s->address_u = test_next(3) ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP;
		s->address_v = test_next(3) ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP;
		s->mag_filter = D3DTEXF_POINT + (test_next(4) != 0);
		s->min_filter = D3DTEXF_POINT + (test_next(4) != 0);
		s->mip_reads = s->mip_levels > 1 && test_next(3);
		s->mip_filter = s->mip_reads ? D3DTEXF_POINT + (test_next(3) != 0) : D3DTEXF_NONE;
		if (test_next(6) == 0)
		{
			/* (up to four reads a pixel: port_sampler_spread) */
			s->spread = 4;
			s->min_filter = s->mag_filter = D3DTEXF_LINEAR;
		}
		test_pixel.texture_modes[stage] = PORT_MODE_FLAT;
	}
}

/* A combiner reads A, B, C and D from the high byte of the input word to the low byte.
   T0 and T1 are the two texels, V0 is the first vertex color and inverting zero gives 1.
   The output word names the destination registers for C * D in bits 0 to 3,
   A * B in bits 4 to 7 and their sum in bits 8 to 11. Here R0 receives A * B or the sum. */
enum
{
	TEST_T0_ALONE = (PORT_REG_T0 << 24) | (PORT_INPUT_INVERT << 16),
	TEST_T0_PLUS_T1 = TEST_T0_ALONE | ((PORT_REG_T0 + 1) << 8) | PORT_INPUT_INVERT,
	TEST_T0_TIMES_V0_COLOR = (PORT_REG_T0 << 24) | (PORT_REG_V0 << 16),
	TEST_T0_TIMES_V0_ALPHA = TEST_T0_TIMES_V0_COLOR | (PORT_INPUT_ALPHA << 24) | (PORT_INPUT_ALPHA << 16),
	TEST_SUM_TO_R0 = PORT_REG_R0 << 8,
	TEST_AB_TO_R0 = PORT_REG_R0 << 4
};

/* Set up the draw's color program and blend. Either add one or two texels to the picture
   or multiply the first by the vertex color and blend by alpha. */
static void test_program(unsigned stages)
{
	D3DPIXELSHADERDEF *p = &test_pixel.definition;
	test_pixel.on = test_pixel.program = 1;
	p->PSCombinerCount = TEST_SEPARATE_CONSTANTS | 1;
	if (stages == 2 || test_next(2))
	{
		p->PSRGBInputs[0] = stages == 2 ? TEST_T0_PLUS_T1 : TEST_T0_ALONE;
		p->PSRGBOutputs[0] = TEST_SUM_TO_R0;
		test_add_light(&test_pixel);
		return;
	}
	p->PSRGBInputs[0] = TEST_T0_TIMES_V0_COLOR;
	p->PSAlphaInputs[0] = TEST_T0_TIMES_V0_ALPHA;
	p->PSRGBOutputs[0] = p->PSAlphaOutputs[0] = TEST_AB_TO_R0;
	p->PSFinalCombinerInputsABCD = TEST_FINAL_COLOR_R0;
	p->PSFinalCombinerInputsEFG = TEST_FINAL_ALPHA_R0;
	test_blend_by_alpha(&test_pixel);
}

static void test_depth_and_stencil(void)
{
	enum
	{
		ALL_COMPARISONS = D3DCMP_ALWAYS - TEST_CMP_NEVER + 1,
		COMPARISONS_EXCEPT_NEVER = D3DCMP_ALWAYS - TEST_CMP_LESS + 1
	};
	test_near_and_far(&test_pixel);
	test_pixel.depth = test_next(3) ? D3DZB_USEW : TEST_DEPTH_OFF;
	test_pixel.depth_function = TEST_CMP_LESS + test_next(COMPARISONS_EXCEPT_NEVER);
	test_pixel.writes_depth = test_next(4) == 0;
	if (test_next(2))
		return;
	test_pixel.stencil = 1;
	test_pixel.stencil_function = test_next(4) ? D3DCMP_ALWAYS : TEST_CMP_NEVER + test_next(ALL_COMPARISONS);
	test_pixel.stencil_reference = test_next(4);
	test_pixel.stencil_mask = 3;
	test_pixel.stencil_write_mask = 0xff;
	test_pixel.stencil_fail = test_pixel.stencil_depth_fail = D3DSTENCILOP_KEEP;
	test_pixel.stencil_pass = test_next(2) ? D3DSTENCILOP_REPLACE : D3DSTENCILOP_KEEP;
}

/* Make triangle T with each texture at an angle of its own. From the center of the target,
   a corner can be up to REACH / 2 target widths across and 10 * REACH target heights up or down. */
static void test_triangle(struct port_triangle *t, unsigned stages, float reach, int weighed)
{
	/* (how many times as far away a corner can be: up to where 1/w is nearly 0) */
	static float const uneven[] = { 0.5f, 0.5f, 20.0f, 1000.0f, 1e6f };
	float const far = 20.0f + 1000.0f * test_part(), more = uneven[test_next(TEST_ARRAY_SIZE(uneven))];
	unsigned i, stage, part;
	memset(t, 0, sizeof(*t));
	for (i = 0; i < 3; i++)
	{
		t->x[i] = TEST_WIDTH * (0.5f + reach * (test_part() - 0.5f));
		t->y[i] = TEST_HEIGHT * (0.5f + 20.0f * reach * (test_part() - 0.5f));
		t->w[i] = weighed && test_next(3) ? far * (1.0f + more * test_part()) : far;
		t->z[i] = far;
		for (part = 0; part < 4; part++)
			t->color[i][part] = test_part();
	}
	for (stage = 0; stage < stages; stage++)
	{
		struct port_sampler const *s = &test_pixel.samplers[stage];
		float const texels = exp2f(7.7f * test_part() - 4.4f), angle = test_next(3) ? 0.3f * test_part() : 6.3f * test_part();
		float const across = texels * cosf(angle), down = texels * sinf(angle), longer = test_next(3) ? 1.0f : 6.0f;
		float const from = test_next(8) ? 1000.0f * test_part() : 6e7f * test_part();
		for (i = 0; i < 3; i++)
		{
			t->texture[i][stage][0] = (from + across * t->x[i] - longer * down * t->y[i]) / (float)s->width;
			t->texture[i][stage][1] = (from + down * t->x[i] + longer * across * t->y[i]) / (float)s->height;
			t->texture[i][stage][3] = 1.0f;
		}
	}
}

/* Turn triangle T toward the horizon. Its right side is so far away that 1/w is nearly 0 there
   and would fall below 0 a little farther on. The triangle is flat enough for 32-bit edge calculations.
   Read only the first texture level because the coarser levels would hide the effect. */
static void test_horizon(struct port_triangle *t)
{
	struct port_sampler *s = &test_pixel.samplers[0];
	float const right = TEST_WIDTH * (0.2f + 0.7f * test_part());
	unsigned i, part;
	s->spread = s->mip_reads = 0;
	s->mip_filter = D3DTEXF_NONE;
	s->min_filter = s->mag_filter;
	for (i = 0; i < 3; i++)
	{
		t->x[i] = i ? right : -100.0f * test_part();
		t->y[i] = TEST_HEIGHT * (i == 0 ? test_part() : i == 1 ? -0.2f : 1.2f);
		t->w[i] = i ? 1e8f : 20.0f + 100.0f * test_part();
		for (part = 0; part < 2; part++)
			t->texture[i][0][part] = 2.0f * test_part();
	}
}

/* Give the triangle T a corner that a stretch cannot be proven over, or one that is only odd. */
static void test_odd_corner(struct port_triangle *t)
{
	/* Reserve the last two values for distant texture coordinates. */
	enum { ODD_COLOR_VALUES = 4 };
	static float const odd[] = { __builtin_nanf(""), __builtin_inff(), -__builtin_inff(), 1e13f, 3e6f, -3e6f };
	unsigned const i = test_next(3);
	switch (test_next(4))
	{
	case 0: t->color[i][test_next(4)] = odd[test_next(ODD_COLOR_VALUES)]; break;
	case 1: t->texture[i][0][3] = test_next(2) ? 0.5f : -1.0f; break;
	default: t->texture[i][0][test_next(2)] = odd[test_next(TEST_ARRAY_SIZE(odd))]; break;
	}
}

static void test_make_draw(void)
{
	unsigned const stages = 1 + test_next(2), weighed = test_next(3) != 0;
	float const reach = test_next(3) == 0 ? 1.5f : test_next(2) ? 6.0f : 60.0f;
	unsigned k;
	memset(&test_pixel, 0, sizeof(test_pixel));
	test_choose_textures(stages);
	test_program(stages);
	test_depth_and_stencil();
	for (k = 0; k < TEST_TRIANGLES; k++)
	{
		test_triangle(&test_triangles[k], stages, reach, (int)weighed);
		if (stages == 1 && test_next(6) == 0)
			test_horizon(&test_triangles[k]);
		if (test_next(12) == 0)
			test_odd_corner(&test_triangles[k]);
	}
}

/* Draw the current triangles into PASS's target and depth buffer with color
   write MASK and rounding mode ROUNDING. Restore FE_TONEAREST before waiting
   for the rasterizer to finish. Each pass starts from test_before with
   its own target, depth buffer and cleared counts. */
static void test_make(int pass, DWORD mask, int rounding)
{
	struct port_target target = test_target_of(test_after[pass][0], TEST_WIDTH, TEST_HEIGHT);
	struct port_pixel_state pixel = test_pixel;
	memcpy(test_after[pass], test_before, sizeof(test_before));
	memset(&test_counts[pass], 0, sizeof(test_counts[pass]));
	pixel.counts = &test_counts[pass];
	test_depth_in(&pixel, test_after[pass][1], TEST_WIDTH, TEST_HEIGHT);
	fesetround(rounding);
	port_raster(&target, test_triangles, TEST_TRIANGLES, 0, 0, TEST_WIDTH, TEST_HEIGHT, mask, &pixel);
	fesetround(FE_TONEAREST);
	port_raster_finish();
}

/* The picture, and depths in blocks so that whole stretches pass the test and others do not. */
static void test_memory(void)
{
	DWORD const far = 1500 + test_next(1000);
	unsigned k;
	for (k = 0; k < TEST_WORDS; k++)
	{
		test_before[0][k] = test_word();
		test_before[1][k] = ((k / 90 + k / TEST_WIDTH / 5) % 3 ? 0xffffffu : far) << 8 | test_next(4);
	}
}

int main(int argc, char **argv)
{
	static int const roundings[] = { FE_TONEAREST, FE_TONEAREST, FE_TONEAREST, FE_TOWARDZERO, FE_UPWARD, FE_DOWNWARD };
	unsigned const draws = test_count_of(argc, argv, 3000);
	unsigned long long shaded = 0;
	unsigned long wrong = 0;
	unsigned d, k;
	int const dark = port_pixel_dark_mode();
	test_other_row(argc, argv);
	for (k = 0; k < TEST_DOT_TEXTURES; k++)
		test_fill_dot_texture(k);
	for (d = 0; d < draws; d++)
	{
		DWORD const mask = test_next(2) ? 0xffffffffu : 0xffffffu;
		int const rounding = roundings[test_next(TEST_ARRAY_SIZE(roundings))];
		test_make_draw();
		test_memory();
		port_pixel_dark_value = 0;
		test_make(0, mask, rounding);
		port_pixel_dark_value = dark;
		test_make(1, mask, rounding);
		if (!dark && test_dark_pixels)
		{
			fprintf(stderr, "dark_rows: draw %u skipped %llu pixels with the shortcut off\n", d, test_dark_pixels);
			return 1;
		}
		shaded += test_counts[1].shaded;
		/* (the texels that were not read are not counted) */
		if (!port_raster_counts() || port_pixel_wide_mode() == PORT_PIXEL_WIDE_CHECK)
			test_counts[1].mip_weighed = test_counts[0].mip_weighed;
		if ((memcmp(test_after[0], test_after[1], sizeof(test_after[0])) || memcmp(&test_counts[0], &test_counts[1],
				sizeof(test_counts[0]))) && wrong++ < 5)
			fprintf(stderr, "dark_rows: draw %u differs: color %d, depth %d, %lu and %lu pixels shaded\n", d,
				memcmp(test_after[0][0], test_after[1][0], sizeof(test_after[0][0])) != 0,
				memcmp(test_after[0][1], test_after[1][1], sizeof(test_after[0][1])) != 0, test_counts[0].shaded,
				test_counts[1].shaded);
	}
	printf("dark_rows: %u draws, %llu pixels shaded, %llu of them in stretches left out, %lu wrong\n", draws, shaded,
		test_dark_pixels, wrong);
	return wrong != 0;
}
