/* port/speed/host/level_bound_test.c: the bound that lets a triangle's stage
   take level 0 on a whole band (graphics_plan_levels.c's port_pixel_plan_near)
   against the level worked out at sampled pixels, a host C test of
   port/speed/test.py's. It includes that file and graphics_wide.c in whole, to
   call their private functions.

   Each case is a random stage (texels or fractions of a size, with and without
   a bias and levels), a random plane of 1/w, two coordinates' planes (some far
   from 0, where their steps cancel) and a box of pixels. The test estimates
   the largest scale the bound accepts, skipping cases where it finds none.
   At that scale, port_pixel_lods_at must give level 0 at each sample.
   In eight-pixel mode, every eighth sample starts a group that must
   also succeed and give level 0 in all lanes. The test counts a case as
   close if increasing the scale by a tenth gives a nonzero level or the
   eight-pixel calculation fails.

   Argument 1: how many cases. Argument 2, "cubes": the stage is a cube map's,
   and its three coordinates are a direction. A longer direction reads the same
   texel, so only the changes across and down are scaled to the bound's edge,
   not the starting values. The level is the plain way's (port_lodc_lookup_rho)
   from port_pixel_lods_at's coordinates. The bound takes the part that changes
   most for the face's own axis, whose change counts for both coordinates on
   the face. That makes it less tight, so here a case is close if a scale
   67 percent larger gives another level or the eight-pixel calculation fails.
   Each case has an even chance of giving one part a large starting value,
   as a direction on a mesh has.

   Prints "level_bound: <cases> cases, <edges> at an edge, <close> close,
   <pixels> pixels, <wrong> wrong". */

#include "../../graphics/graphics_plan_levels.c"
#include "../../graphics/graphics_wide.c"

#include "test_random.h"

/* a size between 10^LEAST and 10^MOST, either sign */
static float test_size(float least, float most)
{
	float const part = test_part();
	return (test_next(2) ? 1.0f : -1.0f) * powf(10.0f, least + (most - least) * part);
}

static struct port_pixel_plan test_plan;
static struct port_pixel_state test_pixel;
static struct port_pixel_counts test_counts;

static int test_cubes;

/* Scale the coordinates and return whether the plan permits level zero throughout the box. */
static int test_near(struct port_lod_planes const *planes, float scale, long const box[4], struct port_lod_planes *scaled)
{
	int k, i;
	*scaled = *planes;
	for (k = 0; k < 4; k++)
		for (i = 0; i < 3; i++)
			scaled->p[0][k][i] = planes->p[0][k][i] * (test_cubes && i == 0 ? 1.0f : scale);
	return (int)(port_pixel_plan_near(&test_plan, scaled, box[0], box[1], box[2], box[3]) >>
		(test_cubes ? PORT_LOD_NEAR_CUBES : 0) & 1u);
}

/* Counts nonzero texture levels in the box and failures of the eight-pixel level calculation.
   Checks every pixel of a small box, otherwise some along its edges and some
   across the box. */
static unsigned long test_levels(struct port_lod_planes const *planes, long const box[4], unsigned long *pixels)
{
	long wide = box[1] - box[0] + 1, high = box[3] - box[2] + 1, n, all = wide * high, looks = all < 600 ? all : 600;
	unsigned long failures = 0;
	for (n = 0; n < looks; n++)
	{
		long column = box[0] + (all < 600 ? n % wide : (long)test_next((unsigned)wide));
		long row = box[2] + (all < 600 ? n / wide : (long)test_next((unsigned)high));
		float lods[PORT_TEXTURE_STAGES] = { 0 };
		if (all >= 600 && n < 300)
		{
			if (n & 1)
				column = n & 2 ? box[0] : box[1];
			else
				row = n & 2 ? box[2] : box[3];
			if (n < 4)
				column = n & 1 ? box[0] : box[1], row = n & 2 ? box[2] : box[3];
		}
		port_pixel_lods_at(&test_pixel, planes, (float)column, (float)row, lods);
		if (test_cubes)
		{
			float const *numbers = test_plan.textures[0].numbers;
			float rho = port_lodc_lookup_rho(0, PORT_MODE_CUBE, (float const (*)[3][4])test_pixel.point, NULL,
				numbers[0], numbers[1]);
			lods[0] = port_stage_lod(rho, 0.5f * port_log2(rho), numbers);
		}
		failures += lods[0] != 0.0f;
#if PORT_WIDE_EIGHT
		if (port_form() != PORT_FORM_FOUR && !(n & 7))
		{
			int __attribute__((aligned(32))) columns[8], rows[8];
			float const *eight;
			int lane;
			for (lane = 0; lane < 8; lane++)
			{
				columns[lane] = (int)(column + lane <= box[1] ? column + lane : box[1]);
				rows[lane] = (int)row;
			}
			port_wide_triangle_begin(&test_plan, 0, &test_pixel, planes);
			eight = (float const *)PORT_FORM_OF_EIGHT(levels)(&test_plan, 0, columns, rows);
			for (lane = 0; eight && lane < 8; lane++)
				failures += eight[lane] != 0.0f;
			failures += !eight;
		}
#endif
		++*pixels;
	}
	return failures;
}

