/* port/graphics/host/half_test.c: a host test that test.py runs to check which of the lighter way's shaders
   may work in half precision (graphics_shader_light.c).

   A phone's chip may keep what a shader marks so (RelaxedPrecision) in 16-bit floats, or some of it and
   the rest in full. The drivers on a PC work out all of it in full, so no picture drawn there shows what
   comes of it. Two kinds of the game's programs go wrong:

   - its fog ramps take a pixel's depth apart into bytes and ask whether one of them is at least the byte
     where the fog starts. Equal bytes come to exactly one half, the least that counts;
   - its blurs take the mean of two texels, again and again. The mean of two neighboring bytes lies halfway
     between them and has to go down each time, or the picture grows brighter.

   Start at main. The first two checks compare full and half precision for every possible fog start byte
   and every pair of neighboring bytes. They show where half precision gives the wrong result.
   The next three checks read the generated shader instructions. Fog ramps and averages must have no
   half-precision marks. A plain shader on the lighter path must have marks.
   Finally, check_own_passes counts the passes that the game draws without a material (graphics_own.c)
   and checks which ones have no marks. */

#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../graphics.h"
#include "../graphics_shader.h"
#include "../graphics_shapes.h"

#define TEST_NAME "half"
#include "host_test.h"

/* SPIR-V's numbers: the instruction that marks an id, the mark for half precision, and how many words
   the header has before the first instruction */
enum { DECORATE = 71, RELAXED_PRECISION = 0, HEADER_WORDS = 5 };

/* Round zero or a value in the normal range of a 16-bit float to the
   nearest such float. The significand has 11 bits, including the leading 1.
   This test does not model overflow or the spacing of subnormal values. */
static float half_of(float value)
{
	int exponent;
	float step;
	if (value == 0.0f)
		return 0.0f;
	frexpf(value, &exponent);
	step = ldexpf(1.0f, exponent - 11);
	return nearbyintf(value / step) * step;
}

/* whether the ramps' second combiner takes a texel's byte for one at the start byte or past it: the texel less the
   start, one half added, as a byte with its top bit set */
static int at_the_start(float texel, float start)
{
	float const moved = texel + (start - 0.5f) * -1.0f;
	return nearbyintf((moved < 0.0f ? 0.0f : moved > 1.0f ? 1.0f : moved) * 255.0f) >= 128.0f;
}

static void check_equal_bytes(void)
{
	int full = 0, half = 0, k;
	for (k = 0; k < 256; k++)
	{
		float const byte = (float)k / 255.0f;
		full += !at_the_start(byte, byte);
		half += !at_the_start(half_of(byte), byte);
	}
	test_check("in full floats a depth's byte is never taken for one before an equal start byte", full == 0);
	test_check("with the texel alone in half precision it is, for some start bytes", half > 0);
	printf("half precision: %d of 256 start bytes go wrong with the texel alone in it\n", half);
}

/* the byte that the mean of a byte and the next one comes to: with the texels in half precision, the sum too, both or
   neither, and in full from there on, as the lighter way's shader ends */
static int mean_byte(int byte, int half_texels, int half_sum)
{
	float a = (float)byte / 255.0f, b = (float)(byte + 1) / 255.0f, mean;
	if (half_texels)
	{
		a = half_of(a);
		b = half_of(b);
	}
	mean = (half_sum ? half_of(a + b) : a + b) * 0.5f;
	return (int)nearbyintf((mean - PORT_RASTER_NUDGE) * 255.0f);
}

/* The mean of each byte and the next one goes down in full precision, and for some bytes up in half. */
static void check_means(void)
{
	int full = 0, texels = 0, all = 0, k;
	for (k = 0; k < 255; k++)
	{
		full += mean_byte(k, 0, 0) != k;
		texels += mean_byte(k, 1, 0) != k;
		all += mean_byte(k, 1, 1) != k;
	}
	test_check("in full floats the mean of two neighboring bytes always goes down", full == 0);
	test_check("in half precision it goes up for some, also with the texels alone in it", texels > 0 && all > 0);
	printf("half precision: %d of 255 means go up with the texels alone in it, %d with the sum too\n", texels, all);
}

