/* port/speed/host/several_reads_test.c: a host C test of port/speed/test.py's
   for two things in the software path. One is a texture read several times
   along a pixel's longer side (graphics_samplers.c, "the anisotropic
   filter"). The other is the alpha kill of a stage of texture mode 6
   (PORT_MODE_BUMP): it leaves out a pixel whose texel has an alpha of 0.
   Mode 6 moves a stage's read by an earlier stage's texel. Here nothing
   moves it.

   Start at test_one to see how the test sets up a draw. In main, the test
   checks its pixels against test_color for the filter or test_nearest
   for the alpha kill.

   Each draw covers the target with two triangles or a mesh of small ones, on a
   plane seen at a slant or straight on. The textures have random colors and
   all their levels except in mode 6, which uses only level 0.
   A pixel gives one stage's texel, or the product of two
   stages' texels with the first stage's alpha. A stage asks for up to four
   reads, for two, or for one. The expected color is worked out here from the
   rule alone, in double precision, with this file's own texel reads. Each
   channel may differ by at most 1 on a scale of 0 to 255. The test skips and
   counts pixels near a change in the number of reads or in which side is
   longer.

   Every seventh draw is for the alpha kill instead: one stage of mode 6 that
   is not moved, whose texels' alpha is 0 or not, with the kill on or off.
   With it on, a pixel of alpha 0 must be left as it was. Here the test skips
   and counts pixels near a texel edge.

   Prints "several_reads: <draws> draws, <pixels> pixels, <passed> passed over,
   <several> of several reads, <killed> left out, <wrong> wrong, sum <a
   checksum of every pixel>". */

#include <math.h>
#include <stdio.h>

#include "../../graphics/graphics_plan.h"
#include "test_random.h"
#include "test_target.h"

#define TEST_ROOM 0x20000u           /* a texture's, a chain of levels */
#define TEST_WAITING 8               /* the draws between two waits */
#define TEST_MEMORY (TEST_WAITING * 2 * TEST_ROOM)
#include "test_video_memory.h"

/* Format holds the level count and the base-two exponents of the dimensions. */
enum { TEST_LEVELS_SHIFT = 16, TEST_WIDTH_SHIFT = 20, TEST_HEIGHT_SHIFT = 24, TEST_FIELD_MASK = 15 };

int port_container_level(struct D3DPixelContainer const *container, DWORD face, UINT level, struct port_level *out)
{
	DWORD const across = (container->Format >> TEST_WIDTH_SHIFT) & TEST_FIELD_MASK;
	DWORD const down = (container->Format >> TEST_HEIGHT_SHIFT) & TEST_FIELD_MASK;
	DWORD i;
	DWORD offset = 0, width = 0, height = 0;
	if (face || level >= ((container->Format >> TEST_LEVELS_SHIFT) & TEST_FIELD_MASK))
		return 0;
	for (i = 0; i <= level; i++)
	{
		offset += width * height * 4;
		width = i < across ? 1u << (across - i) : 1;
		height = i < down ? 1u << (down - i) : 1;
	}
	memset(out, 0, sizeof(*out));
	out->width = width;
	out->height = height;
	out->depth = 1;
	out->pitch = width * 4;
	out->offset = offset;
	out->slice = out->size = width * height * 4;
	return 1;
}

#define TEST_WIDTH 96
#define TEST_HEIGHT 64
#define TEST_MIN_STEP 4
#define TEST_MESH_COLUMNS ((TEST_WIDTH + TEST_MIN_STEP - 1) / TEST_MIN_STEP)
#define TEST_MESH_ROWS ((TEST_HEIGHT + TEST_MIN_STEP - 1) / TEST_MIN_STEP)
#define TEST_NEAR 0.002
#define TEST_BEFORE 0x40302010u      /* what a pixel holds before its draw */

enum test_filter_mode { TEST_FILTERED, TEST_MODE_6_KEEP, TEST_MODE_6_KILL };
enum { TEST_ANISOTROPIC = 3, TEST_ALPHA_KILL_ENABLE = 4 };

