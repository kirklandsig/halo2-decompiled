/* port/speed/host/shadow_maps_test.c: the reads of the lights' depth maps in
   the software path (port_sample_shadow in graphics_texel_reads.c, PORT_W(shadow)
   in graphics_pixel_lanes_levels.h), a host C test of port/speed/test.py's.

   Start at test_one. It builds the maps, calls test_expected for the
   ordinary draws and submits the rectangle. main checks the finished
   pixels and computes the checksum.

   Each draw is a rectangle whose first three stages each read a depth map of
   random depths, of any size from 1 by 1 to 64 by 64, in rows (now and then in
   the swizzled order), through one of the eight compares, with random filters
   and address modes, and a border with equal or different channel values.

   The test calculates the expected pixel in double precision. One stage
   supplies the color and one supplies the alpha. They can be the same
   stage. The test compares each sampled depth with the third coordinate
   after division by the fourth. For linear filtering it weights the four
   answers. It skips and counts pixels too close to a point sample's texel
   edge, a change in the comparison result or a rounding step.

   Every fourth draw is a wild draw. It can use NaN, infinite or very large
   coordinates, or a fourth coordinate that stays at zero or crosses zero.
   Its magnification and minification filters can differ. In two of the
   eight cases, the draw also uses the first map as its depth buffer if
   the map is stored in rows. It tests the depth and sometimes writes it.
   The reference calculation does not cover wild draws. The checksum
   includes every pixel of every draw and every shared depth buffer, so
   all ways of drawing must print the same line.

   Prints "shadow_maps: <draws> draws, <pixels> pixels, <passed> passed over,
   <lit> of them partly lit, <border> past an edge with a border, <wrong>
   wrong, <lookups> reads, checksum <number>". */

#include <math.h>
#include <stdio.h>

#include "../../graphics/graphics_plan.h"
#include "test_random.h"
#include "test_target.h"

#define TEST_MAP 65536u
#define TEST_ROOM (3u * TEST_MAP)    /* a draw's three maps */
#define TEST_WAITING 16              /* the draws between two waits */
#define TEST_MEMORY (TEST_WAITING * TEST_ROOM)
#include "test_video_memory.h"

#define TEST_WIDTH 96
#define TEST_HEIGHT 64
#define TEST_NEAR 0.004   /* of a texel: as near an edge as the pixel stage's single precision can stand from the double here */

struct test_draw
{
	DWORD target[TEST_WIDTH * TEST_HEIGHT];
	DWORD expected[TEST_WIDTH * TEST_HEIGHT];
	BYTE known[TEST_WIDTH * TEST_HEIGHT];   /* Mask values are 1 for a known result, 2 for red strictly between 0 and 1, and 4 for a border read. */
	int wild;
	size_t depth;                /* the bytes of its depth buffer, at the start of its room */
};
static struct test_draw test_draws[TEST_WAITING];

struct test_map
{
	unsigned wide, high, pitch, swizzled, address[2], filter;
	DWORD border, function;
	BYTE *memory;
	struct test_plane place[4];  /* where a pixel reads, in texels; the number it compares; what divides them */
};

/* a column or a row through its address mode; -1 for the border */
static int test_place(unsigned mode, int at, int size)
{
	int round = ((at % size) + size) % size, twice = ((at % (2 * size)) + 2 * size) % (2 * size);
	switch (mode)
	{
	case D3DTADDRESS_WRAP: return round;
	case TEST_ADDRESS_MIRROR: return twice < size ? twice : 2 * size - 1 - twice;
	case D3DTADDRESS_BORDER: return at < 0 || at >= size ? -1 : at;
	default: return at < 0 ? 0 : at >= size ? size - 1 : at;
	}
}

/* Writes the result of the depth comparison to all four channels of OUT
   and returns 1. A border read sets *BORDER to 1 and supplies the border
   color in red, green, blue, alpha order instead. Returns 0 if the depths
   are too close for a reliable comparison, except for NEVER and ALWAYS. */
