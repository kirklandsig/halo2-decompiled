/* port/speed/host/levels_test.c: the bound that lets a triangle's stage
   take level 0 on a whole band (graphics_pixel.c's port_pixel_plan_near)
   against the level worked out at each pixel, a host C test of
   port/speed/test.py's. It takes graphics_pixel.c in whole, for the plan's
   own parts, and links nothing else of the port.

   Each case is a random stage (texels or fractions of a size, with and
   without a bias and levels), a random plane of 1/w, two coordinates'
   planes (some far from 0, where their steps cancel) and a box of pixels.
   The coordinates are scaled to the largest the bound still answers for,
   so every case stands at the bound's edge; there each pixel's level by
   port_pixel_lods_at (and eight at a time, where the machine has them)
   must be 0. How near the edge is to the truth is counted too: the cases
   where a tenth more finds a pixel with a level.

   Argument 2, "cubes": the stage is a cube map's, its three
   coordinates a direction. A longer direction reads the same texel, so
   here the changes alone are scaled to the bound's edge, and the level is
   port_plan_cube_rho's from port_pixel_lods_at's coordinates. The bound
   takes any part for the face's own axis, whose change counts twice, so
   close is within two thirds more here, and half the cases have one part
   well above the others, as a direction on a mesh has.

   Prints "levels: <cases> cases, <edges> at an edge, <close> close,
   <pixels> pixels, <wrong> wrong". */

#include "../../graphics/graphics_pixel.c"

static unsigned long long test_state = 88172645463325252ull;

static unsigned test_next(unsigned n)
{
	test_state ^= test_state << 13;
	test_state ^= test_state >> 7;
	test_state ^= test_state << 17;
	return (unsigned)(test_state >> 20) % n;
}

/* a size between 10^LEAST and 10^MOST, either sign */
static float test_size(float least, float most)
{
	float part = (float)test_next(1u << 20) / (float)(1u << 20);
	return (test_next(2) ? 1.0f : -1.0f) * powf(10.0f, least + (most - least) * part);
}

static struct port_pixel_plan test_plan;
static struct port_pixel_state test_pixel;
static struct port_pixel_counts test_counts;

static int test_cubes;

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

/* the pixels of the box with a level: every one of a small box, else its
   edges' and some inside */
static unsigned long test_levels(struct port_lod_planes const *planes, long const box[4], unsigned long *pixels)
{
	long wide = box[1] - box[0] + 1, high = box[3] - box[2] + 1, n, all = wide * high, looks = all < 600 ? all : 600;
	unsigned long with = 0;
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
			float rho = port_plan_cube_rho((float const (*)[4])test_pixel.point[0], numbers[0], numbers[1]);
			lods[0] = port_stage_lod(rho, 0.5f * port_log2(rho), numbers);
		}
		with += lods[0] != 0.0f;
#if PORT_WIDE_EIGHT
		if (port_pixel_wide_lanes() == 8 && !(n & 7))
		{
			int __attribute__((aligned(32))) columns[8], rows[8];
			port_wide8_vec eight[PORT_TEXTURE_STAGES];   /* (either form's: eight floats) */
			int lane;
			for (lane = 0; lane < 8; lane++)
			{
				columns[lane] = (int)(column + lane <= box[1] ? column + lane : box[1]);
				rows[lane] = (int)row;
			}
			if (!(port_pixel_wide_halves() ? port_wideh_lods(&test_plan, planes, columns, rows, (port_wideh_vec *)eight) :
				port_wide8_lods(&test_plan, planes, columns, rows, eight)))
				with++;
			else
				for (lane = 0; lane < 8; lane++)
					with += ((float const *)&eight[0])[lane] != 0.0f;
		}
#endif
		++*pixels;
	}
	return with;
}