struct test_stage
{
	BYTE const *memory;
	unsigned across, down, most;       /* the size's bits; the most reads */
	struct test_plane place[2];        /* u and v in texels, divided by w */
	double bias;
};
struct test_draw
{
	DWORD target[TEST_WIDTH * TEST_HEIGHT];
	enum test_filter_mode mode;
	int stages;
	struct test_plane q;               /* 1/w */
	struct test_stage stage[2];
};
static struct test_draw test_draws[TEST_WAITING];
static struct D3DPixelContainer test_textures[TEST_WAITING][2];

static void test_texel(struct test_stage const *s, unsigned level, double column, double row, double weight, double out[4])
{
	unsigned across = s->across > level ? s->across - level : 0, down = s->down > level ? s->down - level : 0, i;
	size_t offset = 0;
	BYTE const *p;
	for (i = 0; i < level; i++)
		offset += (size_t)4 << ((s->across > i ? s->across - i : 0) + (s->down > i ? s->down - i : 0));
	p = s->memory + offset + 4 * test_swizzled((unsigned)(long)column & ((1u << across) - 1),
		(unsigned)(long)row & ((1u << down) - 1), across, down);
	out[0] += weight * p[2];
	out[1] += weight * p[1];
	out[2] += weight * p[0];
	out[3] += weight * p[3];
}

/* one read at a place in level 0's texels: four texels of a level, or of two */
static void test_read(struct test_stage const *s, double u, double v, double level, double weight, double out[4])
{
	unsigned low = (unsigned)level, last = s->across > s->down ? s->across : s->down, step;
	double part = level - low;
	for (step = 0; step < 2; step++)
	{
		unsigned at = low + step > last ? last : low + step;
		double x = u / (double)(1u << s->across) * (double)(1u << (s->across > at ? s->across - at : 0)) - 0.5;
		double y = v / (double)(1u << s->down) * (double)(1u << (s->down > at ? s->down - at : 0)) - 0.5;
		double a = x - floor(x), b = y - floor(y), w = weight * (step ? part : 1.0 - part);
		test_texel(s, at, floor(x), floor(y), w * (1.0 - a) * (1.0 - b), out);
		test_texel(s, at, floor(x) + 1.0, floor(y), w * a * (1.0 - b), out);
		test_texel(s, at, floor(x), floor(y) + 1.0, w * (1.0 - a) * b, out);
		test_texel(s, at, floor(x) + 1.0, floor(y) + 1.0, w * a * b, out);
	}
}

/* a stage's color at a pixel, 0 to 255 a part; the number of its reads,
   or 0 near a change of count or of longer side */
static unsigned test_color(struct test_draw const *d, struct test_stage const *s, double x, double y, double out[4])
{
	double q = test_plane_at(&d->q, x, y), at[2], across[2], down[2], longer, shorter, level;
	double const *along;
	unsigned reads = 1, last = s->across > s->down ? s->across : s->down, i;
	int c;
	for (c = 0; c < 2; c++)
	{
		at[c] = test_plane_at(&s->place[c], x, y) / q;
		across[c] = (s->place[c].across - at[c] * d->q.across) / q;
		down[c] = (s->place[c].down - at[c] * d->q.down) / q;
	}
	longer = hypot(across[0], across[1]);
	shorter = hypot(down[0], down[1]);
	along = longer > shorter ? across : down;
	if (fabs(longer / shorter - 1.0) < TEST_NEAR)
		return 0;
	if (longer < shorter)
	{
		double other = longer;
		longer = shorter;
		shorter = other;
	}
	if (s->most > 1)
	{
		double ratio = longer / shorter;
		if (fabs(longer - 1.0) < TEST_NEAR || (ratio < s->most && fabs(ratio - floor(ratio + 0.5)) < TEST_NEAR))
			return 0;
		if (longer > 1.0)
			reads = ratio > s->most ? s->most : (unsigned)ceil(ratio);
		level = log2(ratio > s->most ? longer / s->most : shorter);
	}
	else
		level = log2(longer);
	/* (the bias moves the level before it is held between the first and last) */
	level += s->bias;
	level = level < 0.0 ? 0.0 : level > last ? last : level;
	for (c = 0; c < 4; c++)
		out[c] = 0.0;
	for (i = 1; i <= reads; i++)
	{
		double part = (double)i / (reads + 1) - 0.5;
		test_read(s, at[0] + part * along[0], at[1] + part * along[1], level, 1.0 / reads, out);
	}
	return reads;
}

