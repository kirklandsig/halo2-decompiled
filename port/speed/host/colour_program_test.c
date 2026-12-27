/* port/speed/host/colour_program_test.c: the colour program for eight pixels
   (graphics_combiners_eight.c's port_mix_make), as code in whichever processor's
   steps HALO2_PORT_PIXEL_WIDE asks for or, with HALO2_PORT_PIXEL_CODE=0, as a
   list of steps, against the plan's own steps one after another
   (port_span_combine). It takes graphics_combiners_eight.c in whole. The programs
   are those of test_random_draws.h, but most also choose between two products, by
   the highest or the lowest bit of R0's alpha, which the drawn tests have
   seldom. The registers get random numbers, now and then 0, 1 or a half, and
   hold NaN where the program is said to read nothing.

   Prints "colour_program: <programs> programs, <high> that choose by the
   highest bit, <low> by the lowest, <lanes> lanes compared, <wrong> wrong". A
   second number adds to where the random ones begin. */

#include "test_random_draws.h"
#include "../../graphics/graphics_combiners_eight.c"

static float test_number(void)
{
	static float const plain[] = { 0.0f, 1.0f, 0.5f, 1.0f / 255.0f, 254.0f / 255.0f };
	return test_next(5) ? (float)test_next(256) / 255.0f : plain[test_next(5)];
}

/* the registers as a span's textures and colours fill them: what the plan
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
				else if (part && part < t->grey)
					((float *)&s[slot][part])[lane] = ((float *)&s[slot][0])[lane];
				else if (t->held >> part & 1)
					((float *)&s[slot][part])[lane] = test_number();
	}
}

/* Let R0's alpha select a product in place of the sum and send it to R0 or R1. */
static inline __attribute__((always_inline)) DWORD test_select_product(DWORD output)
{
	unsigned destination = PORT_REG_R0 + test_next(2);
	return (output & ~0xf00u) | (destination << 8) | TEST_SELECT_PRODUCT;
}

PORT_BUILT_FOR("sse4.1")
int main(int argc, char **argv)
{
	static struct port_pixel_plan plan;
	static struct port_wide_register __attribute__((aligned(64))) registers;
	port_wideh_vec (*s)[4] = (port_wideh_vec (*)[4])(void *)registers.s;
	unsigned long programs = test_count_of(argc, argv, 20000), d, made = 0, high = 0, low = 0, lanes = 0, wrong = 0;
	test_other_row(argc, argv);
	test_textures_made(1);
	for (d = 0; d < programs; d++)
	{
		float __attribute__((aligned(32))) got[4][8], right[4][8];
		unsigned i, sign = test_next(2), chooses = 0, part, lane;
		test_random_draw();
		test_pixel.definition.PSCombinerCount |= sign << 8;
		for (i = 0; i < (test_pixel.definition.PSCombinerCount & 15); i++)
		{
			if (test_next(2))
				test_pixel.definition.PSRGBOutputs[i] = test_select_product(test_pixel.definition.PSRGBOutputs[i]);
			if (test_next(2))
				test_pixel.definition.PSAlphaOutputs[i] = test_select_product(test_pixel.definition.PSAlphaOutputs[i]);
			chooses |= (test_pixel.definition.PSRGBOutputs[i] | test_pixel.definition.PSAlphaOutputs[i]) & TEST_SELECT_PRODUCT;
		}
		plan.busy = 0;
		if (!port_plan_begin_in(&plan, &test_pixel) || !(plan.code_eight || plan.steps))
			continue;
		made++;
		high += chooses && sign;
		low += chooses && !sign;
		test_fill(&plan, s);
		if (plan.steps)
			PORT_FORM_OF_EIGHT(steps)(plan.steps, (void *)s, (void *)got);
		else
		{
			plan.code_eight(s, got);
			if (port_form() == PORT_FORM_HALVES)   /* (it does four) */
				plan.code_eight((port_vec *)(void *)s + 1, (port_vec *)(void *)got + 1);
		}
		/* (the plain steps read the draw's constants from the band's registers) */
		port_pixel_plan_band(&plan, 0, &test_pixel);
		plan.code = NULL;
		port_wideh_combine(&plan, 0, (port_wideh_vec (*)[4])(void *)s, (port_wideh_vec *)(void *)right);
		for (part = 0; part < 4; part++)
			for (lane = 0; lane < 8; lane++, lanes++)
				wrong += !(got[part][lane] == right[part][lane] || (got[part][lane] != got[part][lane] && right[part][lane] != right[part][lane]));
	}
	printf("colour_program: %lu programs, %lu that choose by the highest bit, %lu by the lowest, %lu lanes compared, "
		"%lu wrong\n", made, high, low, lanes, wrong);
	return wrong != 0;
}
PORT_BUILT_END
