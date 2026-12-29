/* port/speed/host/row_reads_test.c: the pixel stage's shorter ways for a draw
   whose reads are simple (graphics_wide.c, graphics_raster.c), a host C test
   of port/speed/test.py's. It takes graphics_wide.c in whole so the test can
   change its settings.

   Start at main for the two runs and their comparison. test_draw builds
   either a rectangular pass or a set of random triangles.

   - A pass whose stages step a texel a pixel reads each texture straight from
     its row (port_wide8_even_begin).
   - A pass that steps another power of two, from an eighth of a texel to
     eight, filters each row of a texture between neighboring columns once and
     keeps the result for the rows of pixels that need it (PORT_W(even_fill)).
   - So does a pass that steps anything else, or begins off the grid of 1/256
     of a texel: its places are the longer way's, a column and a row at a time
     (PORT_W(even_give)).
   - A pass that moves a picture's place by a texel of another (modes 17 and 9)
     reads its other pictures by rows (PORT_W(even_moved)).
   - On the plain wide path, a stage with a swizzled or compressed texture
     can be a constant if all its levels are cached and have the same color
     throughout (port_plan_alike_of).
   - A coordinate past 2^23 texels is read with the others of its span, not by
     itself (port_wide8_flat_level).

   Random draws of two kinds, each made twice on the same memory: first the way
   that takes four pixels at most, whose reads are each pixel's own, then the
   way the settings ask for. A pass is a rectangle on whole pixels. It starts
   with one to four stages that each read a texture (32-bit texels in rows, or in the
   swizzled order; greys; compressed blocks; some of one colour, some of one
   colour but for a texel or for a level) at a place a texel a pixel or another
   power of two further, begun anywhere on a grid of 1/256 or off it, or any
   other step. The other kind is a few triangles weighed through 1/w or not,
   whose coordinates may lie millions of texels away or be NaN; some reach a
   few columns into the picture from far outside. One draw
   in four has a depth test, over a buffer that can hide blocks of it, and may
   write the depth. Half of the new passes other than glow have a moved read.
   Stage 1 takes a dot product alone. Stage 2 reads a texture even if the pass
   starts with fewer than three stages. These passes use random mappings,
   coordinates that are the same all over or change along the pass, and now and
   then one that is NaN, so its groups go the longer way. Now and then a
   texture's bytes change between two draws, with the wait the device makes;
   and now and then the draw before is made again over new bytes, as the game
   makes its glow when enabled, or over the same ones a little to the side.
   Both ways must give each pixel the same color and depth words.

   Prints "row_reads: <draws> draws, <passes> passes read by rows, <scaled> of
   them larger or smaller, <given> of them off the grid, <moved> with a moved
   read, <alike> with a stage of one colour, <far> with places past 2^23,
   <pixels> pixels written, <wrong> wrong". The off-grid count includes
   passes read by rows that use the longer way to find texture coordinates,
   including passes whose step is not a power of two. The far count includes draws
   with a NaN or infinite coordinate from test_go_far. The pixel count
   includes only pixels whose final color differs from the starting color.

   Argument 1: how many draws; 2: which of the test's random sequences they come
   from (0, 1, ...). */

#include "test_twice.h"

#define TEST_TEXTURES 28
#define TEST_ROOM (200u * 100u * 4u)

static BYTE __attribute__((aligned(64))) test_bytes[TEST_TEXTURES][TEST_ROOM];
static struct port_sampler test_textures[TEST_TEXTURES];
static int test_glow;  /* the draw to make is like the game's glow: a low pass (4 to 15 rows high), a quarter of a texel a pixel, from 32-bit rows */
static int test_far;   /* test_go_far sets a corner's coordinate past 2^23 texels or to a nonfinite value */
static int test_moved; /* stage 2's place comes from a texel of stage 0's */

/* a texture's bytes: 0 random, 1 a repeated pattern, 2 the same but for a byte, 3 but for the last level */
static void test_fill(unsigned which, unsigned way)
{
	struct port_sampler const *s = &test_textures[which];
	struct port_sampler_level const *last = &s->mips[s->mip_levels - 1];
	unsigned step = s->bytes ? s->bytes : 16, i, past = last->offset + last->size;
	for (i = 0; i < past; i++)
		test_bytes[which][i] = way && i >= step ? test_bytes[which][i - step] : (BYTE)test_next(256);
	if (way == 2)
		test_bytes[which][test_next(past)] ^= 1u << test_next(8);
	else if (way == 3)
		for (i = last->offset; i < past; i++)
			test_bytes[which][i] ^= 0x10;
}

