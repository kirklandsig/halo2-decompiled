/* port/speed/host/stipple_test.c: the stipple pattern's holes in the
   software path (graphics_raster.c), a host C test of
   port/speed/test.py's. It links with the two stage files alone (the parts
   it reaches; the things of other files they read are here).

   Random draws of a few triangles (whole rectangles, slivers, meshes of
   small ones; flat or weighed through 1/w; with the depth test on or off,
   the stencil's operations, a blend, a mask of channels; one in eight with
   no pixel stage, which goes through the pattern too), each made twice
   on the same memory: with the stipple off, then with it on and a random
   pattern of 32 words (some with one hole, some with one pixel, some with
   none, some the game's own kind, four by four). With the pattern a pixel
   whose bit is set must have the first draw's bytes, colour, depth and
   stencil, and a hole what was there before: the word is the pixel's row
   modulo 32, the bit 31 less its column modulo 32, on the target, whatever
   triangle the pixel is in. The pixels it counts must be the first draw's
   without the holes'.

   The first draws are made at once; the others go into the queue, where a
   draw must keep the pattern it was queued with: the test sets another, or
   turns the stipple off, right after it, and reads the memory many draws
   later.

   Prints "stipple: <draws> draws at once, <pixels> pixels, <holes> holes;
   <draws> queued, <pixels> pixels, <holes> holes; <wrong> wrong". */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../graphics/graphics.h"
#include "../../runtime/host_memory.h"
#include "../../runtime/host_faults.h"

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
#define TEST_HEIGHT 112
#define TEST_WORDS (TEST_WIDTH * TEST_HEIGHT)
#define TEST_WAITING 24      /* the queued draws between two waits */
#define TEST_TRIANGLES 40

/* a draw's own memory: as it was, after the draw without the pattern and
   after the one with it (the colours, then the depth words) */
struct test_memory
{
	DWORD before[2][TEST_WORDS], whole[2][TEST_WORDS], holed[2][TEST_WORDS];
	DWORD pattern[32];
	unsigned long pixels, kept;
};
static struct test_memory test_memories[TEST_WAITING];
static struct port_triangle test_triangles[TEST_TRIANGLES];
static unsigned test_count;
static struct port_pixel_state test_pixel;
static struct port_pixel_counts test_counts;
static DWORD test_mask;
static int test_plain;   /* no pixel stage: the corners' colours alone */
static unsigned long long test_wrong, test_drawn[2], test_holes[2];

static void test_corner(struct port_triangle *t, int i, float x, float y, float w)
{
	int part;
	t->x[i] = x;
	t->y[i] = y;
	t->w[i] = w;
	t->z[i] = 1000.0f + 16000000.0f * test_part();
	for (part = 0; part < 4; part++)
	{
		t->color[i][part] = test_part();
		t->specular[i][part] = test_part();
	}
	t->fog[i] = 1.0f;
}

