/* port/speed/host/water_test.c checks how the software renderer draws
   water with texture mode 6 and textures that store two bytes per texel.
   In mode 6 a stage moves the place it reads by two parts of an earlier
   stage's texel. Four numbers of the stage turn the two parts into the move.
   See "the water" in graphics_pixel.c. This is a host C test for
   port/speed/test.py.

   Start at main for the batches of draws and the pixel comparisons.
   test_one sets up each draw and changes its settings after submission.
   test_expected computes the reference result for one pixel.

   Each draw is a rectangle whose stage 0 reads a texture of pairs (the parts
   signed or not by the stage's colour sign, in the swizzled order or in rows,
   repeated or, in a quarter of the draws, with a border, whose colour has no
   signed parts) and whose stages 1 to 3 are each of mode 6 or, stage 1 apart,
   read nothing: random numbers on each stage, stages 2 and 3 fed by any stage
   before them, each stage reading a texture of random colours, a quarter of
   them with an alpha of 0. In half the draws the test picks a stage from 1
   through 3. If that stage is active, it discards pixels where its texel has
   zero alpha, as the game does. The pixel gives one stage's texel as it is. In
   a quarter of the draws that is the pair itself, and a half is added to its
   color: the last step takes nothing below 0, so a part below 0 leaves the
   half alone.
   What it must be is worked out here from the rule alone, in double, with this
   file's own reading of a texel: the stage's place, moved by the feeding
   texel's two parts through the stage's four numbers. A pixel whose place is
   within a hair of a texel's edge, on its own stage or one it is fed by, is
   passed over and counted.

   After the first wait the draws may go into the queue, and right after each
   one its stages' numbers are set to others: a draw must keep the numbers it
   was queued with. Up to sixteen draws, each with textures of its own, are
   waited for at once.

   Prints "water: <draws> draws, <pixels> pixels, <passed> passed over,
   <signed> of them of signed pairs, <own> that give one, <fed> fed by a
   stage of mode 6, <left> left out, <wrong> wrong". <pixels> counts the
   pixels checked. Of these, <signed> counts those with a signed blue or
   green component in the pair. <own> counts those that return the pair
   itself with at least one signed component. <fed> counts those whose
   output stage takes its input from a mode 6 stage. <left> counts the
   pixels the draw must leave alone. */

#include <math.h>
#include <stdio.h>

#include "../../graphics/graphics_plan.h"
#include "test_random.h"
#include "test_target.h"

#define TEST_TEXTURE_BYTES 65536u
#define TEST_ROOM (4u * TEST_TEXTURE_BYTES)      /* a draw's four textures */
#define TEST_WAITING 16              /* the draws between two waits */
#define TEST_MEMORY (TEST_WAITING * TEST_ROOM)
#include "test_video_memory.h"

enum { TEST_PAIR_ROWS = 0x17, TEST_PAIR_SWIZZLED = 0x28 };

/* a texel's bits: the pairs 16, the colours 32 */
int port_format_bits(DWORD format)
{
	return format == TEST_PAIR_SWIZZLED || format == TEST_PAIR_ROWS ? 16 : 32;
}

int port_format_linear(DWORD format)
{
	return format == TEST_PAIR_ROWS;
}

#define TEST_WIDTH 96
#define TEST_HEIGHT 64
#define TEST_HALF 128u
#define TEST_NEAR 0.002   /* of a texel: as near an edge as the pixel stage's single precision can stand from the double here */

struct test_draw
{
	DWORD target[TEST_WIDTH * TEST_HEIGHT];
	DWORD expected[TEST_WIDTH * TEST_HEIGHT];
	BYTE known[TEST_WIDTH * TEST_HEIGHT];
	int signed_parts, fed, given;    /* signed_parts: the color sign's top four bits */
};
static struct test_draw test_draws[TEST_WAITING];

/* the textures: stage 0's pairs, then a texture of colors a stage.
   test_bits has each one's width and height as powers of two: a 3 is 8
   texels */
static struct D3DPixelContainer test_textures[4];
static unsigned test_bits[4][2];
static int test_rows;   /* the pairs are in rows, their coordinates in texels */
static int test_bordered;    /* past the pairs' sides lies the border, else they repeat */
static DWORD test_border;    /* its colour */

/* Each 2 by 2 bump matrix turns a texel's two components into a shift in texture coordinates. */
static DWORD test_bump_matrices[4][4];

static void test_set_bump_matrices(void)
{
	int stage;
	for (stage = 0; stage < 4; stage++)
	{
		D3D__TextureState[stage][D3DTSS_BUMPENVMAT00] = test_bump_matrices[stage][0];
		D3D__TextureState[stage][D3DTSS_BUMPENVMAT01] = test_bump_matrices[stage][1];
		D3D__TextureState[stage][D3DTSS_BUMPENVMAT10] = test_bump_matrices[stage][2];
		D3D__TextureState[stage][D3DTSS_BUMPENVMAT11] = test_bump_matrices[stage][3];
	}
}