static int test_answer(struct test_map const *map, int column, int row, double reference, double out[4], int *border)
{
	int x = test_place(map->address[0], column, (int)map->wide), y = test_place(map->address[1], row, (int)map->high), k;
	DWORD word;
	double depth, answer = 0.0;
	if (x < 0 || y < 0)
	{
		*border = 1;
		for (k = 0; k < 4; k++)
			out[k] = (map->border >> (k == 3 ? 24 : 16 - 8 * k) & 255) / 255.0;
		return 1;
	}
	memcpy(&word, map->memory + (!map->swizzled ? (unsigned)y * map->pitch + 4 * (unsigned)x :
		4 * test_swizzled((unsigned)x, (unsigned)y, (unsigned)__builtin_ctz(map->wide), (unsigned)__builtin_ctz(map->high))), 4);
	depth = word >> 8;
	if (fabs(depth - reference) < 8.0 && map->function != TEST_CMP_NEVER && map->function != D3DCMP_ALWAYS)
		return 0;
	/* Only NEVER and ALWAYS can still have equal depths here. */
	if (map->function == D3DCMP_ALWAYS || map->function == D3DCMP_NOTEQUAL ||
		((map->function == TEST_CMP_LESS || map->function == D3DCMP_LESSEQUAL) && depth < reference) ||
		((map->function == D3DCMP_GREATER || map->function == D3DCMP_GREATEREQUAL) && depth > reference))
		answer = 1.0;
	for (k = 0; k < 4; k++)
		out[k] = answer;
	return 1;
}

static int test_read(struct test_map const *map, double u, double v, double reference, double out[4], int *border)
{
	double x, y, part[4][4];
	int k, c;
	if (map->filter != D3DTEXF_LINEAR)
	{
		if (fabs(u - floor(u + 0.5)) < TEST_NEAR || fabs(v - floor(v + 0.5)) < TEST_NEAR)
			return 0;
		return test_answer(map, (int)floor(u), (int)floor(v), reference, out, border);
	}
	x = floor(u - 0.5);
	y = floor(v - 0.5);
	for (k = 0; k < 4; k++)
		if (!test_answer(map, (int)x + (k & 1), (int)y + (k >> 1), reference, part[k], border))
			return 0;
	/* (near an edge the two sides' answers meet: nothing to pass over) */
	for (c = 0; c < 4; c++)
	{
		double top = part[0][c] + (part[1][c] - part[0][c]) * (u - 0.5 - x);
		double bottom = part[2][c] + (part[3][c] - part[2][c]) * (u - 0.5 - x);
		out[c] = top + (bottom - top) * (v - 0.5 - y);
	}
	return 1;
}

/* a map of random depths; BESIDE: only of a kind that the lanes read side by
   side */
static void test_random_map(struct test_map *map, int beside)
{
	unsigned c, k;
	map->swizzled = !beside && test_next(4) == 0;
	map->wide = map->swizzled || test_next(2) ? 1u << test_next(7) : 1 + test_next(64);
	map->high = map->swizzled || test_next(2) ? 1u << test_next(7) : 1 + test_next(64);
	if (beside)
	{
		map->wide += map->wide == 1;
		map->high += map->high == 1;
	}
	map->pitch = map->swizzled ? map->wide * 4 : ((map->wide * 4 + 63) & ~63u) + 64 * test_next(3);
	for (c = 0; c < 2; c++)
	{
		unsigned size = c ? map->high : map->wide;
		map->address[c] = D3DTADDRESS_WRAP + test_next(4);
		if (beside && (map->address[c] == TEST_ADDRESS_MIRROR || (map->address[c] == D3DTADDRESS_WRAP && (size & (size - 1)))))
			map->address[c] = D3DTADDRESS_CLAMP + test_next(2);
	}
	map->filter = test_next(4) ? D3DTEXF_LINEAR : D3DTEXF_POINT;
	map->border = test_next(3) == 0 ? 0xffffffffu : test_next(3) == 0 ? 0xff000000u : test_next(4) == 0 ? 0 :
		test_next(2) ? test_next(256) * 0x010101u | test_next(256) << 24 : test_word();
	for (k = 0; k < TEST_MAP; k += 4)
	{
		/* sixteen depths, so whole areas are nearer or farther; the
		   byte below, the stencil's, says nothing */
		DWORD word = ((test_next(16) * 0x100000u + 0x80000u) << 8) | test_next(256);
		memcpy(map->memory + k, &word, 4);
	}
}

