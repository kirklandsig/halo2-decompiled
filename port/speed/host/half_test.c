/* port/speed/host/half_test.c: the setting that works out every second row
   of a scene (graphics_raster.c), a host C test of
   port/speed/test.py's. It takes the raster stage in whole, to turn the
   setting on and off, and links with the pixel stage; the things of other
   files they read are here.

   Random draws of a few triangles on a target of 400 rows (rectangles,
   slivers, meshes of small ones; with the depth test on or off, the
   stencil's operations, a blend, an alpha test, a mask of channels), each
   made twice on the same memory, whose rows are alike two by two: with the
   setting off, then on. With it on a draw with a depth test must leave the
   even rows as the first one does, the colour, the depth and the stencil,
   and every odd row as the even one above it; any other draw must leave
   every row as the first one does. The draws are queued, a group with the
   setting off and then the same with it on. Argument 2, "whole": the form
   run is one the setting does not reach, so every draw is the first one's.
   "count": the form run draws at once, so each draw's answer is its count
   of pixels, which must be twice that of the draw with the setting off
   through a stipple pattern that lets the even rows alone through.
   "columns", alone or after one of these: the setting's second
   value: the even columns of the even rows as the first draw leaves them,
   each pixel the same in two columns of two rows, and a count four times
   that of the pixels of even columns and rows.

   Prints "half: <draws> draws, <of them> with every second row, <pixels>
   pixels written, <wrong> wrong". */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

#define TEST_WIDTH 96
#define TEST_HEIGHT 400
#define TEST_WORDS (TEST_WIDTH * TEST_HEIGHT)
#define TEST_WAITING 24      /* the queued draws between two waits */
#define TEST_TRIANGLES 40

/* a draw's own memory: as it was, after the draw with the setting off and
   after the one with it on (the colours, then the depth words) */
struct test_memory
{
	DWORD before[2][TEST_WORDS], whole[2][TEST_WORDS], half[2][TEST_WORDS];
	struct port_triangle triangles[TEST_TRIANGLES];
	struct port_pixel_state pixel;
	DWORD mask;
	unsigned count;
	int plain;
};
static struct test_memory test_memories[TEST_WAITING];
static DWORD test_other[2][TEST_WORDS];
static struct port_triangle test_triangles[TEST_TRIANGLES];
static unsigned test_count;
static struct port_pixel_state test_pixel;
static struct port_pixel_counts test_counts;
static DWORD test_mask;
static int test_plain;   /* no pixel stage: the corners' colours alone */
static unsigned long long test_wrong, test_written, test_halves, test_counted;
static int test_count_too;   /* the draws' counts are compared as well */
static int test_whole;   /* a form the setting does not reach */
static int test_value = 1;   /* the setting's value: 2, every second column too */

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
		float x0 = test_next(2) ? 0.0f : (float)test_next(TEST_WIDTH - 8), y0 = test_next(2) ? 0.0f : (float)test_next(TEST_HEIGHT - 8);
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

/* the memory M with the setting on against the draw with it off */
static void test_compare(struct test_memory const *m)
{
	unsigned k, bad = 0;
	int half = m->pixel.depth && !m->plain && !test_whole, part;
	test_halves += half;
	for (k = 0; k < TEST_WORDS; k++)
		for (part = 0; part < 2; part++)
		{
			unsigned from = half && k / TEST_WIDTH % 2 ? k - TEST_WIDTH : k;
			if (half && test_value == 2)
				from -= from & 1;
			test_written += m->half[part][k] != m->before[part][k];
			bad += m->half[part][k] != m->whole[part][from];
		}
	if (bad && test_wrong++ < 5)
		fprintf(stderr, "half: %u words of the target and the depth buffer wrong%s\n", bad, half ? "" : " (a whole draw)");
}

/* the draw of memory M again, as it was made up */
static void test_again(struct test_memory const *m)
{
	memcpy(test_triangles, m->triangles, sizeof(test_triangles));
	test_pixel = m->pixel;
	test_mask = m->mask;
	test_count = m->count;
	test_plain = m->plain;
}

static DWORD test_rows[32];

int main(int argc, char **argv)
{
	unsigned draws = argc > 1 ? (unsigned)atoi(argv[1]) : 480, d, k, part;
	test_whole = argc > 2 && strcmp(argv[2], "whole") == 0;
	test_count_too = argc > 2 && strcmp(argv[2], "count") == 0;
	for (k = 2; k < (unsigned)argc; k++)
		if (strcmp(argv[k], "columns") == 0)
			test_value = 2;
	for (k = 0; k < 32; k++)
		test_rows[k] = k & 1 ? 0 : test_value == 2 ? 0xaaaaaaaau : ~(DWORD)0;
	port_graphics.stipple = test_rows;
	for (d = 0; d < draws; d += TEST_WAITING)
	{
		port_raster_half_value = 0;
		for (k = 0; k < TEST_WAITING; k++)
		{
			struct test_memory *m = &test_memories[k];
			unsigned w;
			test_draw();
			memcpy(m->triangles, test_triangles, sizeof(m->triangles));
			m->pixel = test_pixel;
			m->mask = test_mask;
			m->count = test_count;
			m->plain = test_plain;
			for (w = 0; w < TEST_WORDS; w++)
			{
				unsigned above = w / TEST_WIDTH % 2 ? w - TEST_WIDTH : w;
				if (test_value == 2)
					above -= above & 1;
				if (above != w)
				{
					m->before[0][w] = m->before[0][above];
					m->before[1][w] = m->before[1][above];
					continue;
				}
				m->before[0][w] = test_state >> 9 & 0xffffffffu;
				test_next(2);
				m->before[1][w] = ((DWORD)(w * 2654435761u) & 0xffffff00u) | (w & 0xff);
			}
			for (part = 0; part < 2; part++)
			{
				memcpy(m->whole[part], m->before[part], sizeof(m->whole[part]));
				memcpy(m->half[part], m->before[part], sizeof(m->half[part]));
			}
			test_make(m->whole);
		}
		port_raster_finish();
		port_raster_half_value = test_value;
		for (k = 0; k < TEST_WAITING; k++)
		{
			struct test_memory *m = &test_memories[k];
			unsigned long made, even;
			test_again(m);
			made = test_make(m->half);
			if (!test_count_too || !m->pixel.depth || m->plain)
				continue;
			for (part = 0; part < 2; part++)
				memcpy(test_other[part], m->before[part], sizeof(test_other[part]));
			test_again(m);
			port_raster_half_value = 0;
			D3D__RenderState[D3DRS_STIPPLEENABLE] = 1;
			even = test_make(test_other);
			D3D__RenderState[D3DRS_STIPPLEENABLE] = 0;
			port_raster_half_value = test_value;
			test_counted += even;
			if (made != 2 * (unsigned long)test_value * even && test_wrong++ < 5)
				fprintf(stderr, "half: %lu pixels counted, the even ones are %lu\n", made, even);
		}
		port_raster_finish();
		for (k = 0; k < TEST_WAITING; k++)
			test_compare(&test_memories[k]);
	}
	if (test_count_too && !test_counted)
		test_wrong++;
	printf("half: %u draws, %llu with every second row, %llu pixels written, %llu wrong\n", d, test_halves, test_written,
		test_wrong);
	return test_wrong != 0;
}
