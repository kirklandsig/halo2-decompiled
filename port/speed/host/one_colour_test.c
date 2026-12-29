/* port/speed/host/one_colour_test.c: checks that computing a triangle's
   uniform color once per band gives the same colors and depths as computing
   it at every pixel. This host C test of port/speed/test.py includes
   graphics_raster.c in full.

   Start at main. It builds each scene and calls test_scene twice.
   test_scene switches the shortcut off for the first run and on for
   the second.

   Each scene is a row of draws on one memory. A draw is 1 to 12 four-sided
   panels of two triangles each, upright or leaning, some of them slivers. Most
   are of one color with a texture of one color, some with a
   texel, a corner's colour or a corner's fog that differs, or with corners at
   two depths; under every blend factor and operation, a mask, an alpha test, a
   depth test, a stipple pattern, fog, and each rounding. A scene is drawn with
   every pixel's colour worked out and with one colour a triangle: colour and
   depth must be the same to the last bit.

   Prints "one_colour: <scenes> scenes, <draws> draws, <pixels> pixels written
   in runs, <groups> groups another way, sum <sum>, <wrong> wrong". A group is
   the four or eight pixels that are drawn together. A run is whole groups side
   by side that get the triangle's color directly or blend it with one product
   and one sum a part.
   The groups another way have that color too, but go through the usual tests
   and blend. The sum is a checksum of the colors and depths that the way with
   one color a triangle leaves. */

#include <fenv.h>
#include <math.h>
#include <stdio.h>

/* pixels in runs and groups the other way (graphics_raster.c's PORT_TEST_STILL), and a count that dark_rows_test.c takes */
static unsigned long long test_run_pixels, test_groups, test_dark_pixels;
#define PORT_TEST_STILL(count, pixels) __atomic_add_fetch((count), (pixels), __ATOMIC_RELAXED)
#include "../../graphics/graphics_raster.c"
#include "../../graphics/graphics_plan.h"
#include "test_random.h"
#include "test_target.h"

#define TEST_WIDTH 208
#define TEST_HEIGHT 96
#define TEST_WORDS (TEST_WIDTH * TEST_HEIGHT)
#define TEST_TEXELS 4
#define TEST_TEXTURES 6
#define TEST_DRAWS 40
#define TEST_TRIANGLES 24

struct test_draw
{
	struct port_triangle triangles[TEST_TRIANGLES];
	struct port_pixel_state pixel;
	unsigned count;
	int rounding, holes, texture;
	DWORD mask, fog_word;
};
static struct test_draw test_draws[TEST_DRAWS];
static DWORD test_before[2][TEST_WORDS], test_after[2][2][TEST_WORDS];
static DWORD test_texels[TEST_TEXTURES][TEST_TEXELS * TEST_TEXELS], test_stipple[32];
static struct port_pixel_counts test_counts;

static float test_level(void)
{
	/* a color's part or a fog factor as the game gives one: a byte over 255, often 0 or 1 */
	unsigned kind = test_next(4);
	return kind == 0 ? 0.0f : kind == 1 ? 1.0f : (float)test_next(256) / 255.0f;
}

enum test_program { TEST_TEXTURED, TEST_FOG, TEST_COLOUR_ONLY, TEST_BOTH_COLOURS, TEST_PROGRAM_COUNT };
enum test_variation { TEST_UNIFORM, TEST_VARY_DEPTH, TEST_VARY_FOG, TEST_VARY_COLOUR, TEST_VARY_SPECULAR, TEST_VARIATIONS };

/* Choose the final color calculation and its constant. TEST_TEXTURED multiplies the first color with the texel and adds
   the constant. TEST_FOG goes from the fog's color to the texel by the fog's factor, and TEST_BOTH_COLOURS from the texel
   to the first color by the second color. In all three the alpha is the texel's. TEST_COLOUR_ONLY takes color and alpha
   from the first color. */
static inline __attribute__((always_inline)) void test_make_program(struct port_pixel_state *p, enum test_program program)
{
	p->fog = program == TEST_FOG;
	if (program == TEST_COLOUR_ONLY)
		test_first_colour_alone(p);
	else
	{
		static DWORD const inputs[] = {
			[TEST_TEXTURED] = 0x08040001, [TEST_FOG] = 0x13080300, [TEST_BOTH_COLOURS] = 0x05040800 };
		p->on = p->program = 1;
		p->definition.PSCombinerCount = 1;
		p->definition.PSFinalCombinerInputsABCD = inputs[program];
		p->definition.PSFinalCombinerInputsEFG = 0x00001800;
	}
	p->final_constants[0] = test_next(3) ? 0 : test_next(1u << 24);
	p->counts = &test_counts;
}