static void test_draw(void)
{
	static DWORD const compare[] = { 0x207, 0x207, 0x203, 0x204, 0x201 };
	static DWORD const steps[] = { 0x1e01, 0x1e00, 0x1e02, 0x150a, 0 };
	unsigned kind = test_next(4), k, i;
	int weighed = test_next(2);
	memset(&test_pixel, 0, sizeof(test_pixel));
	memset(test_triangles, 0, sizeof(test_triangles));
	/* a program whose last step gives the first colour and its alpha */
	test_pixel.on = 1;
	test_pixel.program = 1;
	test_pixel.definition.PSCombinerCount = 1;
	test_pixel.definition.PSFinalCombinerInputsABCD = 4;
	test_pixel.definition.PSFinalCombinerInputsEFG = 0x1400;
	test_pixel.counts = &test_counts;
	test_plain = test_next(8) == 0;
	test_mask = test_next(4) ? 0xffffffffu : test_next(2) ? 0xffffffu : 0;
	if (test_next(3) == 0)
	{
		test_pixel.blend = 1;
		test_pixel.source_factor = 0x302;
		test_pixel.destination_factor = 0x303;
		test_pixel.operation = 0x8006;
	}
	if (test_next(4) == 0)
	{
		test_pixel.alpha_test = 1;
		test_pixel.alpha_function = 0x204;
		test_pixel.alpha_reference = 100;
	}
	if (test_next(4))
	{
		test_pixel.depth = 1 + (int)test_next(2);
		test_pixel.depth_function = compare[test_next(5)];
		test_pixel.writes_depth = test_next(4) != 0;
		test_pixel.depth_near = test_pixel.depth_near_test = 0.0f;
		test_pixel.depth_far = 16777215.0f;
	}
	if (test_next(3) == 0)
	{
		test_pixel.stencil = 1;
		test_pixel.stencil_function = compare[test_next(5)];
		test_pixel.stencil_reference = test_next(256);
		test_pixel.stencil_mask = 255;
		test_pixel.stencil_write_mask = 255;
		test_pixel.stencil_pass = steps[test_next(5)];
		test_pixel.stencil_fail = steps[test_next(5)];
		test_pixel.stencil_depth_fail = steps[test_next(5)];
	}
	if (kind == 0)
	{
		/* the whole target, or a rectangle anywhere on it */
		float x0 = test_next(2) ? 0.0f : (float)test_next(100), y0 = test_next(2) ? 0.0f : (float)test_next(60);
		float x1 = x0 + 1.0f + (float)test_next(TEST_WIDTH - (unsigned)x0), y1 = y0 + 1.0f + (float)test_next(TEST_HEIGHT - (unsigned)y0);
		float w = 100.0f + 1000.0f * test_part();
		test_count = 2;
		for (k = 0; k < 2; k++)
		{
			test_corner(&test_triangles[k], 0, x0, y0, w);
			test_corner(&test_triangles[k], 1, k ? x1 : x1, k ? y1 : y0, weighed ? w * 1.7f : w);
			test_corner(&test_triangles[k], 2, k ? x0 : x1, y1, w);
		}
		return;
	}
	test_count = kind == 1 ? 1 + test_next(3) : 8 + test_next(TEST_TRIANGLES - 8);
	for (k = 0; k < test_count; k++)
	{
		float size = kind == 1 ? 300.0f : kind == 2 ? 30.0f : 6.0f, w = 100.0f + 1000.0f * test_part();
		float x = TEST_WIDTH * (1.2f * test_part() - 0.1f), y = TEST_HEIGHT * (1.2f * test_part() - 0.1f);
		for (i = 0; i < 3; i++)
			test_corner(&test_triangles[k], (int)i, x + size * (test_part() - 0.3f), y + size * (test_part() - 0.3f),
				weighed ? 100.0f + 1000.0f * test_part() : w);
	}
}

static void test_pattern(DWORD rows[32])
{
	unsigned k, kind = test_next(6), few = test_next(17);
	static unsigned char const cells[16] = { 0, 10, 8, 2, 5, 15, 7, 13, 4, 14, 3, 9, 1, 11, 12, 6 };
	for (k = 0; k < 32; k++)
		rows[k] = kind == 0 ? 0 : kind == 1 ? ~0u : (test_next(65536) << 16) | test_next(65536);
	if (kind == 0)
		rows[test_next(32)] = 1u << test_next(32);
	else if (kind == 1)
		rows[test_next(32)] ^= test_next(8) ? 1u << test_next(32) : 0;
	else if (kind == 2)
	{
		/* FEW pixels of each four by four */
		memset(rows, 0, 32 * sizeof(rows[0]));
		for (k = 0; k < 8 * few; k++)
			rows[cells[k / 8] / 4 + 4 * (k % 8)] |= 0x11111111u << (cells[k / 8] % 4);
	}
}

static struct port_target test_target_of(DWORD *words)
{
	struct port_target target;
	memset(&target, 0, sizeof(target));
	target.bits = (BYTE *)words;
	target.width = TEST_WIDTH;
	target.height = TEST_HEIGHT;
	target.pitch = TEST_WIDTH * 4;
	target.format = 0x12;
	return target;
}

static unsigned long test_make(DWORD words[2][TEST_WORDS])
{
	struct port_target target = test_target_of(words[0]);
	test_pixel.depth_bits = (BYTE *)words[1];
	test_pixel.depth_pitch = TEST_WIDTH * 4;
	test_pixel.depth_width = TEST_WIDTH;
	test_pixel.depth_height = TEST_HEIGHT;
	return port_raster(&target, test_triangles, test_count, 0, 0, TEST_WIDTH, TEST_HEIGHT, test_mask, test_plain ? NULL : &test_pixel);
}