/* Returns the WAY in which test_fill fills texture WHICH. The first half of the textures get random bytes. The rest cycle
   through the three repeating patterns. */
static inline __attribute__((always_inline)) unsigned test_fill_pattern(unsigned which)
{
	return which < TEST_TEXTURES / 2 ? 0 : 1 + which % 3;
}

static void test_texture(unsigned which)
{
	static int const kinds[] = { PORT_TEXEL_ARGB8888, PORT_TEXEL_XRGB8888, PORT_TEXEL_ARGB8888, PORT_TEXEL_XRGB8888,
		PORT_TEXEL_Y8, PORT_TEXEL_DXT1, PORT_TEXEL_DXT5 };
	struct port_sampler *s = &test_textures[which];
	unsigned kind = which % 7, blocks = kind >= 5;
	memset(s, 0, sizeof(*s));
	s->on = 1;
	s->kind = kinds[kind];
	s->bits = test_bytes[which];
	s->linear = kind < 2;
	s->swizzled = !blocks && !s->linear;
	s->bytes = blocks ? 0 : s->kind == PORT_TEXEL_Y8 ? 1 : 4;
	s->width = s->linear ? 40 + test_next(160) : 4u << test_next(5);
	s->height = s->linear ? 20 + test_next(80) : 4u << test_next(5);
	s->depth = 1;
	s->mip_levels = s->linear ? 1 : 1 + test_next(3);
	test_levels_in_memory(s, blocks ? s->kind == PORT_TEXEL_DXT1 ? 8 : 16 : s->bytes);
	test_fill(which, test_fill_pattern(which));
}

/* Changes the draw so stage 2 reads a texture at coordinates calculated
   from stage 0's texel. Stages 1 and 2 each take a dot product of that
   texel with their own coordinates. Stage 1 saves the first result
   (mode 17). Stage 2 uses both results as its coordinates (mode 9). */
static void test_move(void)
{
	enum { TEST_MODE_DOT_PRODUCT = 17, TEST_MODE_DOT_LOOKUP = 9 };
	static float const extreme_values[] = { 1.0e9f, -3.0e12f };
	unsigned stage, part, k, i;
	int const use_extreme_coordinate = test_next(8) == 0;
	unsigned const affected_stage = 1 + test_next(2), affected_component = test_next(3);
	struct port_sampler *s = &test_pixel.samplers[2];
	test_pixel.texture_modes[0] = PORT_MODE_FLAT;
	test_pixel.texture_modes[1] = TEST_MODE_DOT_PRODUCT;
	test_pixel.texture_modes[2] = TEST_MODE_DOT_LOOKUP;
	test_pixel.samplers[1].on = test_next(2);
	if (!s->on || test_next(2))
		*s = test_textures[test_next(TEST_TEXTURES)];
	s->address_u = s->address_v = test_next(2) ? D3DTADDRESS_CLAMP : D3DTADDRESS_WRAP;
	s->address_w = D3DTADDRESS_WRAP;
	if (test_next(4))
	{
		s->mag_filter = s->min_filter = D3DTEXF_LINEAR;
		s->mip_reads = 0;
		s->mip_filter = D3DTEXF_NONE;
	}
	for (stage = 1; stage < 3; stage++)
	{
		float unit = !s->linear ? 1.0f : stage == 1 ? (float)s->width : (float)s->height;
		test_pixel.input_textures[stage] = 0;
		test_pixel.dot_mappings[stage] = stage == 2 && test_next(4) ? test_pixel.dot_mappings[1] : test_next(6);
		for (part = 0; part < 3; part++)
		{
			float base = unit * (2.0f * test_part() - 1.0f), along = test_next(2) ? unit * 0.02f * test_part() : 0.0f,
				down = test_next(2) ? unit * 0.02f * test_part() : 0.0f;
			int const extreme = use_extreme_coordinate && stage == affected_stage && part == affected_component;
			for (k = 0; k < test_count; k++)
				for (i = 0; i < 3; i++)
				{
					float *coordinate = &test_triangles[k].texture[i][stage][part];
					if (extreme)
						*coordinate = test_next(3) ? extreme_values[test_next(2)] : __builtin_nanf("");
					else
						*coordinate = base + along * test_triangles[k].x[i] + down * test_triangles[k].y[i];
				}
		}
	}
	test_moved = 1;
}

/* a pass: where its rectangle lies, each stage's place at the first corner, in
   texels, and how far a pixel takes it */
