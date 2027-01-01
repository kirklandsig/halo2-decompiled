/* Tests eight-pixel color programs against the plan's individual steps
   in port_span_combine. The test includes all of graphics_combiners_eight.c.
   The test skips draws without an eight-pixel program. On 32-bit x86,
   port_mix_make can build code for eight pixels at once or four twice,
   depending on the processor and HALO2_PORT_PIXEL_WIDE.
   It builds a list of steps on other processors,
   with HALO2_PORT_PIXEL_CODE=0 or when executable memory is unavailable.

   The programs come from test_random_draws.h. The test can set a bit
   to choose between two products by the high or low bit of R0's alpha.
   The count includes outputs with no destination.

   The test fills registers with random values, including 0, 1 and 0.5.
   Signed components of a pair start at -256/255. Registers start with NaN.
   The test then fills the inputs the plan holds, including some the program does not read.

   With an eight-pixel program and an active pair texture, it tries a random
   mask of signed components on a second pass. If the signs change
   the calculation, the previously saved program must not replace the new one.

   Prints "color_program: <programs> programs, <high> that choose by the
   highest bit, <low> by the lowest, <signed> that read a signed part, <lanes>
   lanes compared, <wrong> wrong". Each program gives 32 lanes to compare: four
   parts of eight pixels.

   Argument 1 sets the number of draws. Argument 2 selects another sequence of
   random numbers. */

#include <math.h>

#include "test_random_draws.h"
#include "../../graphics/graphics_combiners_eight.c"

static float test_number(void)
{
	static float const plain[] = { 0.0f, 1.0f, 0.5f, 1.0f / 255.0f, 254.0f / 255.0f };
	return test_next(5) ? (float)test_next(256) / 255.0f : plain[test_next(5)];
}

/* a part of a texel: a signed one is twice a signed byte over 255, now and then the lowest */
static float test_texel_part(int is_signed)
{
	int const byte = test_next(8) ? (int)test_next(256) - 128 : -128;
	return is_signed ? 2.0f * (float)byte / 255.0f : test_number();
}

/* the signed parts of what stage reads: a texel's, for the coordinates themselves have none */
static int test_signs_of(struct port_pixel_plan const *plan, unsigned stage)
{
	return test_pixel.texture_modes[stage] == PORT_MODE_FLAT ? plan->textures[stage].signs : 0;
}

/* the registers as a span's textures and colors fill them: what the plan
   says is held, NaN elsewhere */
static void test_fill(struct port_pixel_plan const *plan, port_wideh_vec (*s)[4])
{
	int slot, part, lane, stage;
	for (slot = 0; slot < 16; slot++)
		for (part = 0; part < 4; part++)
			for (lane = 0; lane < 8; lane++)
				((float *)&s[slot][part])[lane] = __builtin_nanf("");
	for (part = 0; part < 4; part++)
		for (lane = 0; lane < 8; lane++)
		{
			if (plan->wide_reads & PORT_WIDE_READS_V0)
				((float *)&s[PORT_REG_V0][part])[lane] = test_number();
			if (plan->wide_reads & PORT_WIDE_READS_V1)
				((float *)&s[PORT_REG_V1][part])[lane] = test_number();
			if (part == 3 && plan->fog)
				((float *)&s[PORT_REG_FOG][3])[lane] = test_number();
		}
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_plan_texture const *t = &plan->textures[stage];
		slot = PORT_REG_T0 + stage;
		for (part = 0; part < 4; part++)
			for (lane = 0; lane < 8; lane++)
				if (plan->alike >> stage & 1)
					((float *)&s[slot][part])[lane] = plan->alike_value[stage][part];
				else if (part == 3 && t->alpha_one)
					((float *)&s[slot][part])[lane] = 1.0f;
				else if (part && part < t->gray)
					((float *)&s[slot][part])[lane] = ((float *)&s[slot][0])[lane];
				else if (t->held >> part & 1)
					((float *)&s[slot][part])[lane] = test_texel_part(test_signs_of(plan, stage) >> part & 1);
	}
}

/* Let R0's alpha select a product in place of the sum and send it to R0 or R1. */
static inline __attribute__((always_inline)) DWORD test_select_product(DWORD output)
{
	unsigned destination = PORT_REG_R0 + test_next(2);
	return (output & ~0xf00u) | (destination << 8) | TEST_SELECT_PRODUCT;
}

/* Builds a random draw and gives each RGB and alpha output a chance to
   select one of two products using R0's alpha. Returns true if any output
   has the selection bit set, even without a destination for the result.
   BY_HIGHEST selects the high bit instead of the low bit. */