/* how many ids a shader marks for half precision, or -1 without a shader */
static int marks_of(struct port_shader_key const *key)
{
	size_t count = 0, at;
	uint32_t *words = port_shader_fragment(key, &count);
	int marks = 0;
	if (!words)
		return -1;
	for (at = HEADER_WORDS; at < count && words[at] >> 16; at += words[at] >> 16)
		marks += (words[at] & 0xffff) == DECORATE && words[at + 2] == RELAXED_PRECISION;
	free(words);
	return marks;
}

/* A program of one flat texture on stage 0, with this many combiner stages. The checks below fill in the stages' words.

   An input word has one byte for each of A, B, C and D, from the top. The byte's low four bits are the register
   (PORT_REG_ in graphics_plan.h), 0x10 takes the register's alpha, and the top three bits are the mapping (the table
   at the head of graphics_plan_colour.c).
   In the final stage, E, F and G occupy the top three bytes of final_efg, so 0x1c00 reads R0's alpha for G.
   An output word has the registers that receive C * D, A * B and their sum, four bits each from the lowest.
   Bits 12 and 13 turn the respective RGB products into dot products. Bit 14 selects one product by R0's
   alpha in place of the sum. Bits 15 to 17 map the results: 6 there halves them. */
static struct port_shader_key key_of(int stages, int light)
{
	enum { CHOOSE_BY_ALPHA_HIGH_BIT = 0x100, PER_STAGE_C0 = 0x1000, PER_STAGE_C1 = 0x10000 };
	struct port_shader_key key;
	memset(&key, 0, sizeof(key));
	key.program = 1;
	key.modes[0] = 1;
	key.reads = 1;
	key.combiners = (DWORD)stages | CHOOSE_BY_ALPHA_HIGH_BIT | PER_STAGE_C0 | PER_STAGE_C1;
	key.light = light;
	return key;
}

/* The texel times the vertex color: such a program may work in half precision, but never on the exact way. */
static void check_plain_program(void)
{
	struct port_shader_key plain = key_of(1, 1);
	int marks;
	plain.stage_rgb_in[0] = 0x08040000;
	plain.stage_rgb_out[0] = 0xc0;
	plain.final_abcd = 0xc;
	plain.final_efg = 0x1c00;
	marks = marks_of(&plain);
	test_check("a plain program's colors may be in half precision", marks > 1);
	printf("half precision: %d marks in the plain program\n", marks);
	plain.light = 0;
	test_check("the exact way's shaders have no such mark", marks_of(&plain) == 0);
}

enum { CHOOSE_BY_R0_ALPHA = 0x4000 };

/* The parts of the first three stages of depth_ramp_set_pixel_shader that subtract the fractional
   start byte and make the choice. */
static void check_choosing_program(void)
{
	struct port_shader_key ramp = key_of(3, 1);
	ramp.stage_rgb_in[0] = 0x08010802;
	ramp.stage_rgb_out[0] = 0x3045;
	ramp.stage_rgb_in[1] = 0x04201140;
	ramp.stage_rgb_out[1] = 0xc00;
	ramp.stage_alpha_in[1] = 0x04209140;
	ramp.stage_alpha_out[1] = 0xc00;
	ramp.stage_rgb_in[2] = 0x2020;
	ramp.stage_rgb_out[2] = CHOOSE_BY_R0_ALPHA | 0xd00;
	ramp.final_abcd = 0xd;
	test_check("a program that chooses by such a sum has no such mark", marks_of(&ramp) == 0);
	ramp.alpha_function = D3DCMP_GREATEREQUAL;
	test_check("nor has its alpha test", marks_of(&ramp) == 0);
}