struct test_pass
{
	int straight;                /* every stage steps a power of two, and usually begins on the grid */
	int scaled;                  /* the steps of a straight pass: any of those (else one) */
	float both;                  /* the step most of its stages take */
	unsigned one;                /* the texture most of its stages read, or ~0 */
	float x0, y0, x1, y1;
	float from[4][2], step[4][2];
};
static float const test_powers[] = { 0.25f, 0.25f, 0.5f, 4.0f, 0.125f, 2.0f, 8.0f, 1.0f };

static void test_random_depth(void)
{
	test_pixel.depth = D3DZB_USEW;
	test_pixel.depth_function = TEST_CMP_LESS + test_next(7);
	test_pixel.writes_depth = test_next(2);
	test_near_and_far(&test_pixel);
}

/* stage STAGE of the draw: any texture, address modes and filters, and where a
   pass would read */
static void test_random_stage(struct test_pass *pass, unsigned stage)
{
	enum { clamp_and_wrap = 6 };
	static DWORD const address[] = {
		D3DTADDRESS_CLAMP, D3DTADDRESS_CLAMP, D3DTADDRESS_CLAMP,
		D3DTADDRESS_WRAP, D3DTADDRESS_WRAP, D3DTADDRESS_WRAP,
		TEST_ADDRESS_MIRROR, D3DTADDRESS_BORDER };
	static float const taps[] = { 0.0f, 0.0f, 0.5f, -0.5f, 1.0f, -1.0f, 2.0f, -3.0f };
	struct port_sampler *s = &test_pixel.samplers[stage];
	int const straight = pass->straight;
	unsigned const choices = straight ? clamp_and_wrap : sizeof(address) / sizeof(address[0]);
	unsigned part;
	*s = test_textures[pass->one != ~0u && (test_glow || test_next(4)) ? pass->one : test_next(TEST_TEXTURES)];
	s->address_u = address[test_next(choices)];
	s->address_v = address[test_next(choices)];
	s->address_w = D3DTADDRESS_WRAP;
	s->border = test_next(0x10000) * 0x10001u;
	/* Favour linear magnification for row reads. */
	test_set_filters(s, test_next(4) ? D3DTEXF_LINEAR : D3DTEXF_POINT);
	test_pixel.texture_modes[stage] = PORT_MODE_FLAT;
	for (part = 0; part < 2; part++)
	{
		float *from = &pass->from[stage][part];
		if (straight && pass->scaled)
			pass->step[stage][part] = test_glow || test_next(8) ? pass->both : test_powers[test_next(8)];
		else if (straight || test_next(2))
			pass->step[stage][part] = 1.0f;
		else
			pass->step[stage][part] = 0.25f + 2.0f * test_part();
		*from = (float)test_next(8);
		if (test_next(2))
			*from += taps[test_next(8)];
		else if (straight || test_next(2))
			*from += (float)test_next(512) / 256.0f;
		else
			*from += test_part();
		/* (just before a texel: some steps further on it rounds to it) */
		if (!test_glow && test_next(8) == 0)
			*from = (float)(1 + test_next(3)) - (test_next(2) ? 0.5f : 0.0f) - 1.0f / 4194304.0f;
	}
}

/* moves a triangle so that it reaches a few columns into the picture's left side from far outside. The part of its box
   inside the picture is narrow, though PORT_W(near) in graphics_raster_lanes.h cannot guarantee that
   its edge values fit in 32 bits. */
static void test_reach_in(struct port_triangle *t)
{
	float const row = TEST_HEIGHT * test_part();
	t->x[0] = 1.0f + 7.0f * test_part();
	t->y[0] = row;
	t->x[1] = -100.0f - 900.0f * test_part();
	t->y[1] = row - 800.0f * test_part();
	t->x[2] = -100.0f - 900.0f * test_part();
	t->y[2] = row + 800.0f * test_part();
}

/* the triangles: a pass's rectangle, or any six WEIGHED through 1/w or not;
   W is the distance where they are not */