/* Read the nearest texel for mode 6, returning zero near a texel edge. */
static int test_nearest(struct test_draw const *d, struct test_stage const *s, double x, double y, double out[4])
{
	double q = test_plane_at(&d->q, x, y), at[2];
	int c;
	for (c = 0; c < 2; c++)
	{
		at[c] = test_plane_at(&s->place[c], x, y) / q;
		if (fabs(at[c] - floor(at[c] + 0.5)) < TEST_NEAR)
			return 0;
	}
	for (c = 0; c < 4; c++)
		out[c] = 0.0;
	test_texel(s, 0, floor(at[0]), floor(at[1]), 1.0, out);
	return 1;
}

static void test_corner(struct test_draw const *d, struct port_triangle *t, unsigned i, double x, double y, unsigned const at[2])
{
	double q = test_plane_at(&d->q, x, y);
	int k, c;
	t->x[i] = (float)x;
	t->y[i] = (float)y;
	t->w[i] = (float)(1.0 / q);
	t->fog[i] = 1.0f;
	for (k = 0; k < 4; k++)
		t->texture[i][k][3] = 1.0f;
	for (k = 0; k < d->stages; k++)
		for (c = 0; c < 2; c++)
			t->texture[i][at[k]][c] = (float)(test_plane_at(&d->stage[k].place[c], x, y) / q /
				(double)(1u << (c ? d->stage[k].down : d->stage[k].across)));
}

/* Fill DRAW_STAGE with random texels and coordinates and bind its texture to DEVICE_STAGE. */
static void test_random_stage(struct test_draw *d, unsigned draw_stage, unsigned slot, unsigned device_stage)
{
	struct test_stage *s = &d->stage[draw_stage];
	struct D3DPixelContainer *t = &test_textures[slot][draw_stage];
	DWORD *state = D3D__TextureState[device_stage];
	BYTE *memory = test_memory + (slot * 2 + draw_stage) * TEST_ROOM;
	int const mode6 = d->mode != TEST_FILTERED;
	double turn = 6.2831853 * test_part(), first = pow(2.0, 5.0 * test_part() - 1.0), second = first * pow(2.0, 6.0 * test_part() - 3.0);
	unsigned i, levels;
	float bias;
	for (i = 0; i < TEST_ROOM; i += 4)
	{
		DWORD word = test_word();
		if (mode6 && test_next(2))
			word &= 0xffffffu;
		memcpy(memory + i, &word, 4);
	}
	s->memory = memory;
	s->across = 1 + test_next(7);
	s->down = 1 + test_next(7);
	s->most = test_next(4) == 0 ? 1 : test_next(4) == 0 ? 2 : 4;
	s->bias = test_next(3) ? 0.0 : ((int)test_next(9) - 4) / 4.0;
	if (mode6)
		first = 0.9 * test_part(), second = 0.9 * test_part();
	s->place[0].across = first * cos(turn);
	s->place[1].across = first * sin(turn);
	turn += 6.2831853 * test_part();
	s->place[0].down = second * cos(turn);
	s->place[1].down = second * sin(turn);
	s->place[0].at = 100.0 * test_part() - 50.0;
	s->place[1].at = 100.0 * test_part() - 50.0;
	/* a stage at the other's own places, its texture the same size */
	if (draw_stage && test_next(2))
	{
		memcpy(s->place, d->stage[0].place, sizeof(s->place));
		s->across = d->stage[0].across;
		s->down = d->stage[0].down;
		if (test_next(2))
			s->bias = d->stage[0].bias;
	}
	levels = (s->across > s->down ? s->across : s->down) + 1;
	memset(t, 0, sizeof(*t));
	t->Data = TEST_PHYSICAL + (DWORD)(memory - test_memory);
	t->Format = D3DFMT_A8R8G8B8 << 8 | 2u << 4 | (mode6 ? 1 : levels) << TEST_LEVELS_SHIFT |
		s->across << TEST_WIDTH_SHIFT | s->down << TEST_HEIGHT_SHIFT;
	port_graphics.textures[device_stage] = (struct D3DBaseTexture *)t;
	state[D3DTSS_ADDRESSU] = state[D3DTSS_ADDRESSV] = D3DTADDRESS_WRAP;
	state[D3DTSS_MAGFILTER] = state[D3DTSS_MINFILTER] = mode6 ? D3DTEXF_POINT :
		s->most > 1 ? TEST_ANISOTROPIC : D3DTEXF_LINEAR;
	state[D3DTSS_MIPFILTER] = mode6 ? D3DTEXF_NONE : D3DTEXF_LINEAR;
	state[D3DTSS_MAXANISOTROPY] = s->most;
	bias = (float)s->bias;
	if (!mode6)
		memcpy(&state[D3DTSS_MIPMAPLODBIAS], &bias, sizeof(bias));
}