static unsigned test_choosing_draw(unsigned by_highest)
{
	D3DPIXELSHADERDEF *p = &test_pixel.definition;
	unsigned i, chooses = 0;
	test_random_draw();
	p->PSCombinerCount |= by_highest << 8;
	for (i = 0; i < (p->PSCombinerCount & 15); i++)
	{
		if (test_next(2))
			p->PSRGBOutputs[i] = test_select_product(p->PSRGBOutputs[i]);
		if (test_next(2))
			p->PSAlphaOutputs[i] = test_select_product(p->PSAlphaOutputs[i]);
		chooses |= (p->PSRGBOutputs[i] | p->PSAlphaOutputs[i]) & TEST_SELECT_PRODUCT;
	}
	return chooses != 0;
}

/* Chooses a random mask of signed components for each active pair texture.
   Returns true if the draw has any such texture. The mask can stay the same. */
static int test_other_signs(void)
{
	unsigned stage, pairs = 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (test_pixel.texture_modes[stage] && port_wide_kind(test_pixel.samplers[stage].kind) == PORT_TEXEL_PAIR)
		{
			test_pixel.samplers[stage].kind = PORT_TEXEL_PAIR + (int)test_next(16);
			pairs++;
		}
	return pairs != 0;
}

/* whether the draw's program reads a signed part of a texel */
static int test_reads_signed(struct port_pixel_plan const *plan)
{
	unsigned stage;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (!(plan->wide_zero >> (PORT_REG_T0 + stage) & 1) && (test_signs_of(plan, stage) & plan->textures[stage].parts))
			return 1;
	return 0;
}

PORT_BUILT_FOR("sse4.1")
/* Compare eight pixels on random registers with the plan's own steps.
   Return the number of lanes that differ, or -1 if there is no eight-pixel program. */
static int test_program_of_draw(struct port_pixel_plan *plan)
{
	static struct port_wide_register __attribute__((aligned(64))) registers;
	port_wideh_vec (*s)[4] = (port_wideh_vec (*)[4])(void *)registers.s;
	float __attribute__((aligned(32))) got[4][8], right[4][8];
	int part, lane, wrong = 0;
	plan->busy = 0;
	if (!port_plan_begin_in(plan, &test_pixel) || !(plan->code_eight || plan->steps))
		return -1;
	test_fill(plan, s);
	if (plan->steps)
		PORT_FORM_OF_EIGHT(steps)(plan->steps, (void *)s, (void *)got);
	else
	{
		plan->code_eight(s, got);
		if (port_form() == PORT_FORM_HALVES)   /* (it does four) */
			plan->code_eight((port_vec *)(void *)s + 1, (port_vec *)(void *)got + 1);
	}
	/* The same registers by the plan's own steps. These read the draw's constants from the band's registers, which
	   port_pixel_plan_band fills. With plan->code at NULL the combine step runs port_span_combine and not the
	   machine code for four pixels. */
	port_pixel_plan_band(plan, 0, &test_pixel);
	plan->code = NULL;
	port_wideh_combine(plan, 0, (port_wideh_vec (*)[4])(void *)s, (port_wideh_vec *)(void *)right);
	for (part = 0; part < 4; part++)
		for (lane = 0; lane < 8; lane++)
		{
			float const a = got[part][lane], b = right[part][lane];
			wrong += !(a == b || (isnan(a) && isnan(b)));
		}
	return wrong;
}

int main(int argc, char **argv)
{
	static struct port_pixel_plan plan;
	unsigned long draws = test_count_of(argc, argv, 20000), d, made = 0, high = 0, low = 0, of_signed = 0, wrong = 0;
	test_other_row(argc, argv);
	test_textures_made(1);
	for (d = 0; d < draws; d++)
	{
		unsigned const by_highest = test_next(2), chooses = test_choosing_draw(by_highest);
		int turn;
		for (turn = 0; turn < 2 && (!turn || test_other_signs()); turn++)
		{
			int const differ = test_program_of_draw(&plan);
			if (differ < 0)
				break;
			made++;
			high += chooses && by_highest;
			low += chooses && !by_highest;
			of_signed += test_reads_signed(&plan);
			wrong += differ;
		}
	}
	printf("color_program: %lu programs, %lu that choose by the highest bit, %lu by the lowest, %lu that read a signed part, "
		"%lu lanes compared, %lu wrong\n", made, high, low, of_signed, 32 * made, wrong);
	return wrong != 0;
}
PORT_BUILT_END