/* Give each stage a new matrix and copy it to the device's texture state. */
static void test_randomize_bump_matrices(void)
{
	int stage, k;
	for (stage = 0; stage < 4; stage++)
		for (k = 0; k < 4; k++)
		{
			float number = test_next(5) ? 2.0f * test_part() - 1.0f : 0.0f;
			memcpy(&test_bump_matrices[stage][k], &number, sizeof(number));
		}
	test_set_bump_matrices();
}

enum { TEST_PAIR_BYTES = 2, TEST_PITCH_UNIT = 64 };

/* Return the byte count of a row of pairs, rounded up to the next multiple of 64. */
static inline __attribute__((always_inline)) unsigned test_pair_pitch(unsigned width)
{
	return (width * TEST_PAIR_BYTES + TEST_PITCH_UNIT - 1) / TEST_PITCH_UNIT * TEST_PITCH_UNIT;
}

/* the texel of a stage at a place in texels, no filter; 0 when the place is
   too near an edge to say */
static int test_texel(BYTE const *memory, int stage, double u, double v, int signed_parts, double out[4])
{
	unsigned wide = 1u << test_bits[stage][0], high = 1u << test_bits[stage][1], column, row, at;
	double x = u - floor(u / wide) * wide, y = v - floor(v / high) * high;
	BYTE const *p = memory + (size_t)stage * TEST_TEXTURE_BYTES;
	if (fabs(x - floor(x + 0.5)) < TEST_NEAR || fabs(y - floor(y + 0.5)) < TEST_NEAR)
		return 0;
	column = (unsigned)floor(x) & (wide - 1);
	row = (unsigned)floor(y) & (high - 1);
	if (stage == 0 && test_bordered && (u < 0 || u >= wide || v < 0 || v >= high))
	{
		out[0] = (test_border >> 16 & 0xff) / 255.0;
		out[1] = (test_border >> 8 & 0xff) / 255.0;
		out[2] = (test_border & 0xff) / 255.0;
		out[3] = (test_border >> 24) / 255.0;
		return 1;
	}
	if (stage == 0)
	{
		double part[2][2];
		int k;
		at = test_rows ? row * test_pair_pitch(wide) / TEST_PAIR_BYTES + column :
			test_swizzled(column, row, test_bits[0][0], test_bits[0][1]);
		for (k = 0; k < 2; k++)
		{
			signed char number = (signed char)p[TEST_PAIR_BYTES * at + k];
			part[0][k] = p[TEST_PAIR_BYTES * at + k] / 255.0;
			part[1][k] = number / 127.5;
		}
		/* (alpha, red, green, blue: the sign's bits from the lowest) */
		out[0] = part[signed_parts >> 1 & 1][0];
		out[1] = part[signed_parts >> 2 & 1][1];
		out[2] = part[signed_parts >> 3 & 1][0];
		out[3] = part[signed_parts & 1][1];
		return 1;
	}
	at = test_swizzled(column, row, test_bits[stage][0], test_bits[stage][1]);
	out[2] = p[4 * at] / 255.0;
	out[1] = p[4 * at + 1] / 255.0;
	out[0] = p[4 * at + 2] / 255.0;
	out[3] = p[4 * at + 3] / 255.0;
	return 1;
}

/* a draw: its stages' modes, the stage each one's place is moved by, the stage
   whose texel is the pixel, the one that leaves a pixel out (0: none), and
   where each reads, in texels */
struct test_pass
{
	unsigned modes, feeds[4], given, leaves_out;
	struct test_plane place[4][2];
};