static void test_random_triangles(struct test_pass const *pass, int is_pass, unsigned stages, int weighed, float w)
{
	unsigned k, i, stage, part;
	test_count = is_pass ? 2 : TEST_TRIANGLES;
	for (k = 0; k < test_count; k++)
	{
		struct port_triangle *t = &test_triangles[k];
		float ox = TEST_WIDTH * test_part(), oy = TEST_HEIGHT * test_part(), size = 10.0f + 150.0f * test_part();
		for (i = 0; i < 3; i++)
		{
			int right = k ? i == 1 : i != 0, low = k ? i != 0 : i == 2;
			t->x[i] = is_pass ? right ? pass->x1 : pass->x0 : ox + size * (test_part() - 0.5f);
			t->y[i] = is_pass ? low ? pass->y1 : pass->y0 : oy + size * (test_part() - 0.5f);
			t->w[i] = weighed ? 100.0f + 1000.0f * test_part() : w;
			t->z[i] = 1000.0f;
			t->fog[i] = 1.0f;
			for (part = 0; part < 4; part++)
				t->color[i][part] = test_part();
			for (stage = 0; stage < stages; stage++)
			{
				struct port_sampler const *s = &test_pixel.samplers[stage];
				float const *from = pass->from[stage], *step = pass->step[stage];
				float *at = t->texture[i][stage], wide = s->linear ? 1.0f : (float)s->width, high = s->linear ? 1.0f : (float)s->height;
				at[0] = (is_pass ? from[0] + step[0] * (t->x[i] - pass->x0) : 100.0f * (test_part() - 0.3f)) / wide;
				at[1] = (is_pass ? from[1] + step[1] * (t->y[i] - pass->y0) : 100.0f * (test_part() - 0.3f)) / high;
				at[3] = 1.0f;
			}
		}
		if (!is_pass && test_next(6) == 0)
			test_reach_in(t);
	}
}

/* one stage's places far away or not finite, at every corner or at one
   of each triangle */
static void test_go_far(unsigned stages)
{
	static float const far[] = { 1.2e7f, 2.0e7f, -3.0e7f, 2.0e9f, 5.0e9f, -1.0e12f, 1.0e30f };
	unsigned at = test_next(4), part_of = test_next(2), k, i, stage;
	float odd = test_next(3) ? far[test_next(7)] : test_next(2) ? __builtin_nanf("") : __builtin_inff();
	stage = test_next(stages);
	for (k = 0; k < test_count; k++)
		for (i = 0; i < 3; i++)
			if (at == 3 || at == i)
				test_triangles[k].texture[i][stage][part_of] = odd * (1.0f + test_part());
	test_far = 1;
}

static void test_draw(void)
{
	struct test_pass pass;
	unsigned stages, stage;
	int is_pass, weighed;
	float w;
	pass.scaled = (int)test_next(2);
	pass.both = test_powers[test_next(8)];
	stages = 1 + test_next(4);
	is_pass = test_next(4) != 0;
	pass.one = test_next(3) ? test_next(TEST_TEXTURES) : ~0u;
	weighed = !is_pass && test_next(2);
	pass.x0 = 8.0f * (float)test_next(3);
	pass.y0 = (float)test_next(9);
	pass.x1 = TEST_WIDTH - (float)test_next(40);
	pass.y1 = TEST_HEIGHT - (float)test_next(9);
	w = 100.0f + 1000.0f * test_part();
	pass.straight = is_pass && test_next(4);
	if (pass.straight && test_next(2))
		pass.x1 = pass.x0 + (test_next(2) ? 128.0f : 144.0f);
	/* (A glow draw is a low pass, one few rows high: made again, it reads the rows it read last. Textures 0 and 7 are both
	   test_texture's first kind, 32-bit texels with alpha in rows.) */
	if (test_glow)
	{
		is_pass = pass.straight = pass.scaled = 1;
		weighed = 0;
		pass.both = 0.25f;
		pass.one = 7 * test_next(2);
		pass.x0 = pass.y0 = 0.0f;
		pass.x1 = 144.0f;
	}
	if (test_glow || (pass.straight && pass.scaled && test_next(2)))
		pass.y1 = pass.y0 + 4.0f + (float)test_next(12);
	test_begin_draw();
	test_far = test_moved = 0;
	test_weighing_program(0);
	if (test_next(4) == 0)
		test_random_depth();
	if (test_next(3) == 0)
		test_blend_by_alpha(&test_pixel);
	for (stage = 0; stage < stages; stage++)
		test_random_stage(&pass, stage);
	test_random_triangles(&pass, is_pass, stages, weighed, w);
	if (is_pass && !test_glow && test_next(2))
		test_move();
	if (!is_pass && test_next(3) == 0)
		test_go_far(stages);
}

/* Changes the last draw a little so that it can be made again, and returns 1. Either stage 0 reads 1.5 texels further
   along, or its texture gets new bytes. Returns 0 where a new draw is due: at draw 0, at a glow draw (every 16th), and
   where stage 0's texture does not lie in rows. Otherwise the five draws after a glow draw always repeat, and later ones
   one time in two. */
static inline __attribute__((always_inline)) int test_repeat_draw(unsigned d)
{
	unsigned k, i;
	if (!d || test_glow || !test_pixel.samplers[0].linear || (d % 16 >= 6 && test_next(2)))
		return 0;
	if (test_next(4) == 0)
	{
		for (k = 0; k < test_count; k++)
			for (i = 0; i < 3; i++)
				test_triangles[k].texture[i][0][0] += 1.5f;
	}
	else
	{
		for (k = 0; k < TEST_TEXTURES; k++)
			if (test_textures[k].bits == test_pixel.samplers[0].bits)
				test_fill(k, test_fill_pattern(k));
	}
	return 1;
}