/* Programs with each combiner pattern the game uses for the mean of two texels, and one without such a pattern.
   Only texture stage 0 reads a texel. */
static void check_averaging_programs(void)
{
	struct port_shader_key halved = key_of(1, 1), weighed = key_of(1, 1), alpha = key_of(1, 1), blend = key_of(1, 1);
	halved.stage_rgb_in[0] = 0x08200920;       /* both times one, the sum halved */
	halved.stage_rgb_out[0] = 0x30c00;
	weighed.stage_rgb_in[0] = 0x0aa00ba0;      /* both times one half */
	weighed.stage_rgb_out[0] = 0xc00;
	alpha.stage_alpha_in[0] = 0x18201920;      /* of the alphas alone */
	alpha.stage_alpha_out[0] = 0x30c00;
	blend.stage_rgb_in[0] = 0x1c013c02;        /* two constants weighed by R0's alpha, half as bright: a material's */
	blend.stage_rgb_out[0] = 0x30c00;
	test_check("a program that halves the sum of two texels has no such mark", marks_of(&halved) == 0);
	test_check("nor has one that adds half of each, nor one that does so to the alphas alone",
		marks_of(&weighed) == 0 && marks_of(&alpha) == 0);
	test_check("a program that makes a blend half as bright keeps its marks", marks_of(&blend) > 1);
}

/* ---- the game's own passes ---- */

/* Count the passes examined and those with no half-precision marks.
   Of the latter, count the blurs and the passes that choose between results.
   missed counts passes of either kind that have marks or lack a shader. */
struct pass_counts { int all, full, blurs, choose, missed; };

/* whether the pass whose states are set blurs a picture: all four stages read one that lies in rows or that the game
   has drawn into */
static int pass_blurs(struct port_level_pass const *pass)
{
	int stage;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct D3DPixelContainer const *picture = (struct D3DPixelContainer const *)port_graphics.textures[stage];
		if (!picture || !(picture->Size || pass->surfaces >> stage & 1))
			return 0;
	}
	return 1;
}

/* Count a pass by its shader's half-precision marks. Skip the pass if
   port_pixel_begin_ahead returns 0. Return 1 in either case so that
   port_own_passes continues to the next pass. */
static int count_pass(struct port_level_pass const *pass, void *context)
{
	struct pass_counts *counts = context;
	struct port_pixel_state state;
	struct port_shader_key key;
	int const blurs = pass_blurs(pass);
	int marks, k, chooses = 0;
	if (!port_pixel_begin_ahead(&state))
		return 1;
	port_shader_key_of(&state, &key);
	key.light = 1;
	key.depth = 0;
	for (k = 0; k < 8; k++)
		chooses |= ((key.stage_rgb_out[k] | key.stage_alpha_out[k]) & CHOOSE_BY_R0_ALPHA) != 0;
	marks = marks_of(&key);
	counts->all++;
	counts->full += marks == 0;
	counts->blurs += marks == 0 && blurs;
	counts->choose += marks == 0 && chooses;
	counts->missed += marks != 0 && (blurs || chooses);
	return 1;
}

static void check_own_passes(void)
{
	struct pass_counts counts = {0, 0, 0, 0, 0};
	port_own_passes(PORT_OWN_ALWAYS, 1, count_pass, &counts);
	test_check("every pass of the game's own that blurs or chooses is worked out in full",
		counts.blurs > 0 && counts.choose > 0 && !counts.missed);
	test_check("and no other", counts.full == counts.blurs + counts.choose);
	printf("half precision: of the game's own %d passes %d are worked out in full, %d that blur and %d that choose\n",
		counts.all, counts.full, counts.blurs, counts.choose);
}

int main(void)
{
	check_equal_bytes();
	check_means();
	check_plain_program();
	check_choosing_program();
	check_averaging_programs();
	check_own_passes();
	return test_done();
}
