/* port/speed/host/still_test.c: triangles of one colour, whose colour is
   worked out once (graphics_raster.c), a host C test of
   port/speed/test.py's. It takes graphics_raster.c in whole and links with
   graphics_pixel.c (the things of other files they read are here).

   Each scene is a row of draws on one memory: panels, triangles, lists of
   both and slivers, most of one colour with a texture of one colour, some
   with a texel, a corner's colour or a corner's fog that differs, or with
   corners at two depths; under every blend factor and operation, a mask, an
   alpha test, a depth test, a stipple pattern, fog, and each rounding. A
   scene is drawn with every pixel's colour worked out and with one colour
   a triangle: colour and depth must be the same to the last bit.

   Prints "still: <scenes> scenes, <draws> draws, <pixels> pixels written in
   runs, <groups> groups another way, sum <sum>, <wrong> wrong". */

#include <fenv.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned long long test_runs, test_groups;    /* what the short ways wrote (graphics_raster.c's PORT_TEST_STILL) */
#define PORT_TEST_STILL(count, pixels) __atomic_add_fetch((count), (pixels), __ATOMIC_RELAXED)
#include "../../graphics/graphics_raster.c"

/* the other files' parts */
DWORD D3D__RenderState[PORT_RENDER_STATE_COUNT];
DWORD D3D__TextureState[PORT_TEXTURE_STAGES][32];
struct port_graphics_state port_graphics;
struct port_target_counts port_target_counts;
unsigned long port_memory_epoch = 1;

unsigned long port_visibility_serial(void)
{
	return 0;
}

void port_graphics_note(char const *text)
{
	(void)text;
}

int PORT_HOST_CALL port_host_fault_stack(void)
{
	return 0;
}

void *PORT_HOST_CALL port_host_code_memory(size_t length, const char *name)
{
	(void)length;
	(void)name;
	return NULL;
}

int PORT_HOST_CALL port_host_code_memory_free(void *address)
{
	(void)address;
	return 0;
}

void *PORT_HOST_CALL port_host_code_pages(size_t length, const char *name)
{
	(void)length;
	(void)name;
	return NULL;
}

int PORT_HOST_CALL port_host_code_pages_run(void *at, size_t length, int run)
{
	(void)at;
	(void)length;
	(void)run;
	return -1;
}

static unsigned long long test_state = 88172645463325252ull;

static unsigned test_next(unsigned n)
{
	test_state ^= test_state << 13;
	test_state ^= test_state >> 7;
	test_state ^= test_state << 17;
	return (unsigned)(test_state >> 20) % n;
}

static float test_part(void)
{
	return (float)test_next(1u << 20) / (float)(1u << 20);
}

#define TEST_WIDTH 208
#define TEST_HEIGHT 96
#define TEST_WORDS (TEST_WIDTH * TEST_HEIGHT)
#define TEST_TEXELS 4
#define TEST_TEXTURES 6
#define TEST_DRAWS 40
#define TEST_TRIANGLES 24
#define TEST_KIND 1                  /* a word a texel, alpha on top (graphics_pixel.c) */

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
	/* a part as the game gives one: a byte over 255, often an end */
	unsigned kind = test_next(4);
	return kind == 0 ? 0.0f : kind == 1 ? 1.0f : (float)test_next(256) / 255.0f;
}