/* Fills TRIANGLES with a mesh that covers the target and returns the
   triangle count. Each square has sides of STEP pixels and takes two
   triangles. The last row and column stop at the target's edges.
   A STEP of zero gives one rectangle of two triangles. */
static unsigned test_mesh(struct test_draw const *d, struct port_triangle *triangles, unsigned step, unsigned const at[2])
{
	unsigned const wide = step ? step : TEST_WIDTH, high = step ? step : TEST_HEIGHT;
	unsigned x, y, count = 0;
	for (y = 0; y < TEST_HEIGHT; y += high)
		for (x = 0; x < TEST_WIDTH; x += wide)
		{
			unsigned const right = x + wide > TEST_WIDTH ? TEST_WIDTH : x + wide;
			unsigned const bottom = y + high > TEST_HEIGHT ? TEST_HEIGHT : y + high;
			test_corner(d, &triangles[count], 0, x, y, at);
			test_corner(d, &triangles[count], 1, right, y, at);
			test_corner(d, &triangles[count++], 2, right, bottom, at);
			test_corner(d, &triangles[count], 0, x, y, at);
			test_corner(d, &triangles[count], 1, right, bottom, at);
			test_corner(d, &triangles[count++], 2, x, bottom, at);
		}
	return count;
}

static void test_one(struct test_draw *d, unsigned slot, unsigned number)
{
	static struct port_pixel_state pixel;
	static struct port_triangle triangles[2 * TEST_MESH_COLUMNS * TEST_MESH_ROWS];
	struct port_target target = test_target_of(d->target, TEST_WIDTH, TEST_HEIGHT);
	unsigned at[2], k, step = test_next(2) ? 0 : TEST_MIN_STEP * (1 + test_next(3));
	int slanted = test_next(4) != 0;
	int const mode6 = number % 7 == 6;
	D3DPIXELSHADERDEF *program = &port_graphics.pixel_shader_program;
	memset(d, 0, sizeof(*d));
	memset(D3D__TextureState, 0, sizeof(D3D__TextureState));
	memset(program, 0, sizeof(*program));
	memset(port_graphics.textures, 0, sizeof(port_graphics.textures));
	d->mode = mode6 ? TEST_MODE_6_KEEP : TEST_FILTERED;
	d->stages = mode6 ? 1 : 1 + (int)test_next(2);
	at[0] = mode6 ? 1 + test_next(3) : test_next(4);
	at[1] = (at[0] + 1 + test_next(3)) & 3;
	d->q.at = 1.0;
	d->q.across = slanted ? (test_part() - 0.5) * 1.6 / TEST_WIDTH : 0.0;
	d->q.down = slanted ? (test_part() - 0.5) * 1.6 / TEST_HEIGHT : 0.0;
	if (d->q.across < 0.0)
		d->q.at -= d->q.across * TEST_WIDTH;
	if (d->q.down < 0.0)
		d->q.at -= d->q.down * TEST_HEIGHT;
	for (k = 0; k < (unsigned)d->stages; k++)
	{
		test_random_stage(d, k, slot, at[k]);
		program->PSTextureModes |= (mode6 ? 6u : 1u) << (5 * at[k]);
	}
	if (mode6 && test_next(4))
	{
		d->mode = TEST_MODE_6_KILL;
		D3D__TextureState[at[0]][D3DTSS_ALPHAKILL] = TEST_ALPHA_KILL_ENABLE;
	}
	port_pixel_kept_moved();
	/* the program: a stage's texel, or the product of two with the first one's alpha */
	program->PSCombinerCount = 1;
	if (d->stages == 2)
		program->PSFinalCombinerInputsABCD = (DWORD)(PORT_REG_T0 + at[0]) << 24 | (DWORD)(PORT_REG_T0 + at[1]) << 16;
	else
		program->PSFinalCombinerInputsABCD = PORT_REG_T0 + at[0];
	program->PSFinalCombinerInputsEFG = (0x10u | (PORT_REG_T0 + at[0])) << 8;
	port_graphics.has_pixel_shader_program = 1;
	D3D__RenderState[D3DRS_COLORWRITEENABLE] = 0x01010101;
	port_pixel_begin(&pixel);
	for (k = 0; k < TEST_WIDTH * TEST_HEIGHT; k++)
		d->target[k] = TEST_BEFORE;
	memset(triangles, 0, sizeof(triangles));
	port_raster(&target, triangles, test_mesh(d, triangles, step, at), 0, 0, TEST_WIDTH, TEST_HEIGHT, 0xffffffffu, &pixel);
}

