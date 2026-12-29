/* port/speed/host/unchanged_pixels_test.c: draws that leave a pixel's colour
   as it was where a texel or a corner's colour is 0, a host C test of
   port/speed/test.py's. It takes graphics_plan_unchanged.c in whole, to turn its
   setting. Start at main, which has test_both make each draw twice and compares
   the two.

   Random draws, each made twice on the same memory: every span worked out,
   then as the settings ask. If the colors match but the counts differ, the test repeats both
   draws, up to eight pairs in all (test_both says why). If the final colors match,
   the test also checks depth.
   A draw is a few triangles weighed through 1/w or
   not, of one to four stages that read textures of every kind, half of each
   often black or with an alpha of 0, some of one colour, with borders, several
   levels, up to four reads a pixel and a coordinate that is NaN now and
   then; its colour program is random (inputs, mappings, dot products, the
   multiplexer, the outputs' steps, the last sum), and so are its blend, its
   channels, its depth test and its stencil. A third of the draws are passes: a
   rectangle whose textures step evenly, so whole runs of spans can be left out
   (port_wide8_even_unchanged). A color or the fog at their corners is
   infinite or NaN in half of them. A sixth of the draws are lights: two textures
   of one to three levels, mostly 0, whose sum is added, one time in four
   multiplied with the texel of a cube map. Color, depth and every count must be
   the same. The test compares the count of second levels weighed only when
   raster counts are on and the wide check is off.

   Prints the number of draws, draws that qualify for the shortcut, passes
   read by rows that qualify, pixels shaded, an estimate of pixels left
   unchanged and wrong draws.
   A zero in a texel, a pair of texels or a corner color can qualify
   a draw. For those draws the estimate subtracts the number of target
   words that change from the number of blends. Several blends can
   reach the same word.

   Argument 2 selects another sequence of draws. Argument 3 introduces
   a fault in the shortcut. Fault 1 ignores alpha in the channel mask.
   Fault 2 sets the destination blend factor to one. For a qualifying
   plan, fault 3 replaces the first used stage's test with a zero alpha
   test if it holds alpha, or removes that test otherwise. Fault 4 accepts
   either of two texels that must both be zero. Fault 5 removes green
   and blue from the tests of both corner colors. */

/* "Dark" in these names is the shortcut under test: a zero in a texel, in a
   pair of texels or in a corner's color leaves a pixel's color as it was, so
   the drawing can skip work there. The drawing calls the two functions below
   in place of its own. They call the drawing's own, note the draws that
   qualify and put in the faults. */
#define port_pixel_plan_dark port_pixel_plan_dark_own
#define port_pixel_plan_dark_by port_pixel_plan_dark_by_own
#include "test_random_draws.h"
#include "../../graphics/graphics_plan_unchanged.c"
#include "../../graphics/graphics_raster_internal.h"
#include "../../graphics/graphics_combiners.h"   /* graphics_stages.h defines PORT_PIXEL_WIDE_CHECK. */
#undef port_pixel_plan_dark
#undef port_pixel_plan_dark_by

static unsigned test_fault;
static unsigned long test_darks;     /* Draws whose plan can skip work for a zero texel, two zero texels or a zero corner color. */
static int test_pass;                /* A triangle read by rows had a texel or a corner that can qualify. */

void port_pixel_plan_dark(struct port_pixel_plan *plan, struct port_pixel_state const *state, DWORD mask)
{
	struct port_pixel_state sum = *state;
	unsigned stage;
	sum.destination_factor = D3DBLEND_ONE;
	port_pixel_plan_dark_own(plan, test_fault == 2 ? &sum : state, test_fault == 1 ? mask & 0xffffffu : mask);
	if (!plan || !port_pixel_dark_value)
		return;
	test_darks += plan->dark != 0;
	if (test_fault == 3 && plan->dark)
		plan->dark_parts[plan->used[0]] = plan->textures[plan->used[0]].held & 8;
	if (test_fault == 4 && plan->dark)
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if (plan->dark_twos[stage])
				plan->dark_parts[stage] = plan->textures[stage].held & 7;
}

/* Return a mask of the corner color channels and texel tests that can
   show that a pass leaves pixels unchanged. Zero means none can.
   Record whether the original mask qualifies the triangle. Fault 5
   removes green and blue from both corner colors in the returned mask. */