/* Gives the device the map as the texture of STAGE, with T as its header.
   With WILD the minifying filter is random and can differ from the map's. */
static void test_give(struct test_map const *map, unsigned stage, struct D3DPixelContainer *t, int wild)
{
	DWORD *state = D3D__TextureState[stage];
	memset(t, 0, sizeof(*t));
	t->Data = TEST_PHYSICAL + (DWORD)(map->memory - test_memory);
	t->Format = PORT_SHADOW_FORMAT << 8 | 2u << 4 | 1u << 16;
	if (map->swizzled)
		t->Format |= (DWORD)__builtin_ctz(map->wide) << 20 | (DWORD)__builtin_ctz(map->high) << 24;
	else
		t->Size = (map->wide - 1) | (map->high - 1) << 12 | (map->pitch / 64 - 1) << 24;
	port_graphics.textures[stage] = (struct D3DBaseTexture *)t;
	state[D3DTSS_ADDRESSU] = map->address[0];
	state[D3DTSS_ADDRESSV] = map->address[1];
	state[D3DTSS_BORDERCOLOR] = map->border;
	state[D3DTSS_MAGFILTER] = map->filter;
	state[D3DTSS_MINFILTER] = wild ? D3DTEXF_POINT + test_next(2) : map->filter;
}

/* Sets the four coordinate planes for a map. Before division by the fourth
   coordinate, each of the first two changes by at most STEPS texels per
   pixel across or down. */
static void test_random_places(struct test_map *map, double steps)
{
	struct test_plane *p = map->place;
	unsigned c;
	for (c = 0; c < 2; c++)
	{
		p[c].at = (double)test_part() * (c ? map->high : map->wide) - 8.0;
		p[c].across = 2.0 * steps * test_part() - steps;
		p[c].down = 2.0 * steps * test_part() - steps;
	}
	p[2].at = test_part() * 16777215.0;
	p[2].across = (test_part() * 16777215.0 - p[2].at) / (TEST_WIDTH + TEST_HEIGHT);
	p[2].down = p[2].across * test_part();
	p[3].at = 1.0;
	p[3].across = test_next(2) ? 0.0 : (double)test_part() / TEST_WIDTH;
	p[3].down = test_next(2) ? 0.0 : (double)test_part() / TEST_HEIGHT;
}

/* a program that gives one stage's answer for the color and one's for the
   alpha */
static void test_program(struct port_pixel_state *pixel, unsigned modes, unsigned color_stage, unsigned alpha)
{
	unsigned stage;
	memset(pixel, 0, sizeof(*pixel));
	pixel->on = pixel->program = 1;
	pixel->definition.PSTextureModes = modes;
	pixel->definition.PSCombinerCount = 1;
	pixel->definition.PSFinalCombinerInputsABCD = PORT_REG_T0 + color_stage;
	pixel->definition.PSFinalCombinerInputsEFG = (0x10u | (PORT_REG_T0 + alpha)) << 8;
	pixel->counts = &port_pixel_counts;
	for (stage = 0; stage < 3; stage++)
	{
		pixel->texture_modes[stage] = (modes >> (5 * stage)) & 31;
		port_sampler_setup(stage, &pixel->samplers[stage], 0);
	}
}

/* Makes the map the draw's own depth buffer, with a random depth test, and
   returns the map's size in bytes. PHYSICAL is the map's address for the
   device. The draw is waited for as any other, and main then adds these bytes
   to the checksum. */
static size_t test_own_depth(struct port_pixel_state *pixel, struct test_map const *map, DWORD physical)
{
	pixel->depth = D3DZB_USEW;
	pixel->depth_function = TEST_CMP_LESS + test_next(7);
	pixel->writes_depth = test_next(3) == 0;
	pixel->depth_bits = map->memory;
	pixel->depth_physical = physical;
	pixel->depth_pitch = map->pitch;
	pixel->depth_width = map->wide;
	pixel->depth_height = map->high;
	pixel->depth_near_test = -1.0f;
	pixel->depth_far = 16777215.0f;
	return (size_t)map->pitch * map->high;
}