/* Set the initial colors and alternating blocks of near and far depth for both runs. */
static inline __attribute__((always_inline)) void test_prepare_buffers(unsigned d)
{
	unsigned k;
	for (k = 0; k < TEST_WORDS; k++)
	{
		test_before[k] = (DWORD)(k * 2654435761u + d * 40503u);
		/* (the triangles' z is 1000, but the depth test goes by w) */
		test_depth_before[k] = (DWORD)((k % TEST_WIDTH / 24 + k / TEST_WIDTH / 8 + d) % 3 ? 1200 : 900) << 8 | (k & 255);
	}
}

/* Return the most recent pooled plan, or the immediate plan if the pool has seen no draws. */
static inline __attribute__((always_inline)) struct port_pixel_plan const *test_latest_plan(void)
{
	struct port_pixel_plan const *plan = &port_plan;
	unsigned long last = 0;
	unsigned k;
	for (k = 0; k < PORT_PLAN_POOL; k++)
		if (port_plan_pool[k].draws > last)
		{
			plan = &port_plan_pool[k];
			last = plan->draws;
		}
	return plan;
}

struct test_row_counts
{
	unsigned long passes, scaled, given, moved;
};

/* Count each kind of row read once per draw and return whether any band read by rows. */
static inline __attribute__((always_inline)) int test_count_row_reads(struct test_row_counts *counts)
{
	int rows = 0, scaled_on_grid = 0, off_grid = 0, moved = 0;
#if PORT_WIDE_EIGHT
	unsigned k;
	for (k = 0; k < PORT_PLAN_BANDS; k++)
	{
		struct port_wide_even const *band = &port_wide_evens[k];
		if (band->row < 0)
			continue;
		rows = 1;
		scaled_on_grid |= band->scaled && !band->given;
		off_grid |= band->given != 0;
		moved |= band->moved != 0;
	}
#endif
	counts->passes += rows;
	counts->scaled += scaled_on_grid;
	counts->given += off_grid;
	counts->moved += moved;
	return rows;
}

int main(int argc, char **argv)
{
	unsigned draws = test_count_of(argc, argv, 2000), d, k;
	int const exact = port_wide_exact;
	struct test_row_counts counts = { 0 };
	unsigned long alike = 0, far = 0, wrong = 0, written = 0;
	test_other_row(argc, argv);
	for (k = 0; k < TEST_TEXTURES; k++)
		test_texture(k);
	for (d = 0; d < draws; d++)
	{
		unsigned long bad = 0;
		struct port_pixel_plan const *plan;
		int rows, repeat;
		if (test_next(20) == 0)
			test_fill(test_next(TEST_TEXTURES), test_next(4));
		test_glow = d % 16 == 0;
		repeat = test_repeat_draw(d);
		port_pixel_kept_moved();
		if (!repeat)
			test_draw();
		test_prepare_buffers(d);

		port_wide_exact = 0;   /* (no texture reads side by side) */
		test_make();
		test_keep_first();
		port_wide_exact = exact;
#if PORT_WIDE_EIGHT
		for (k = 0; k < PORT_PLAN_BANDS; k++)
			port_wide_evens[k].row = -1;
#endif
		test_make();

		rows = test_count_row_reads(&counts);
		plan = test_latest_plan();
		alike += plan->alike != 0;
		far += test_far;
		/* Count a pixel once even if both its color and its depth differ.
		   The diagnostic calls this count "words". */
		for (k = 0; k < TEST_WORDS; k++)
		{
			bad += test_target[k] != test_first[k] || test_depth[k] != test_depth_first[k];
			written += test_target[k] != test_before[k];
		}
		if (bad && wrong++ < 8)
			fprintf(stderr, "row_reads: draw %u: %lu words of %u wrong (rows %d, a moved read %d, one colour %x, far %d, %u triangles)\n",
				d, bad, TEST_WORDS, rows, test_moved, plan->alike, test_far, test_count);
	}
	printf("row_reads: %u draws, %lu passes read by rows, %lu of them larger or smaller, %lu of them off the grid, %lu with a moved read, "
		"%lu with a stage of one colour, %lu with places past 2^23, %lu pixels written, %lu wrong\n", d, counts.passes,
		counts.scaled, counts.given, counts.moved, alike, far, written, wrong);
	return wrong != 0;
}