/* the memory M against the draw without the pattern */
static void test_compare(struct test_memory const *m, int queued)
{
	unsigned k, bad = 0;
	for (k = 0; k < TEST_WORDS; k++)
	{
		unsigned column = k % TEST_WIDTH, row = k / TEST_WIDTH;
		int hole = !(m->pattern[row % 32] >> (31 - column % 32) & 1), part;
		for (part = 0; part < 2; part++)
		{
			if (m->whole[part][k] != m->before[part][k])
			{
				test_drawn[queued] += !hole;
				test_holes[queued] += hole;
			}
			bad += m->holed[part][k] != (hole ? m->before : m->whole)[part][k];
		}
	}
	if (bad && test_wrong++ < 5)
		fprintf(stderr, "stipple: %s: %u words of the target and the depth buffer wrong\n", queued ? "queued" : "at once", bad);
}

int main(int argc, char **argv)
{
	unsigned draws = argc > 1 ? (unsigned)atoi(argv[1]) : 2000, once = draws / 4, k, d, part;
	static DWORD patterns[2 * TEST_WAITING][32];
	for (d = 0; d < draws; d++)
	{
		unsigned slot = d < once ? 0 : (d - once) % TEST_WAITING;
		struct test_memory *m = &test_memories[slot];
		DWORD *pattern = patterns[slot];
		if (d == once)
			port_raster_finish();   /* from here on draws are queued */
		test_draw();
		test_pattern(pattern);
		memcpy(m->pattern, pattern, sizeof(m->pattern));
		for (k = 0; k < TEST_WORDS; k++)
		{
			m->before[0][k] = test_state >> 9 & 0xffffffffu;
			test_next(2);
			m->before[1][k] = ((DWORD)(k * 2654435761u) & 0xffffff00u) | (k & 0xff);
		}
		for (part = 0; part < 2; part++)
		{
			memcpy(m->whole[part], m->before[part], sizeof(m->whole[part]));
			memcpy(m->holed[part], m->before[part], sizeof(m->holed[part]));
		}
		/* off: a pattern that is there must do nothing */
		D3D__RenderState[D3DRS_STIPPLEENABLE] = 0;
		port_graphics.stipple = pattern;
		m->pixels = test_make(m->whole);
		D3D__RenderState[D3DRS_STIPPLEENABLE] = 1;
		m->kept = test_make(m->holed);
		if (d < once)
		{
			/* a draw of one triangle writes a pixel once: the pattern of one
			   that lets every pixel through, then its own, add up */
			if (test_count == 1)
			{
				DWORD turned[32], *own = pattern;
				unsigned long rest;
				for (k = 0; k < 32; k++)
					turned[k] = ~own[k];
				for (part = 0; part < 2; part++)
					memcpy(test_memories[1].whole[part], m->before[part], sizeof(m->whole[part]));
				port_graphics.stipple = turned;
				rest = test_make(test_memories[1].whole);
				if (m->kept + rest != m->pixels && test_wrong++ < 5)
					fprintf(stderr, "stipple: %lu pixels counted through the pattern and %lu through the other, not %lu\n",
						m->kept, rest, m->pixels);
			}
			test_compare(m, 0);
			continue;
		}
		/* queued: another pattern, none, or the stipple off, at once */
		if (test_next(2))
			port_graphics.stipple = test_next(2) ? patterns[TEST_WAITING + slot] : NULL;
		if (test_next(2))
			D3D__RenderState[D3DRS_STIPPLEENABLE] = 0;
		if (slot == TEST_WAITING - 1 || d + 1 == draws)
		{
			port_raster_finish();
			for (k = 0; k <= slot; k++)
				test_compare(&test_memories[k], 1);
		}
	}
	printf("stipple: %u draws at once, %llu pixels, %llu holes; %u queued, %llu pixels, %llu holes; %llu wrong\n", once,
		test_drawn[0], test_holes[0], draws - once, test_drawn[1], test_holes[1], test_wrong);
	return test_wrong != 0;
}