unsigned port_pixel_plan_dark_by(struct port_pixel_plan const *plan)
{
	unsigned const greens_and_blues = 6u | 6u << PORT_DARK_SECOND, by = port_pixel_plan_dark_by_own(plan);
	if (by)
		__atomic_store_n(&test_pass, 1, __ATOMIC_RELAXED);
	return test_fault == 5 ? by & ~greens_and_blues : by;
}

/* Give stage 0 a texture in rows whose texels are 0 outside a box, which is often one texel thick.
   The zeros take in every part, the alpha, the red or the blue alone, or all but the alpha.
   In a third of the textures the words have no alpha, and their fourth byte says nothing. */
static void test_box_texture(void)
{
	static DWORD const zeros[] = { 0xffffffffu, 0xffffffffu, 0xff000000u, 0xff0000u, 0xffu, 0xffffffu };
	static DWORD __attribute__((aligned(64))) words[80 * 200];
	struct port_sampler *s = &test_pixel.samplers[0];
	DWORD const zero = zeros[test_next(6)];
	unsigned x, y, left, top, right, bottom;
	*s = test_textures[0];
	s->kind = test_next(3) ? PORT_TEXEL_ARGB8888 : PORT_TEXEL_XRGB8888;
	s->bits = (BYTE *)words;
	s->width = 40 + test_next(160);
	s->height = 20 + test_next(60);
	test_levels_in_memory(s, 4);
	left = test_next(s->width);
	top = test_next(s->height);
	right = left + 1 + (test_next(3) ? test_next(s->width - left) : 0);
	bottom = top + 1 + (test_next(3) ? test_next(s->height - top) : 0);
	for (y = 0; y < s->height; y++)
		for (x = 0; x < s->width; x++)
			*(DWORD *)(s->bits + (size_t)y * s->pitch + 4 * x) = test_word() | 0x01010101u;
	for (y = 0; y < s->height; y++)
		for (x = 0; x < s->width; x++)
			if (x < left || x >= right || y < top || y >= bottom)
				*(DWORD *)(s->bits + (size_t)y * s->pitch + 4 * x) &= ~zero;
}

/* Set up a program and a blend that can leave a pixel unchanged where a color or alpha is 0.
   The program multiplies stage 0's color by the corner's or takes the corner's color alone.
   It multiplies the texel's alpha or blue by the corner's alpha, 1 or the fog factor.
   Half of the time the other stages are off, whose textures might keep the draw
   from going as a pass. test_random_draws.h explains the program's numbers. */
static void test_product_program(void)
{
	static DWORD const from[] = { D3DBLEND_ONE, D3DBLEND_SRCALPHA, D3DBLEND_SRCALPHA, PORT_BLEND_INV_DEST_COLOR };
	static DWORD const to[] = { D3DBLEND_ONE, D3DBLEND_ONE, D3DBLEND_INVSRCALPHA, D3DBLEND_ONE };
	static DWORD const second[] = { 0x14, 0x20, 0x13 };     /* the corner's alpha, 1, the fog's factor */
	D3DPIXELSHADERDEF *p = &test_pixel.definition;
	unsigned const blend = test_next(4), blue = test_next(3) == 0, alone = test_next(2);
	unsigned stage;
	for (stage = 1; stage < PORT_TEXTURE_STAGES && alone; stage++)
	{
		test_pixel.texture_modes[stage] = 0;
		test_pixel.samplers[stage].on = 0;
	}
	memset(p, 0, sizeof(*p));
	p->PSCombinerCount = TEST_SEPARATE_CONSTANTS | 1;
	/* (the texel's color times the corner's, or the corner's alone where the blue is the alpha) */
	p->PSRGBInputs[0] = blue ? 0x04200000 : 0x08040000;
	p->PSAlphaInputs[0] = (blue ? 0x08000000 : 0x18000000) | second[test_next(3)] << 16;
	p->PSRGBOutputs[0] = p->PSAlphaOutputs[0] = 0xc0;
	p->PSFinalCombinerInputsABCD = 0x0c;
	p->PSFinalCombinerInputsEFG = 0x1c80;
	test_pixel.fog = 1;
	test_pixel.blend = 1;
	test_pixel.source_factor = from[blend];
	test_pixel.destination_factor = to[blend];
	test_pixel.operation = D3DBLENDOP_ADD;
}

/* Set up each stage to read one level, with no border and one read a pixel.
   The textures include words, grays, palettes, blocks and pairs. Signed pairs
   prevent a pass from reading by rows. One stage in 16 stays as it is. */