/* What a wild draw does out of the ordinary, one of eight at random. Every
   other draw is TEST_ORDINARY. The two TEST_OWN_DEPTH values do the same: they
   use the first map as the draw's own depth buffer if it is stored in rows. */
enum test_map_case
{
	TEST_ORDINARY, TEST_ZERO_DIVISOR, TEST_DIVISOR_CROSSES_ZERO, TEST_HUGE_COORDINATES,
	TEST_NAN, TEST_INFINITY, TEST_OWN_DEPTH, TEST_OWN_DEPTH_AGAIN, TEST_MAP_CASES
};

/* Set the corner coordinates, including any extreme values selected for this draw. */
static void test_corners(struct port_triangle t[2], struct test_map const maps[3], enum test_map_case variant)
{
	unsigned k, stage, c;
	test_whole_target(t, TEST_WIDTH, TEST_HEIGHT);
	for (k = 0; k < 6; k++)
	{
		struct port_triangle *own = &t[k / 3];
		unsigned const i = k % 3;
		own->z[i] = 8000000.0f + 600000.0f * (float)k;
		for (stage = 0; stage < 3; stage++)
		{
			struct test_map const *map = &maps[stage];
			float *to = own->texture[i][stage];
			for (c = 0; c < 4; c++)
				to[c] = (float)(test_plane_at(&map->place[c], own->x[i], own->y[i]) /
					(map->swizzled && c < 2 ? c ? map->high : map->wide : 1u));
			if (variant == TEST_HUGE_COORDINATES && i == 1)
				to[stage & 1] = 1e30f;
			if (variant == TEST_NAN && k / 3)
				to[stage] = __builtin_nanf("");
			if (variant == TEST_INFINITY && i == 2)
				to[stage] = stage & 1 ? -__builtin_inff() : __builtin_inff();
		}
	}
}

/* Computes the expected pixel from the color and alpha maps.
   Returns zero if a sample, comparison or rounding decision is too
   close to a boundary to check. In that case ignore *EXPECTED.
   Otherwise *EXPECTED holds the packed pixel and the return value
   contains the flags described in test_draw.known. */
static BYTE test_expected(struct test_map const *of[2], double x, double y, DWORD *expected)
{
	double answer[2][4], parts[4];
	int border = 0;
	unsigned c, i;
	for (c = 0; c < 2; c++)
	{
		double at[4];
		for (i = 0; i < 4; i++)
			at[i] = test_plane_at(&of[c]->place[i], x, y);
		if (!test_read(of[c], at[0] / at[3], at[1] / at[3], at[2] / at[3], answer[c], &border))
			return 0;
	}
	parts[0] = answer[1][3];
	for (c = 0; c < 3; c++)
		parts[1 + c] = answer[0][c];
	for (c = 0; c < 4; c++)
	{
		double number = parts[c] * 255.0 + 0.5;
		*expected = *expected << 8 | (DWORD)number;
		/* too near a step of the target's to say */
		if (fabs(number - floor(number + 0.5)) < 0.02 && parts[c] > 0.0 && parts[c] < 1.0)
			return 0;
	}
	return (BYTE)(1 | (parts[1] > 0.0 && parts[1] < 1.0) << 1 | border << 2);
}