static void test_make_draw(struct test_draw *d)
{
	static DWORD const factors[] = { 0, 1, 0x300, 0x301, 0x302, 0x303, 0x302, 0x303, 0x304, 0x305, 0x306, 0x307, 0x308, 0x8001,
		0x8002, 0x8003, 0x8004 };
	static DWORD const operations[] = { 0x8006, 0x8006, 0x8006, 0x8006, 0x8007, 0x8008, 0x800a, 0x800b };
	static DWORD const masks[] = { 0xffffffffu, 0xffffffffu, 0xffffffffu, 0x00ffffffu, 0xff000000u, 0x0000ff00u };
	static int const roundings[] = { FE_TONEAREST, FE_TONEAREST, FE_TONEAREST, FE_TOWARDZERO, FE_UPWARD, FE_DOWNWARD };
	struct port_pixel_state *p = &d->pixel;
	struct port_sampler *s = &p->samplers[0];
	unsigned k, i, part, uneven = test_next(5), program = test_next(4);
	memset(d, 0, sizeof(*d));
	p->on = p->program = 1;
	p->definition.PSCombinerCount = 1;
	p->fog = program == 1;
	/* the first colour and the texel; with fog; the first colour alone; both colours */
	p->definition.PSFinalCombinerInputsABCD = program == 1 ? 0x13080300 : program == 2 ? 0x00000004 : program == 3 ? 0x05040800 :
		0x08040001;
	p->definition.PSFinalCombinerInputsEFG = program == 2 ? 0x00001400 : 0x00001800;
	p->final_constants[0] = test_next(3) ? 0 : test_next(1u << 24);
	p->counts = &test_counts;
	p->blend = test_next(4) != 0;
	p->source_factor = factors[test_next(sizeof(factors) / 4)];
	p->destination_factor = factors[test_next(sizeof(factors) / 4)];
	p->operation = operations[test_next(sizeof(operations) / 4)];
	p->blend_color = test_next(1u << 30) * 4u;
	if (test_next(6) == 0)
	{
		p->alpha_test = 1;
		p->alpha_function = 0x200 + test_next(8);
		p->alpha_reference = test_next(256);
	}
	p->depth = test_next(5) ? 0 : 2;
	p->depth_function = 0x203;
	p->writes_depth = test_next(2);
	p->depth_near = 10.0f;
	p->depth_near_test = 10.0f - 10.0f / 1024.0f;
	p->depth_far = 16777215.0f;
	p->kill = program != 2 && test_next(8) == 0;
	d->texture = (int)test_next(TEST_TEXTURES);
	if (program != 2)
	{
		p->texture_modes[0] = 1;
		s->on = 1;
		s->kind = TEST_KIND;
		s->bits = (BYTE *)test_texels[d->texture];
		s->format = 6;
		s->swizzled = 1;   /* (a texture whose levels are kept worked out, so known to be of one colour) */
		s->address_u = s->address_v = 1;
		s->mag_filter = s->min_filter = 1 + test_next(2);
		s->mip_levels = 1;
		s->mips[0].width = s->mips[0].height = s->width = s->height = TEST_TEXELS;
		s->mips[0].pitch = s->pitch = TEST_TEXELS * 4;
		s->depth = s->levels = s->mips[0].depth = 1;
		s->size = s->slice = s->mips[0].size = s->mips[0].slice = TEST_TEXELS * TEST_TEXELS * 4;
		s->bytes = 4;
	}
	d->mask = masks[test_next(6)];
	d->fog_word = test_next(1u << 24);
	d->rounding = roundings[test_next(6)];
	d->holes = test_next(8) == 0;
	d->count = 2 * (1 + test_next(TEST_TRIANGLES / 2));
	for (k = 0; k < d->count; k += 2)
	{
		float size = test_next(3) ? 40.0f : 230.0f, x = TEST_WIDTH * (1.2f * test_part() - 0.1f) - size / 3;
		float y = TEST_HEIGHT * (1.2f * test_part() - 0.1f) - size / 3, wide = size * test_part(), high = size * test_part();
		float lean = test_next(2) ? 0.0f : 30.0f * (test_part() - 0.5f), color[2][4], far = 50.0f + 1000.0f * test_part(), fog = test_level();
		for (part = 0; part < 8; part++)
			color[part / 4][part % 4] = test_level();
		if (test_next(3) == 0)   /* whole columns and rows */
			x = floorf(x), y = floorf(y), wide = ceilf(wide), high = ceilf(high);
		for (i = 0; i < 6; i++)
		{
			struct port_triangle *t = &d->triangles[k + i / 3];
			unsigned corner = i < 3 ? i : i == 3 ? 0 : i - 2, at = i % 3, right = corner == 1 || corner == 2, low = corner >= 2;
			t->x[at] = x + (right ? wide : 0.0f) + (low ? lean : 0.0f);
			t->y[at] = y + (low ? high : 0.0f);
			t->w[at] = uneven == 1 && right ? far * 1.5f : far;
			t->z[at] = far;
			t->fog[at] = uneven == 2 && low ? fog * 0.5f : fog;
			for (part = 0; part < 4; part++)
			{
				t->color[at][part] = uneven == 3 && corner == 2 ? color[1][part] : color[0][part];
				t->specular[at][part] = uneven == 4 && corner == 1 ? color[0][part] : color[1][part];
			}
			t->texture[at][0][0] = right ? 7.0f : -2.0f;
			t->texture[at][0][1] = low ? 5.0f : 0.5f;
			t->texture[at][0][3] = 1.0f;
		}
	}
}

static void test_scene(int still, DWORD words[2][TEST_WORDS])
{
	struct port_target target;
	unsigned k;
	port_raster_finish();
	port_raster_still_value = still;
	memcpy(words, test_before, sizeof(test_before));
	memset(&target, 0, sizeof(target));
	target.bits = (BYTE *)words[0];
	target.width = TEST_WIDTH;
	target.height = TEST_HEIGHT;
	target.pitch = TEST_WIDTH * 4;
	target.format = 0x12;
	for (k = 0; k < TEST_DRAWS; k++)
	{
		struct test_draw *d = &test_draws[k];
		struct port_pixel_state pixel = d->pixel;
		pixel.depth_bits = (BYTE *)words[1];
		pixel.depth_pitch = TEST_WIDTH * 4;
		pixel.depth_width = TEST_WIDTH;
		pixel.depth_height = TEST_HEIGHT;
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
	unsigned scenes = argc > 1 ? (unsigned)atoi(argv[1]) : 200, s, k;
	unsigned long long wrong = 0, sum = 1469598103934665603ull;
	for (k = 0; k < TEST_TEXTURES; k++)
		for (s = 0; s < TEST_TEXELS * TEST_TEXELS; s++)
			test_texels[k][s] = k == 0 ? 0xffffffffu : k == 1 ? 0x80ffffffu : k == 2 ? 0x00000000u : k == 3 ? 0xff336699u :
				k == 4 ? 0x40c08040u : 0xff000000u + (s == 5) * 0x10u;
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
			fprintf(stderr, "still: scene %u differs with one colour a triangle\n", s);
		for (k = 0; k < 2 * TEST_WORDS; k++)
			sum = (sum ^ test_after[1][0][k]) * 1099511628211ull;
	}
	printf("still: %u scenes, %u draws, %llu pixels written in runs, %llu groups another way, sum %016llx, %llu wrong\n", scenes,
		scenes * TEST_DRAWS, test_runs, test_groups, sum, wrong);
	return wrong != 0;
}