int main(int argc, char **argv)
{
	unsigned long cases = argc > 1 ? strtoul(argv[1], NULL, 0) : 20000, c, edges = 0, close = 0, pixels = 0, wrong = 0, other = 0;
	test_cubes = argc > 2 && strcmp(argv[2], "cubes") == 0;
	test_plan.cube_lods = test_cubes;
	test_pixel.counts = &test_counts;
	for (c = 0; c < cases; c++)
	{
		struct port_sampler *s = &test_pixel.samplers[0];
		struct port_plan_texture *t = &test_plan.textures[0];
		struct port_lod_planes planes, scaled;
		long box[4];
		float low, high;
		int k, i, step, major = test_next(2) ? (int)test_next(3) : 3;
		memset(s, 0, sizeof(*s));
		memset(&planes, 0, sizeof(planes));
		s->on = 1;
		s->linear = test_next(4) == 0;
		s->width = 1u << test_next(11);
		s->height = test_cubes ? s->width : 1u << test_next(11);
		s->cube = test_cubes;
		s->mip_levels = 1 + test_next(9);
		s->mip_reads = s->mip_levels > 1 && test_next(3);
		s->mip_filter = s->mip_reads ? 1 + test_next(2) : 0;
		s->min_filter = 1;
		s->mag_filter = 2;
		s->lod_bias = test_next(2) ? 0.0f : (float)((int)test_next(257) - 128) / 32.0f;
		test_pixel.texture_modes[0] = test_cubes ? 3 : 1;
		test_plan.wide = 1;
		port_stage_lod_numbers(s, t->numbers);
		t->any_level = 0;
		t->near_most = port_plan_near_most(t->numbers);
		planes.stages = !test_cubes;
		planes.needs = test_cubes;
		planes.q[0] = port_size(test_size(-4.0f, 0.0f));
		planes.q[1] = test_next(5) ? planes.q[0] * test_size(-7.0f, -1.5f) : 0.0f;
		planes.q[2] = test_next(5) ? planes.q[0] * test_size(-7.0f, -1.5f) : 0.0f;
		planes.q[3] = (float)test_next(640 * 16) / 16.0f - 0.5f;
		planes.q[4] = (float)test_next(480 * 16) / 16.0f - 0.5f;
		for (k = 0; k < (test_cubes ? 3 : 2); k++)
		{
			float far = test_next(3) ? 0.0f : test_size(0.0f, 3.5f);
			for (i = 0; i < 3; i++)
				planes.p[0][k][i] = far * planes.q[i] + planes.q[0] * (i ? test_size(-4.0f, 0.0f) : test_size(-2.0f, 1.0f));
			if (test_cubes && k == major)
				planes.p[0][k][0] = planes.q[0] * test_size(1.0f, 2.0f);
		}
		box[0] = (long)test_next(600);
		box[1] = box[0] + (long)test_next(test_next(2) ? 40 : 40 + 600 - (unsigned)box[0]);
		box[2] = (long)test_next(440);
		box[3] = box[2] + (long)test_next(test_next(3) ? 4 : 40);
		for (low = 1.0f; low > 1e-12f && !test_near(&planes, low, box, &scaled); low *= 0.25f)
			;
		if (!(low > 1e-12f))
			continue;
		for (high = low * 4.0f; high < 1e12f && test_near(&planes, high, box, &scaled); high *= 4.0f)
			low = high;
		for (step = 0; step < 22; step++)
		{
			float middle = 0.5f * (low + high);
			if (test_near(&planes, middle, box, &scaled))
				low = middle;
			else
				high = middle;
		}
		edges++;
		test_near(&planes, low, box, &scaled);
		if (test_levels(&scaled, box, &pixels))
			wrong++;
		test_near(&planes, low * (test_cubes ? 1.67f : 1.1f), box, &scaled);
		close += test_levels(&scaled, box, &other) != 0;
	}
	printf("levels: %lu cases, %lu at an edge, %lu close, %lu pixels, %lu wrong\n", cases, edges, close, pixels, wrong);
	return wrong != 0;
}