int main(int argc, char **argv)
{
	unsigned draws = test_count_of(argc, argv, 210), n, k, told = 0;
	unsigned long long pixels = 0, passed = 0, several = 0, killed = 0, wrong = 0, sum = TEST_SUM;
	for (n = 0; n < draws; n++)
	{
		unsigned slot = n % TEST_WAITING, i;
		test_one(&test_draws[slot], slot, n);
		if (slot != TEST_WAITING - 1 && n + 1 != draws)
			continue;
		port_raster_finish();
		for (i = 0; i <= slot; i++)
		{
			struct test_draw const *d = &test_draws[i];
			unsigned bad = 0, first = 0;
			for (k = 0; k < TEST_WIDTH * TEST_HEIGHT; k++)
			{
				double x = k % TEST_WIDTH + 0.5, y = k / TEST_WIDTH + 0.5, stage_colors[2][4], part;
				unsigned reads = 0, more = 0;
				DWORD word = d->target[k];
				int c, off = 0;
				sum = test_sum(sum, word);
				if (d->mode != TEST_FILTERED)
				{
					if (!test_nearest(d, &d->stage[0], x, y, stage_colors[0]))
					{
						passed++;
						continue;
					}
				}
				else if (!(reads = test_color(d, &d->stage[0], x, y, stage_colors[0])) ||
					(d->stages == 2 && !(more = test_color(d, &d->stage[1], x, y, stage_colors[1]))))
				{
					passed++;
					continue;
				}
				pixels++;
				several += reads > 1 || more > 1;
				if (d->mode == TEST_MODE_6_KILL && stage_colors[0][3] == 0.0)
				{
					killed++;
					off = word != TEST_BEFORE;
				}
				else
				{
					for (c = 0; c < 4; c++)
					{
						part = stage_colors[0][c];
						if (d->stages == 2 && c < 3)
							part *= stage_colors[1][c] / 255.0;
						off |= fabs(part - (double)(word >> (c == 3 ? 24 : 16 - 8 * c) & 255)) > 1.0;
					}
				}
				if (off)
				{
					if (!bad)
						first = k;
					bad++;
				}
			}
			if (bad && told++ < 8)
				fprintf(stderr, "several_reads: draw %u: %u pixels wrong, the first at %u %u (%d stages, most %u %u, kill %d)\n", n - slot + i,
					bad, first % TEST_WIDTH, first / TEST_WIDTH, d->stages, d->stage[0].most, d->stage[1].most, (int)d->mode);
			wrong += bad;
		}
	}
	printf("several_reads: %u draws, %llu pixels, %llu passed over, %llu of several reads, %llu left out, %llu wrong, sum %016llx\n",
		draws, pixels, passed, several, killed, wrong, sum);
	return wrong != 0;
}