/* Choose the blend and the alpha and depth tests, favouring addition and source alpha. */
static inline __attribute__((always_inline)) void test_choose_states(struct port_pixel_state *p)
{
	static DWORD const factors[] = {
		PORT_BLEND_ZERO, D3DBLEND_ONE, PORT_BLEND_SRC_COLOR, PORT_BLEND_INV_SRC_COLOR,
		D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA, D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA,
		PORT_BLEND_DEST_ALPHA, PORT_BLEND_INV_DEST_ALPHA, PORT_BLEND_DEST_COLOR, PORT_BLEND_INV_DEST_COLOR,
		PORT_BLEND_SRC_ALPHA_SAT, D3DBLEND_CONSTANTCOLOR, PORT_BLEND_INV_CONSTANT_COLOR,
		D3DBLEND_CONSTANTALPHA, D3DBLEND_INVCONSTANTALPHA };
	static DWORD const operations[] = {
		D3DBLENDOP_ADD, D3DBLENDOP_ADD, D3DBLENDOP_ADD, D3DBLENDOP_ADD,
		PORT_BLEND_OP_MIN, PORT_BLEND_OP_MAX, PORT_BLEND_OP_SUBTRACT, PORT_BLEND_OP_REVERSE_SUBTRACT };
	p->blend = test_next(4) != 0;
	p->source_factor = factors[test_next(sizeof(factors) / sizeof(factors[0]))];
	p->destination_factor = factors[test_next(sizeof(factors) / sizeof(factors[0]))];
	p->operation = operations[test_next(sizeof(operations) / sizeof(operations[0]))];
	p->blend_color = test_next(1u << 30) * 4u;
	if (test_next(6) == 0)
	{
		p->alpha_test = 1;
		p->alpha_function = TEST_CMP_NEVER + test_next(8);
		p->alpha_reference = test_next(256);
	}
	p->depth = test_next(5) ? TEST_DEPTH_OFF : D3DZB_USEW;
	p->depth_function = D3DCMP_LESSEQUAL;
	p->writes_depth = test_next(2);
	test_near_and_far(p);
}

/* Pick a texture and enable its sampler only for programs that read it. */
static inline __attribute__((always_inline)) void test_set_texture(struct test_draw *d, enum test_program program)
{
	struct port_pixel_state *p = &d->pixel;
	struct port_sampler *s = &p->samplers[0];
	p->kill = program != TEST_COLOUR_ONLY && test_next(8) == 0;
	d->texture = (int)test_next(TEST_TEXTURES);
	if (program != TEST_COLOUR_ONLY)
	{
		p->texture_modes[0] = PORT_MODE_FLAT;
		s->on = 1;
		s->kind = PORT_TEXEL_ARGB8888;
		s->bits = (BYTE *)test_texels[d->texture];
		s->format = D3DFMT_A8R8G8B8;
		s->swizzled = 1;   /* (a texture whose levels can be kept worked out and checked for one color) */
		s->address_u = s->address_v = D3DTADDRESS_WRAP;
		s->mag_filter = s->min_filter = D3DTEXF_POINT + test_next(2);
		s->mip_levels = s->depth = 1;
		s->width = s->height = TEST_TEXELS;
		s->bytes = 4;
		test_levels_in_memory(s, 4);
	}
}

/* Make pairs of triangles that may vary in depth, fog or either corner colour. */
static inline __attribute__((always_inline)) void test_make_triangle_pairs(struct test_draw *d,
	enum test_variation variation)
{
	unsigned k, i, part;
	d->count = 2 * (1 + test_next(TEST_TRIANGLES / 2));
	for (k = 0; k < d->count; k += 2)
	{
		float size = test_next(3) ? 40.0f : 230.0f, x = TEST_WIDTH * (1.2f * test_part() - 0.1f) - size / 3;
		float y = TEST_HEIGHT * (1.2f * test_part() - 0.1f) - size / 3, wide = size * test_part(), high = size * test_part();
		float lean = test_next(2) ? 0.0f : 30.0f * (test_part() - 0.5f), color[2][4], far = 50.0f + 1000.0f * test_part(), fog = test_level();
		for (part = 0; part < 8; part++)
			color[part / 4][part % 4] = test_level();
		if (test_next(3) == 0)   /* whole pixels for the origin, width and height */
			x = floorf(x), y = floorf(y), wide = ceilf(wide), high = ceilf(high);
		for (i = 0; i < 6; i++)
		{
			struct port_triangle *t = &d->triangles[k + i / 3];
			unsigned corner = i < 3 ? i : i == 3 ? 0 : i - 2, at = i % 3, right = corner == 1 || corner == 2, low = corner >= 2;
			t->x[at] = x + (right ? wide : 0.0f) + (low ? lean : 0.0f);
			t->y[at] = y + (low ? high : 0.0f);
			t->w[at] = variation == TEST_VARY_DEPTH && right ? far * 1.5f : far;
			t->z[at] = far;
			t->fog[at] = variation == TEST_VARY_FOG && low ? fog * 0.5f : fog;
			for (part = 0; part < 4; part++)
			{
				t->color[at][part] = variation == TEST_VARY_COLOUR && corner == 2 ? color[1][part] : color[0][part];
				t->specular[at][part] = variation == TEST_VARY_SPECULAR && corner == 1 ? color[0][part] : color[1][part];
			}
			t->texture[at][0][0] = right ? 7.0f : -2.0f;
			t->texture[at][0][1] = low ? 5.0f : 0.5f;
			t->texture[at][0][3] = 1.0f;
		}
	}
}