static void test_pass_textures(void)
{
	unsigned stage;
	for (stage = 0; stage < PORT_TEXTURE_STAGES && test_pixel.texture_modes[stage]; stage++)
	{
		struct port_sampler *s = &test_pixel.samplers[stage];
		if (test_next(16) == 0)
			continue;
		while (s->kind == PORT_TEXEL_ARGB4444 || s->kind == PORT_TEXEL_ARGB1555 || s->kind == PORT_TEXEL_AY8 ||
			s->kind == PORT_TEXEL_A8 || s->kind == PORT_TEXEL_A8Y8)
			*s = test_textures[test_next(TEST_TEXTURES)];
		if (stage == 0 && test_next(2))
			test_box_texture();
		/* (a texture in rows has any size, and comes round only on a power of two) */
		s->address_u = s->linear || test_next(2) ? D3DTADDRESS_CLAMP : D3DTADDRESS_WRAP;
		s->address_v = s->linear || test_next(2) ? D3DTADDRESS_CLAMP : D3DTADDRESS_WRAP;
		s->mip_reads = 0;
		s->mip_filter = D3DTEXF_NONE;
		s->spread = 0;
		s->mag_filter = s->min_filter = D3DTEXF_POINT + test_next(2);
		test_pixel.texture_modes[stage] = PORT_MODE_FLAT;
	}
}

/* Make one color or fog factor of the first triangle infinite or NaN. */
static void test_odd_corner(void)
{
	static float const odd[] = { __builtin_nanf(""), __builtin_inff(), -__builtin_inff() };
	struct port_triangle *t = &test_triangles[0];
	float *at;
	switch (test_next(4))
	{
	case 0: at = &t->color[1][test_next(4)]; break;
	case 1: at = &t->specular[2][test_next(4)]; break;
	default: at = &t->fog[test_next(3)]; break;
	}
	*at = odd[test_next(3)];
}

/* Turn the draw just made into a pass: two triangles that make a rectangle. Each stage's texture steps
   evenly across and down it, one texel a pixel. In half of the draws a step can be another power of two
   or any number. Half of the passes have a corner whose number is infinite or NaN. */
static void test_as_pass(void)
{
	static float const steps[] = { 1.0f, 0.125f, 0.25f, 0.25f, 0.5f, 2.0f, 0.7f, 1.3f };
	float left = 8.0f * (float)test_next(4), top = (float)test_next(9), right = TEST_WIDTH - (float)test_next(30),
		bottom = TEST_HEIGHT - (float)test_next(9), w = 100.0f + 1000.0f * test_part();
	/* DARK chooses which corner colors are 0: 1 every part of the first color, 2 its alpha, 3 its red,
	   4 all of it at one corner alone, 5 the second color. The other numbers leave them as they are. */
	unsigned const dark = test_next(8), scaled = test_next(2);
	unsigned k, i, stage, part;
	test_count = 2;
	/* (most of them write nothing but color) */
	if (test_next(4))
	{
		test_pixel.writes_depth = 0;
		test_pixel.stencil_pass = D3DSTENCILOP_KEEP;
		test_pixel.alpha_test = 0;
	}
	if (test_next(4))
		test_product_program();
	test_pass_textures();
	for (k = 0; k < test_count; k++)
		for (i = 0; i < 3; i++)
		{
			struct port_triangle *t = &test_triangles[k];
			t->x[i] = (k ? i == 1 : i != 0) ? right : left;
			t->y[i] = (k ? i != 0 : i == 2) ? bottom : top;
			t->w[i] = w;
			for (part = 0; part < 4; part++)
			{
				t->color[i][part] = dark == 1 || (dark == 2 && part == 3) || (dark == 3 && part == 0) ||
					(dark == 4 && i == 0) ? 0.0f : test_part();
				t->specular[i][part] = dark == 5 ? 0.0f : test_part();
			}
		}
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		for (part = 0; part < 2; part++)
		{
			struct port_sampler const *s = &test_pixel.samplers[stage];
			float const step = scaled ? steps[test_next(8)] : 1.0f, from = (float)test_next(4 * 256) / 256.0f,
				size = s->linear ? 1.0f : (float)(part ? s->height : s->width);
			for (k = 0; k < test_count; k++)
				for (i = 0; i < 3; i++)
				{
					struct port_triangle *t = &test_triangles[k];
					t->texture[i][stage][part] = (from + step * (part ? t->y[i] - top : t->x[i] - left)) / size;
				}
		}
	if (test_next(2))
		test_odd_corner();
}