/* a texture for STAGE in MEMORY, given to the device; and its place in PASS */
static void test_random_stage(struct test_pass *pass, unsigned stage, BYTE const *memory)
{
	struct D3DPixelContainer *t = &test_textures[stage];
	DWORD *state = D3D__TextureState[stage];
	unsigned c, *feed = &pass->feeds[stage];
	test_bits[stage][0] = 1 + test_next(6);
	test_bits[stage][1] = 1 + test_next(6);
	memset(t, 0, sizeof(*t));
	t->Data = TEST_PHYSICAL + (DWORD)(memory - test_memory) + stage * TEST_TEXTURE_BYTES;
	/* (the format's number, two dimensions and one level) */
	t->Format = (stage ? D3DFMT_A8R8G8B8 : test_rows ? TEST_PAIR_ROWS : TEST_PAIR_SWIZZLED) << 8 | 2u << 4 | 1u << 16;
	if (stage || !test_rows)
		t->Format |= test_bits[stage][0] << 20 | test_bits[stage][1] << 24;
	else
	{
		unsigned const width = 1u << test_bits[0][0], height = 1u << test_bits[0][1];
		unsigned const pitch_units = test_pair_pitch(width) / TEST_PITCH_UNIT;
		t->Size = (width - 1) | (height - 1) << 12 | (pitch_units - 1) << 24;
	}
	port_graphics.textures[stage] = (struct D3DBaseTexture *)t;
	if (!stage)
	{
		test_bordered = test_next(4) == 0;
		test_border = test_word();
		state[D3DTSS_BORDERCOLOR] = test_border;
	}
	state[D3DTSS_ADDRESSU] = state[D3DTSS_ADDRESSV] = !stage && test_bordered ? D3DTADDRESS_BORDER : D3DTADDRESS_WRAP;
	state[D3DTSS_MAGFILTER] = state[D3DTSS_MINFILTER] = D3DTEXF_POINT;
	if (stage)
	{
		if (stage == 1 || test_next(3) || stage == pass->given)
			pass->modes |= 6u << (5 * stage);
		*feed = test_next(stage);
		if (*feed && !((pass->modes >> (5 * *feed)) & 31))
			*feed = 0;
	}
	for (c = 0; c < 2; c++)
	{
		struct test_plane *p = &pass->place[stage][c];
		p->at = 40.0 * test_part() - 20.0;
		p->across = 0.9 * test_part() - 0.45;
		p->down = 0.9 * test_part() - 0.45;
	}
}

/* the program: one stage's texel as it is, or a half and the pair's */
static void test_program(struct port_pixel_state *pixel, struct test_pass const *pass)
{
	unsigned stage;
	memset(pixel, 0, sizeof(*pixel));
	pixel->on = pixel->program = 1;
	pixel->definition.PSTextureModes = pass->modes;
	pixel->definition.PSInputTexture = pass->feeds[2] << 16 | pass->feeds[3] << 20;
	pixel->definition.PSCombinerCount = 1;
	/* The final color is A times B plus (1 - A) times C plus D.
	   A and B are zero. D is the chosen texel. C is the first constant
	   for stage 0 and zero for every other stage. */
	pixel->definition.PSFinalCombinerInputsABCD = (pass->given ? 0 : PORT_REG_C0 << 8) | (PORT_REG_T0 + pass->given);
	pixel->final_constants[0] = TEST_HALF * 0x10101u;
	pixel->kill = pass->leaves_out ? 1u << pass->leaves_out : 0;
	pixel->definition.PSFinalCombinerInputsEFG = (0x10u | (PORT_REG_T0 + pass->given)) << 8;
	pixel->counts = &port_pixel_counts;
	for (stage = 0; stage < 4; stage++)
	{
		pixel->texture_modes[stage] = (pass->modes >> (5 * stage)) & 31;
		pixel->input_textures[stage] = pass->feeds[stage];
		if (pixel->texture_modes[stage])
			port_sampler_setup(stage, &pixel->samplers[stage], 0);
	}
}

/* the stages' places at the triangles' corners, in the stage's own
   coordinates */
static void test_corners(struct port_triangle t[2], struct test_pass const *pass)
{
	unsigned k, stage, c;
	test_whole_target(t, TEST_WIDTH, TEST_HEIGHT);
	for (k = 0; k < 6; k++)
		for (stage = 0; stage < 4; stage++)
		{
			struct port_triangle *own = &t[k / 3];
			float *to = own->texture[k % 3][stage];
			for (c = 0; c < 2; c++)
				to[c] = (float)(test_plane_at(&pass->place[stage][c], own->x[k % 3], own->y[k % 3]) /
					(stage || !test_rows ? 1u << test_bits[stage][c] : 1u));
			to[3] = 1.0f;
		}
}

/* Convert a color component to a byte. Treat negative values as zero,
   multiply by 255 and add MORE. Round to the nearest integer and
   limit the result to 255. */
static DWORD test_byte(double number, unsigned more)
{
	double const byte = more + 255.0 * (number > 0.0 ? number : 0.0);
	return byte > 255.0 ? 255 : (DWORD)(byte + 0.5);
}

/* what the pixel at X and Y must be by the rule, and whether it is left out;
   0 when it is too near a texel's edge to say */