/* Build a random draw, choosing one variation for all its triangle pairs. */
static void test_make_draw(struct test_draw *d)
{
	static DWORD const masks[] = { 0xffffffffu, 0xffffffffu, 0xffffffffu, 0x00ffffffu, 0xff000000u, 0x0000ff00u };
	static int const roundings[] = { FE_TONEAREST, FE_TONEAREST, FE_TONEAREST, FE_TOWARDZERO, FE_UPWARD, FE_DOWNWARD };
	enum test_variation variation = (enum test_variation)test_next(TEST_VARIATIONS);
	enum test_program program = (enum test_program)test_next(TEST_PROGRAM_COUNT);
	memset(d, 0, sizeof(*d));
	test_make_program(&d->pixel, program);
	test_choose_states(&d->pixel);
	test_set_texture(d, program);
	d->mask = masks[test_next(6)];
	d->fog_word = test_next(1u << 24);
	d->rounding = roundings[test_next(6)];
	d->holes = test_next(8) == 0;
	test_make_triangle_pairs(d, variation);
}

/* Makes all draws of the scene over a copy of test_before in WORDS, the colors first and the depths second. STILL 1 lets a
   triangle of one color have it worked out once per band. With 0 every pixel's is worked out (port_raster_still_value). */
static void test_scene(int still, DWORD words[2][TEST_WORDS])
{
	struct port_target target = test_target_of(words[0], TEST_WIDTH, TEST_HEIGHT);
	unsigned k;
	port_raster_finish();
	port_raster_still_value = still;
	memcpy(words, test_before, sizeof(test_before));
	for (k = 0; k < TEST_DRAWS; k++)
	{
		struct test_draw *d = &test_draws[k];
		struct port_pixel_state pixel = d->pixel;
		test_depth_in(&pixel, words[1], TEST_WIDTH, TEST_HEIGHT);
		D3D__RenderState[D3DRS_FOGCOLOR] = d->fog_word;
		D3D__RenderState[D3DRS_STIPPLEENABLE] = d->holes;
		port_graphics.stipple = test_stipple;
		fesetround(d->rounding);
		port_raster(&target, d->triangles, d->count, 0, 0, TEST_WIDTH, TEST_HEIGHT, d->mask, &pixel);
		fesetround(FE_TONEAREST);
		port_memory_epoch++;
	}
	port_raster_finish();
}

int main(int argc, char **argv)
{
	static DWORD const colours[TEST_TEXTURES] = {
		0xffffffffu, 0x80ffffffu, 0x00000000u, 0xff336699u, 0x40c08040u, 0xff000000u };
	unsigned scenes = test_count_of(argc, argv, 200), s, k, buffer;
	unsigned long long wrong = 0, sum = TEST_SUM;
	for (k = 0; k < TEST_TEXTURES; k++)
		for (s = 0; s < TEST_TEXELS * TEST_TEXELS; s++)
			test_texels[k][s] = colours[k];
	test_texels[5][5] = 0xff000010u;   /* One different texel rules out a uniform texture. */
	for (k = 0; k < 32; k++)
		test_stipple[k] = test_next(1u << 30) * 4u;
	for (s = 0; s < scenes; s++)
	{
		for (k = 0; k < TEST_WORDS; k++)
		{
			test_before[0][k] = (k + s) * 2654435761u;
			test_before[1][k] = (test_next(2) ? 0xffffffu : 300u) << 8;
		}
		for (k = 0; k < TEST_DRAWS; k++)
			test_make_draw(&test_draws[k]);
		test_scene(0, test_after[0]);
		test_scene(1, test_after[1]);
		if (memcmp(test_after[0], test_after[1], sizeof(test_after[0])) != 0 && wrong++ < 5)
			fprintf(stderr, "one_colour: scene %u differs with one colour a triangle\n", s);
		for (buffer = 0; buffer < 2; buffer++)
			for (k = 0; k < TEST_WORDS; k++)
				sum = test_sum(sum, test_after[1][buffer][k]);
	}
	printf("one_colour: %u scenes, %u draws, %llu pixels written in runs, %llu groups another way, sum %016llx, %llu wrong\n", scenes,
		scenes * TEST_DRAWS, test_run_pixels, test_groups, sum, wrong);
	return wrong != 0;
}