/* STAGE's texture for a light: swizzled words of one to three levels. Each level by itself is 0 in every texel, in none, or
   in all but a stretch of words, which is a box of texels or several. The texels with light may have a blue alone. So a
   pixel may find light in one level where the next has none. */
static void test_light_texture(unsigned stage)
{
	static DWORD __attribute__((aligned(64))) words[2][3 * 64 * 64];
	struct port_sampler *s = &test_pixel.samplers[stage];
	DWORD const lit = test_next(3) ? 0xffffffffu : 0xffu;
	unsigned level, k;
	*s = test_textures[0];
	s->bits = (BYTE *)words[stage];
	s->linear = 0;
	s->swizzled = 1;
	s->width = s->height = 16u << test_next(3);
	s->mip_levels = 1 + test_next(3);
	test_levels_in_memory(s, 4);
	s->address_u = s->address_v = test_next(2) ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP;
	s->mag_filter = s->min_filter = D3DTEXF_POINT + test_next(2);
	s->mip_reads = s->mip_levels > 1;
	s->mip_filter = s->mip_reads ? D3DTEXF_POINT + test_next(2) : D3DTEXF_NONE;
	for (level = 0; level < s->mip_levels; level++)
	{
		DWORD *texels = (DWORD *)(void *)(s->bits + s->mips[level].offset);
		unsigned const count = s->mips[level].width * s->mips[level].height;
		unsigned from = 0, past = count;    /* the texels with light: all of them, */
		enum { TEST_ALL_LIT, TEST_ALL_DARK };
		unsigned const light = test_next(4);
		if (light != TEST_ALL_LIT)
			from = test_next(count);
		if (light == TEST_ALL_DARK)
			past = 0;                       /* none, */
		else if (light != TEST_ALL_LIT)
			past = from + 1 + test_next(count / 4); /* or a quarter in a row at most */
		for (k = 0; k < count; k++)
			texels[k] = k >= from && k < past ? (test_word() | 0x01010101u) & lit : 0;
	}
	test_pixel.texture_modes[stage] = PORT_MODE_FLAT;
}

/* a cube map of three levels for STAGE, any words. What its reads count depends on every pixel's level, so it is read even
   where the other stages leave a pixel as it is */
static void test_light_cube(unsigned stage)
{
	enum { TEST_FACE_WORDS = 16 * 16 + 8 * 8 + 4 * 4 };
	static DWORD __attribute__((aligned(64))) faces[6 * TEST_FACE_WORDS];
	struct port_sampler *s = &test_pixel.samplers[stage];
	unsigned k;
	*s = test_textures[0];
	s->bits = (BYTE *)faces;
	s->linear = 0;
	s->swizzled = s->cube = 1;
	s->face_bytes = sizeof(faces) / 6;
	s->width = s->height = 16;
	s->mip_levels = 3;
	test_levels_in_memory(s, 4);
	s->address_u = s->address_v = D3DTADDRESS_CLAMP;
	s->mag_filter = s->min_filter = s->mip_filter = D3DTEXF_LINEAR;
	s->mip_reads = 1;
	for (k = 0; k < 6 * TEST_FACE_WORDS; k++)
		faces[k] = test_word();
	test_pixel.texture_modes[stage] = PORT_MODE_CUBE;
}

/* Makes the draw just made a light's: the sum of two textures added to the picture. Where both are 0 the light adds
   nothing to red, green and blue. One draw in four has the sum times a cube map's texel. The triangles are large, so that
   spans without light lie side by side, and most lean away, so that the lanes of a span may read several levels.
   test_weighing_program in test_twice.h explains the words of a color program. */
