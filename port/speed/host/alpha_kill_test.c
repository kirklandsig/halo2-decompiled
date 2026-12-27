/* port/speed/host/alpha_kill_test.c: draws that leave a pixel out where a
   texel's alpha rounds to 0, eight or four pixels at a time (port_plan_kill_of in
   graphics_plan.c). A host C test of port/speed/test.py's.

   The test draws each random scene twice from the same initial buffers.
   It shades one pixel at a time with port_pixel_shade, then follows the
   settings. Both runs must give the same color and depth buffers and the
   same counts of pixels shaded, rejected by the alpha test, and blended.

   A draw is a few triangles of one to four stages, one or more of which leave
   the pixel out. The textures are of every kind with an alpha, much of it 0,
   and two without; the programs read a texel's alpha or do not. Borders,
   levels, a coordinate that is NaN, an alpha test, a blend, a depth test
   and the stencil come now and then.

   Argument 1 sets the number of draws. Argument 2 selects another sequence
   of random numbers. Argument 3 selects a deliberate fault in the second draw.
   With 1, if at least two stages discard pixels, turn off the discard test
   for the lowest numbered one. The stage still runs. With 2, make stages
   0 and 1 discard pixels on zero alpha if sampler 1 is on.

   Prints "alpha_kill: <draws> draws, <plans> side by side, <pixels> pixels
   shaded, <wrong> wrong". */

#include "test_random_draws.h"

/* a draw one or more of whose stages leave a pixel out where the texel's
   alpha rounds to 0 */
static void test_draw(void)
{
	unsigned stages = 1 + test_next(4), stage;
	int weighed = (int)test_next(2);
	test_begin_draw();
	test_weighing_program(test_next(4));
	if (test_next(3) == 0)
		test_random_alpha_test();
	test_random_depth_and_stencil();
	if (test_next(3) == 0)
		test_blend_by_alpha(&test_pixel);
	for (stage = 0; stage < stages; stage++)
	{
		test_random_sampler(stage);
		if (test_next(2))
			test_pixel.kill |= 1u << stage;
	}
	if (!test_pixel.kill)
		test_pixel.kill = 1u << test_next(stages);
	test_random_triangles(stages, weighed, 0);
}

int main(int argc, char **argv)
{
	unsigned draws = test_count_of(argc, argv, 2000), fault = argc > 3 ? (unsigned)atoi(argv[3]) : 0, d;
	unsigned long plans = 0, wrong = 0;
	unsigned long long shaded = 0;
	port_pixel_plan_mode();
	test_other_row(argc, argv);
	test_textures_made(0);
	for (d = 0; d < draws; d++)
	{
		struct port_pixel_counts first;
		unsigned long planned;
		unsigned kill;
		test_draw();
		kill = test_pixel.kill;
		test_memory_before(d, 0);
		port_pixel_kill_value = 0;      /* a pixel at a time */
		test_make();
		test_keep_first();
		first = test_counts;
		port_pixel_kill_value = -1;     /* as the environment asks */
		if (fault == 1 && (kill & (kill - 1)))
			test_pixel.kill = kill & (kill - 1);
		else if (fault == 2 && test_pixel.samplers[1].on)
			test_pixel.kill |= 3;
		planned = port_plan_draws_all;
		test_make();
		plans += port_plan_draws_all != planned;
		shaded += test_counts.shaded;
		if ((test_colour_differs() || test_depth_differs() || first.shaded != test_counts.shaded ||
			first.alpha_tested_out != test_counts.alpha_tested_out || first.blended != test_counts.blended) && wrong++ < 5)
			fprintf(stderr, "alpha_kill: draw %u differs: %lu and %lu shaded, kill %x, kinds %d %d %d %d\n", d,
				first.shaded, test_counts.shaded, kill, test_pixel.samplers[0].kind, test_pixel.samplers[1].kind,
				test_pixel.samplers[2].kind, test_pixel.samplers[3].kind);
	}
	printf("alpha_kill: %u draws, %lu side by side, %llu pixels shaded, %lu wrong\n", draws, plans, shaded, wrong);
	return wrong != 0;
}