/* Choose a sampler and compute its level-of-detail limits for stage zero. */
static void test_prepare_sampler(void)
{
	struct port_sampler *s = &test_pixel.samplers[0];
	struct port_plan_texture *t = &test_plan.textures[0];
	memset(s, 0, sizeof(*s));
	s->on = 1;
	s->linear = test_next(4) == 0;
	s->width = 1u << test_next(11);
	s->height = test_cubes ? s->width : 1u << test_next(11);
	s->cube = test_cubes;
	s->mip_levels = 1 + test_next(9);
	s->mip_reads = s->mip_levels > 1 && test_next(3);
	s->mip_filter = s->mip_reads ? D3DTEXF_POINT + test_next(2) : D3DTEXF_NONE;
	s->min_filter = D3DTEXF_POINT;
	s->mag_filter = D3DTEXF_LINEAR;
	s->lod_bias = test_next(2) ? 0.0f : (float)((int)test_next(257) - 128) / 32.0f;
	test_pixel.texture_modes[0] = test_cubes ? PORT_MODE_CUBE : PORT_MODE_FLAT;
	test_plan.wide = PORT_WIDE_PLAIN;
	port_stage_lod_numbers(s, t->numbers);
	t->any_level = 0;
	t->near_most = port_plan_near_most(t->numbers);
}

/* Generate the coordinate planes and the pixel box. MAJOR is the part of a cube map's direction, 0 to 2, that gets a
   large starting value. 3 selects none. */
static void test_make_planes_and_box(struct port_lod_planes *planes, long box[4], int major)
{
	int k, i;
	memset(planes, 0, sizeof(*planes));
	planes->stages = !test_cubes;
	planes->needs = test_cubes;
	planes->q[0] = port_size(test_size(-4.0f, 0.0f));
	planes->q[1] = test_next(5) ? planes->q[0] * test_size(-7.0f, -1.5f) : 0.0f;
	planes->q[2] = test_next(5) ? planes->q[0] * test_size(-7.0f, -1.5f) : 0.0f;
	planes->q[3] = (float)test_next(640 * 16) / 16.0f - 0.5f;
	planes->q[4] = (float)test_next(480 * 16) / 16.0f - 0.5f;
	for (k = 0; k < (test_cubes ? 3 : 2); k++)
	{
		float far = test_next(3) ? 0.0f : test_size(0.0f, 3.5f);
		for (i = 0; i < 3; i++)
			planes->p[0][k][i] = far * planes->q[i] + planes->q[0] * (i ? test_size(-4.0f, 0.0f) : test_size(-2.0f, 1.0f));
		if (test_cubes && k == major)
			planes->p[0][k][0] = planes->q[0] * test_size(1.0f, 2.0f);
	}
	box[0] = (long)test_next(600);
	box[1] = box[0] + (long)test_next(test_next(2) ? 40 : 40 + 600 - (unsigned)box[0]);
	box[2] = (long)test_next(440);
	box[3] = box[2] + (long)test_next(test_next(3) ? 4 : 40);
}

/* Estimates the largest scale the bound accepts. Returns the accepted
   end of the search interval after 22 refinements, or zero if the search
   finds no accepted scale. */
static float test_largest_scale(struct port_lod_planes const *planes, long const box[4])
{
	struct port_lod_planes scaled;
	float low, high;
	int step;
	for (low = 1.0f; low > 1e-12f && !test_near(planes, low, box, &scaled); low *= 0.25f)
		;
	if (low <= 1e-12f)
		return 0.0f;
	for (high = low * 4.0f; high < 1e12f && test_near(planes, high, box, &scaled); high *= 4.0f)
		low = high;
	for (step = 0; step < 22; step++)
	{
		float middle = 0.5f * (low + high);
		if (test_near(planes, middle, box, &scaled))
			low = middle;
		else
			high = middle;
	}
	return low;
}

int main(int argc, char **argv)
{
	unsigned long cases = test_count_of(argc, argv, 20000), c, edges = 0, close = 0, pixels = 0, wrong = 0, other = 0;
	test_cubes = argc > 2 && strcmp(argv[2], "cubes") == 0;
	test_plan.cube_lods = test_cubes;
	test_plan.used_count = 1;   /* (stage 0) */
	test_pixel.counts = &test_counts;
	for (c = 0; c < cases; c++)
	{
		struct port_lod_planes planes, scaled;
		long box[4];
		float scale;
		int major = test_next(2) ? (int)test_next(3) : 3;
		test_prepare_sampler();
		test_make_planes_and_box(&planes, box, major);
		scale = test_largest_scale(&planes, box);
		if (!scale)
			continue;
		edges++;
		test_near(&planes, scale, box, &scaled);
		if (test_levels(&scaled, box, &pixels))
			wrong++;
		test_near(&planes, scale * (test_cubes ? 1.67f : 1.1f), box, &scaled);
		close += test_levels(&scaled, box, &other) != 0;
	}
	printf("level_bound: %lu cases, %lu at an edge, %lu close, %lu pixels, %lu wrong\n", cases, edges, close, pixels, wrong);
	return wrong != 0;
}