static int test_expected(struct test_pass const *pass, BYTE const *memory, int signed_parts, double x, double y, DWORD *expected,
	int *left_out)
{
	double texel[4][4], *own = texel[pass->given];
	unsigned const half = pass->given ? 0 : TEST_HALF;
	unsigned stage, c;
	int sure[4];
	memset(texel, 0, sizeof(texel));
	for (stage = 0; stage < 4; stage++)
	{
		double place[2];
		sure[stage] = 1;
		if (!((pass->modes >> (5 * stage)) & 31))
			continue;
		for (c = 0; c < 2; c++)
			place[c] = test_plane_at(&pass->place[stage][c], x, y);
		if (stage)
		{
			float m[4];
			double const *fed = texel[pass->feeds[stage]];
			memcpy(m, test_bump_matrices[stage], sizeof(m));
			/* (a part pushes by 255 / 256 of its value: a signed byte over
			   128 or an unsigned byte over 256, port/graphics/water_test.cpp's rule) */
			place[0] += (m[0] * fed[2] + m[2] * fed[1]) * (255.0 / 256.0) * (1u << test_bits[stage][0]);
			place[1] += (m[1] * fed[2] + m[3] * fed[1]) * (255.0 / 256.0) * (1u << test_bits[stage][1]);
		}
		sure[stage] = test_texel(memory, (int)stage, place[0], place[1], signed_parts, texel[stage]) &&
			(!stage || sure[pass->feeds[stage]]);
	}
	*expected = test_byte(own[3], 0) << 24 | test_byte(own[0], half) << 16 | test_byte(own[1], half) << 8 | test_byte(own[2], half);
	*left_out = pass->leaves_out && texel[pass->leaves_out][3] == 0.0;
	return sure[pass->given] && sure[pass->leaves_out];
}

static unsigned long long test_left_out;   /* the pixels no draw may write */

static void test_one(struct test_draw *d)
{
	static struct port_pixel_state pixel;
	static struct port_triangle triangles[2];
	struct test_pass pass = { .modes = 1, .given = test_next(4) };
	struct port_target target = test_target_of(d->target, TEST_WIDTH, TEST_HEIGHT);
	BYTE *memory = test_memory + (size_t)(d - test_draws) * TEST_ROOM;
	unsigned stage, k;
	unsigned long const before = port_pixel_counts.formats_unknown;
	for (k = 0; k < TEST_ROOM; k += 4)
	{
		DWORD word = test_word();
		if (k >= TEST_TEXTURE_BYTES && test_next(4) == 0)
			word &= 0x00ffffffu;
		memcpy(memory + k, &word, 4);
	}
	port_pixel_kept_moved();
	memset(D3D__TextureState, 0, sizeof(D3D__TextureState));
	/* (the game's: every part but the alpha) */
	d->signed_parts = test_next(2) ? 14 : (int)test_next(16);
	test_rows = test_next(4) == 0;
	for (stage = 0; stage < 4; stage++)
		test_random_stage(&pass, stage, memory);
	if (test_next(2))
	{
		unsigned const which = 1 + test_next(3);
		pass.leaves_out = pass.modes >> (5 * which) & 31 ? which : 0;
	}
	D3D__TextureState[0][D3DTSS_COLORSIGN] = (DWORD)d->signed_parts << 28;
	d->fed = pass.feeds[pass.given] != 0;
	d->given = (int)pass.given;
	test_randomize_bump_matrices();
	test_program(&pixel, &pass);
	test_corners(triangles, &pass);
	for (k = 0; k < TEST_WIDTH * TEST_HEIGHT; k++)
	{
		int left_out;
		d->known[k] = (BYTE)test_expected(&pass, memory, d->signed_parts, k % TEST_WIDTH + 0.5, k / TEST_WIDTH + 0.5,
			&d->expected[k], &left_out);
		d->target[k] = ~d->expected[k];
		if (left_out)
			d->expected[k] = d->target[k];
		test_left_out += left_out && d->known[k];
	}
	if (port_pixel_counts.formats_unknown != before)
		printf("a format is not read\n");
	port_raster(&target, triangles, 2, 0, 0, TEST_WIDTH, TEST_HEIGHT, 0xffffffffu, &pixel);
	/* A queued draw must still use the matrices it was given. */
	test_randomize_bump_matrices();
}

int main(int argc, char **argv)
{
	unsigned draws = test_count_of(argc, argv, 300), n, k, told = 0;
	unsigned long long pixels = 0, passed = 0, of_signed = 0, own = 0, fed = 0, wrong = 0;
	for (n = 0; n < draws; n++)
	{
		unsigned slot = n % TEST_WAITING, i;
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
				if (!d->known[k])
				{
					passed++;
					continue;
				}
				pixels++;
				of_signed += (d->signed_parts & 12) != 0;
				own += d->signed_parts && !d->given;
				fed += d->fed;
				bad += d->target[k] != d->expected[k];
			}
			if (bad && told++ < 8)
				fprintf(stderr, "water: draw %u: %u pixels wrong (stage %d's texel, signed %d, fed %d)\n",
					n - slot + i, bad, d->given, d->signed_parts, d->fed);
			wrong += bad;
		}
	}
	printf("water: %u draws, %llu pixels, %llu passed over, %llu of them of signed pairs, %llu that give one, %llu fed by a stage of mode 6, "
		"%llu left out, %llu wrong\n", draws, pixels, passed, of_signed, own, fed, test_left_out, wrong);
	return wrong != 0;
}