static void test_one(struct test_draw *d)
{
	static struct port_pixel_state pixel;
	static struct port_triangle triangles[2];
	static struct D3DPixelContainer textures[3];
	struct test_map maps[3];
	struct port_target target = test_target_of(d->target, TEST_WIDTH, TEST_HEIGHT);
	unsigned stage, k, modes = 0, color_stage = test_next(3), alpha = test_next(3);
	enum test_map_case const variant = d->wild ? (enum test_map_case)test_next(TEST_MAP_CASES) : TEST_ORDINARY;
	int const beside = test_next(3) != 0;
	DWORD function = test_next(8) ? TEST_CMP_LESS + test_next(6) : test_next(2) ? TEST_CMP_NEVER : D3DCMP_ALWAYS;
	struct test_map const *of[2] = { &maps[color_stage], &maps[alpha] };
	port_pixel_kept_moved();
	memset(D3D__TextureState, 0, sizeof(D3D__TextureState));
	D3D__RenderState[D3DRS_SHADOWFUNC] = function;
	for (stage = 0; stage < 3; stage++)
	{
		struct test_map *map = &maps[stage];
		double const steps = test_next(3) ? 0.45 : 1.6;
		map->function = function;
		map->memory = test_memory + (size_t)(d - test_draws) * TEST_ROOM + (size_t)stage * TEST_MAP;
		test_random_map(map, beside);
		test_give(map, stage, &textures[stage], d->wild);
		modes |= (test_next(4) ? 2u : 1u) << (5 * stage);
		test_random_places(map, steps);
	}
	if (variant == TEST_ZERO_DIVISOR)
		memset(&maps[0].place[3], 0, sizeof(maps[0].place[3]));
	else if (variant == TEST_DIVISOR_CROSSES_ZERO)
		maps[1].place[3] = (struct test_plane){ -0.5, 1.0 / TEST_WIDTH, 0.0 };
	test_program(&pixel, modes, color_stage, alpha);
	d->depth = variant >= TEST_OWN_DEPTH && !maps[0].swizzled ? test_own_depth(&pixel, &maps[0], textures[0].Data) : 0;
	test_corners(triangles, maps, variant);
	for (k = 0; k < TEST_WIDTH * TEST_HEIGHT; k++)
	{
		d->expected[k] = 0;
		d->known[k] = d->wild ? 0 : test_expected(of, k % TEST_WIDTH + 0.5, k / TEST_WIDTH + 0.5, &d->expected[k]);
		d->target[k] = ~d->expected[k];
	}
	port_raster(&target, triangles, 2, 0, 0, TEST_WIDTH, TEST_HEIGHT, 0xffffffffu, &pixel);
	/* Set another compare at once. A draw still in the queue must keep its own. */
	D3D__RenderState[D3DRS_SHADOWFUNC] = TEST_CMP_NEVER + test_next(8);
}

int main(int argc, char **argv)
{
	unsigned draws = test_count_of(argc, argv, 300), n, k, told = 0;
	unsigned long long pixels = 0, passed = 0, partly = 0, border = 0, wrong = 0, sum = TEST_SUM;
	for (n = 0; n < draws; n++)
	{
		unsigned slot = n % TEST_WAITING, i;
		test_draws[slot].wild = n % 4 == 3;
		test_one(&test_draws[slot]);
		if (slot != TEST_WAITING - 1 && n + 1 != draws)
			continue;
		port_raster_finish();
		for (i = 0; i <= slot; i++)
		{
			struct test_draw const *d = &test_draws[i];
			unsigned bad = 0;
			for (k = 0; k < TEST_WIDTH * TEST_HEIGHT; k++)
			{
				sum = test_sum(sum, d->target[k]);
				if (!d->known[k])
				{
					passed += !d->wild;
					continue;
				}
				pixels++;
				partly += d->known[k] >> 1 & 1;
				border += d->known[k] >> 2 & 1;
				if (d->target[k] != d->expected[k] && !bad++ && told++ < 8)
					fprintf(stderr, "shadow_maps: draw %u: pixel %u, %u is %08lx, not %08lx\n", n - slot + i, k % TEST_WIDTH,
						k / TEST_WIDTH, (unsigned long)d->target[k], (unsigned long)d->expected[k]);
			}
			for (k = 0; k < d->depth; k++)
				sum = test_sum(sum, test_memory[i * TEST_ROOM + k]);
			wrong += bad;
		}
	}
	printf("shadow_maps: %u draws, %llu pixels, %llu passed over, %llu of them partly lit, %llu past an edge with a border, "
		"%llu wrong, %lu reads, checksum %llu\n", draws, pixels, passed, partly, border, wrong,
		port_pixel_counts.shadow_lookups, sum);
	return wrong != 0;
}
