/* port/speed/host/unchanged_pixels_test.c: draws that leave a pixel's colour
   as it was where a texel or a corner's colour is 0, a host C test of
   port/speed/test.py's. It takes graphics_plan_unchanged.c in whole, to turn its
   setting.

   Random draws, each made twice on the same memory: every span worked out,
   then as the settings ask. A draw is a few triangles weighed through 1/w or
   not, of one to four stages that read textures of every kind, half of each
   often black or with an alpha of 0, some of one colour, with borders, several
   levels, up to four reads a pixel and a coordinate that is NaN now and
   then; its colour program is random (inputs, mappings, dot products, the
   multiplexer, the outputs' steps, the last sum), and so are its blend, its
   channels, its depth test and its stencil. Colour, depth and every count must
   be the same.

   Prints the number of draws, draws that qualify for the shortcut,
   pixels shaded, an estimate of pixels left unchanged and wrong draws.
   A zero in a texel, a pair of texels or a corner color can qualify
   a draw. For those draws the estimate subtracts the number of target
   words that change from the number of blends. Several blends can
   reach the same word.

   Argument 2 selects another sequence of draws. Argument 3 introduces
   a fault in the shortcut. Fault 1 ignores alpha in the channel mask.
   Fault 2 sets the destination blend factor to one. Fault 3 treats
   a texel's zero alpha as sufficient for any program. Fault 4 accepts
   either of two texels that must both be zero. */

/* (the drawing calls the one below, which counts and puts in the faults) */
#define port_pixel_plan_dark port_pixel_plan_dark_own
#include "test_random_draws.h"
#include "../../graphics/graphics_plan_unchanged.c"
#undef port_pixel_plan_dark

static unsigned test_fault;
static unsigned long test_darks;     /* Draws whose plan can skip work for a zero texel, two zero texels or a zero corner color. */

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
		if (test_colour_differs() || memcmp(&first, &test_counts, sizeof(first)) == 0)
			break;
	}
	return first;
}

int main(int argc, char **argv)
{
	unsigned draws = test_count_of(argc, argv, 2000), fault = argc > 3 ? (unsigned)atoi(argv[3]) : 0, d, k;
	unsigned long wrong = 0;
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
		test_random_draw();
		test_memory_before(d, 1);
		first = test_both(dark, fault);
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
	printf("unchanged_pixels: %u draws, %lu with a texel that may answer, %llu pixels shaded, %llu of those draws' left as they "
		"were, %lu wrong\n", draws, test_darks, shaded, kept, wrong);
	return wrong != 0;
}
