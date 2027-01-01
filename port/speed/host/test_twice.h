/* port/speed/host/test_twice.h: helps a host test compare two ways of making
   the same draw. It includes graphics_plan.c and graphics_wide.c in full
   so the caller can change their settings.

   Set up the draw and fill test_before and test_depth_before. Select the
   plain way, call test_make and save the result with test_keep_first.
   Select the way under test and call test_make again. Each call restores
   the initial color and depth buffers and clears the counts. Use
   test_color_differs and test_depth_differs to compare the results. */

#ifndef PORT_SPEED_TEST_TWICE_H
#define PORT_SPEED_TEST_TWICE_H

#include "../../graphics/graphics_plan.c"
#include "../../graphics/graphics_wide.c"
#include "test_random.h"
#include "test_target.h"

#define TEST_WIDTH 160
#define TEST_HEIGHT 48
#define TEST_WORDS (TEST_WIDTH * TEST_HEIGHT)
#define TEST_TRIANGLES 6

/* the memory: as it is, as it was before the draw, and as the first way left it */
static DWORD test_target[TEST_WORDS], test_before[TEST_WORDS], test_first[TEST_WORDS];
static DWORD test_depth[TEST_WORDS], test_depth_before[TEST_WORDS], test_depth_first[TEST_WORDS];
/* the draw */
static struct port_triangle test_triangles[TEST_TRIANGLES];
static unsigned test_count = TEST_TRIANGLES;
static struct port_pixel_state test_pixel;
static struct port_pixel_counts test_counts;
static DWORD test_mask = 0xffffffffu;

static void test_begin_draw(void)
{
	memset(&test_pixel, 0, sizeof(test_pixel));
	memset(test_triangles, 0, sizeof(test_triangles));
	test_pixel.on = test_pixel.program = 1;
	test_pixel.counts = &test_counts;
	test_depth_in(&test_pixel, test_depth, TEST_WIDTH, TEST_HEIGHT);
}

/* the bands' registers hold NaN when a draw begins: a part that its
   way reads and nothing filled can show in the picture */
static void test_registers(void)
{
	unsigned band, k;
	for (band = 0; band < PORT_PLAN_BANDS; band++)
	{
		float *eight = (float *)(void *)port_wide_registers[band].s, *four = (float *)(void *)port_plan_bands[band].s;
		for (k = 0; k < sizeof(port_wide_registers[band].s) / sizeof(float); k++)
			eight[k] = __builtin_nanf("");
		for (k = 0; k < sizeof(port_plan_bands[band].s) / sizeof(float); k++)
			four[k] = __builtin_nanf("");
	}
}

/* the draw on the memory as it was before, its counts from 0 */
static void test_make(void)
{
	struct port_target target = test_target_of(test_target, TEST_WIDTH, TEST_HEIGHT);
	memset(&test_counts, 0, sizeof(test_counts));
	memcpy(test_target, test_before, sizeof(test_target));
	memcpy(test_depth, test_depth_before, sizeof(test_depth));
	test_registers();
	port_raster(&target, test_triangles, test_count, 0, 0, TEST_WIDTH, TEST_HEIGHT, test_mask, &test_pixel);
	port_raster_finish();
}

static void test_keep_first(void)
{
	memcpy(test_first, test_target, sizeof(test_first));
	memcpy(test_depth_first, test_depth, sizeof(test_depth_first));
}

static int test_color_differs(void)
{
	return memcmp(test_first, test_target, sizeof(test_first)) != 0;
}

static int test_depth_differs(void)
{
	return memcmp(test_depth_first, test_depth, sizeof(test_depth_first)) != 0;
}

/* Set the magnification filter, usually match it for minification, then choose level filtering and bias. */
static inline __attribute__((always_inline)) void test_set_filters(struct port_sampler *s, DWORD magnification)
{
	s->mag_filter = magnification;
	s->min_filter = test_next(4) ? magnification : magnification == D3DTEXF_POINT ? D3DTEXF_LINEAR : D3DTEXF_POINT;
	s->mip_reads = s->mip_levels > 1 && test_next(4);
	s->mip_filter = s->mip_reads ? D3DTEXF_POINT + test_next(2) : D3DTEXF_NONE;
	s->lod_bias = test_next(3) ? 0.0f : 3.0f * test_part() - 0.5f;
}

/* Build one of four color programs. WAY is its number, 0 to 3. Program 0
   combines the four texels, the first color and constants for both color
   and alpha. Program 1 uses no texel alpha. Program 2 returns the first
   texel's color with alpha 1. Program 3 uses the second color and the
   texels' alphas.

   Each stage's RGB and alpha input words hold A, B, C and D from the
   high byte to the low byte. The final step's second word holds E, F,
   G and flags in that order. G gives the final alpha.
   Register 0 supplies zero, 1 and 2 are constants, 4 and 5 are the two colors,
   8 through 11 are texels, and 12 and 13 are R0 and R1. Bit 0x10
   selects alpha. Input 0x20 supplies 1, as does 0x30 for alpha.
   The output word names the destinations of C times D in bits 0 to 3,
   A times B in bits 4 to 7 and their sum in bits 8 to 11.
   The low byte of PSCombinerCount gives the number of stages.
   Bits 0x1000 and 0x10000 give each stage its own first and second
   constants, respectively. */
static void test_weighing_program(unsigned way)
{
	D3DPIXELSHADERDEF *p = &test_pixel.definition;
	unsigned i;
	memset(p, 0, sizeof(*p));
	p->PSCombinerCount = TEST_SEPARATE_CONSTANTS | 3;
	p->PSRGBInputs[0] = 0x08010902;
	p->PSAlphaInputs[0] = way == 1 ? 0x14111512 : 0x18111912;
	p->PSRGBInputs[1] = 0x0a010b04;
	p->PSAlphaInputs[1] = way == 1 ? 0x14111514 : 0x1a111b14;
	p->PSRGBInputs[2] = 0x0c200d20;
	p->PSAlphaInputs[2] = 0x1c301d30;
	p->PSRGBOutputs[0] = p->PSAlphaOutputs[0] = 0xc00;
	p->PSRGBOutputs[1] = p->PSAlphaOutputs[1] = 0xd00;
	p->PSRGBOutputs[2] = p->PSAlphaOutputs[2] = 0xc00;
	for (i = 0; i < 3; i++)
	{
		p->PSConstant0[i] = test_word();
		p->PSConstant1[i] = test_word();
	}
	p->PSFinalCombinerInputsABCD = way == 2 ? 0x8 : TEST_FINAL_COLOR_R0;
	p->PSFinalCombinerInputsEFG = way == 2 ? TEST_FINAL_ALPHA_1 : 0x1c00;
	if (way == 2)
		p->PSCombinerCount = TEST_SEPARATE_CONSTANTS | 1;
	if (way == 3)
	{
		p->PSRGBInputs[0] = 0x05011902;
		p->PSAlphaInputs[0] = 0x15111812;
	}
}

#endif