static void test_as_light(void)
{
	D3DPIXELSHADERDEF *p = &test_pixel.definition;
	unsigned const cube = test_next(4) == 0;
	unsigned stage, k, i, part;
	for (stage = 2; stage < PORT_TEXTURE_STAGES; stage++)
	{
		test_pixel.texture_modes[stage] = 0;
		test_pixel.samplers[stage].on = 0;
	}
	for (stage = 0; stage < 2; stage++)
		test_light_texture(stage);
	if (cube)
		test_light_cube(2);
	memset(p, 0, sizeof(*p));
	p->PSCombinerCount = TEST_SEPARATE_CONSTANTS | (1 + cube);
	p->PSRGBInputs[0] = 0x08200920;     /* a texel by 1 and the other by 1, */
	p->PSRGBOutputs[0] = 0xc00;         /* their sum in R0 */
	p->PSRGBInputs[1] = 0x0c0a0000;     /* and R0 by the third stage's */
	p->PSRGBOutputs[1] = 0xc0;
	test_pixel.fog = 0;
	test_add_light(&test_pixel);
	for (k = 0; k < test_count; k++)
		for (i = 0; i < 3; i++)
		{
			struct port_triangle *t = &test_triangles[k];
			t->x[i] = TEST_WIDTH * (1.4f * test_part() - 0.2f);
			t->y[i] = TEST_HEIGHT * (1.4f * test_part() - 0.2f);
			t->w[i] = 100.0f + 2000.0f * test_part();
			for (stage = 0; stage < 3; stage++)
			{
				for (part = 0; part < 3; part++)
					t->texture[i][stage][part] = 4.0f * test_part();
				t->texture[i][stage][3] = 1.0f;
			}
		}
}

/* Draw every span in full, then repeat the draw with DARK set and FAULT
   applied. Return the counts from the first draw of the last pair.
   After a few reads the renderer can recognize a solid texture and stop
   counting its levels. If the colors match but the counts differ, repeat
   both draws, up to eight pairs in all. The caller checks depth. */
static struct port_pixel_counts test_both(int dark, unsigned fault)
{
	unsigned long const darks = test_darks;
	struct port_pixel_counts first;
	unsigned k;
	for (k = 0; k < 8; k++)
	{
		port_pixel_dark_value = 0;
		test_fault = 0;
		test_make();
		test_keep_first();
		first = test_counts;
		port_pixel_dark_value = dark;
		test_fault = fault;
		test_darks = darks;
		test_make();
		/* (stretches of a row that are left out make this count only where a setting asks for it: dark_rows_test.c) */
		if (!port_raster_counts() || port_pixel_wide_mode() == PORT_PIXEL_WIDE_CHECK)
			test_counts.mip_weighed = first.mip_weighed;
		if (test_colour_differs() || memcmp(&first, &test_counts, sizeof(first)) == 0)
			break;
	}
	return first;
}

int main(int argc, char **argv)
{
	unsigned draws = test_count_of(argc, argv, 2000), fault = argc > 3 ? (unsigned)atoi(argv[3]) : 0, d, k;
	unsigned long wrong = 0, passes = 0;
	unsigned long long shaded = 0, kept = 0;
	int dark;
	port_pixel_plan_mode();
	port_pixel_dark_mode();
	dark = port_pixel_dark_value;
	test_other_row(argc, argv);
	test_textures_made(1);
	for (d = 0; d < draws; d++)
	{
		struct port_pixel_counts first;
		unsigned long const darks = test_darks;
		test_count = TEST_TRIANGLES;
		test_random_draw();
		switch (test_next(6))
		{
		case 0:
		case 1:
			test_as_pass();
			break;
		case 2:
			test_as_light();
			break;
		}
		test_memory_before(d, 1);
		test_pass = 0;
		first = test_both(dark, fault);
		passes += (unsigned long)test_pass;
		shaded += test_counts.shaded;
		if (test_darks != darks)
		{
			kept += test_counts.blended;
			for (k = 0; k < TEST_WORDS; k++)
				kept -= test_target[k] != test_before[k];
		}
		if ((test_colour_differs() || test_depth_differs() || memcmp(&first, &test_counts, sizeof(first))) && wrong++ < 5)
			fprintf(stderr, "unchanged_pixels: draw %u differs: colour %d, depth %d, %lu and %lu weighed, blend %lx %lx %lx, "
				"channels %lx\n", d, test_colour_differs(), test_depth_differs(), first.mip_weighed, test_counts.mip_weighed,
				(unsigned long)test_pixel.source_factor, (unsigned long)test_pixel.destination_factor,
				(unsigned long)test_pixel.operation, (unsigned long)test_mask);
	}
	printf("unchanged_pixels: %u draws, %lu with a qualifying texel or corner, %lu qualifying passes read by rows, "
		"%llu pixels shaded, %llu pixels estimated unchanged, %lu wrong\n",
		draws, test_darks, passes, shaded, kept, wrong);
	return wrong != 0;
}
