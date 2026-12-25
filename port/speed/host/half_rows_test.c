/* port/speed/host/half_rows_test.c: the setting that works out every second
   row of a scene, a host C test of port/speed/test.py's. It takes
   graphics_raster.c in whole, to turn the setting on and off.

   Random draws of a few triangles on a target of 400 rows (rectangles,
   slivers, meshes of small ones; with the depth test on or off, the stencil's
   operations, a blend, an alpha test, a mask of channels), each made twice on
   the same memory, whose rows are alike two by two: with the setting off, then
   on. With it on a draw with a depth test must leave the even rows as the
   first one does, the colour, the depth and the stencil, and every odd row as
   the even one above it; any other draw must leave every row as the first one
   does. The draws are queued, a group with the setting off and then the same
   with it on. Argument 2, "whole": the form run is one the setting does not
   reach, so every draw is the first one's. "count": the form run draws at
   once, so each draw's answer is its count of pixels, which must be twice that
   of the draw with the setting off through a stipple pattern that lets the
   even rows alone through. "columns", alone or after one of these: the
   setting's second value: the even columns of the even rows as the first draw
   leaves them, each pixel the same in two columns of two rows, and a count
   four times that of the pixels of even columns and rows.

   Prints "half_rows: <draws> draws, <of them> with every second row, <pixels>
   pixels written, <wrong> wrong". */

#include "../../graphics/graphics_raster.c"
#define TEST_WIDTH 96
#define TEST_HEIGHT 400
#include "test_plain_draws.h"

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
static unsigned long long test_wrong, test_written, test_halves, test_counted;
static int test_count_too;   /* the draws' counts are compared as well */
static int test_whole;   /* a form the setting does not reach */
static int test_value = 1;   /* the setting's value: 2, every second column too */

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
		fprintf(stderr, "half_rows: %u words of the target and the depth buffer wrong%s\n", bad, half ? "" : " (a whole draw)");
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
	unsigned draws = test_count_of(argc, argv, 480), d, k, part;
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
			test_draw(TEST_WIDTH - 8, TEST_HEIGHT - 8);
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
				fprintf(stderr, "half_rows: %lu pixels counted, the even ones are %lu\n", made, even);
		}
		port_raster_finish();
		for (k = 0; k < TEST_WAITING; k++)
			test_compare(&test_memories[k]);
	}
	if (test_count_too && !test_counted)
		test_wrong++;
	printf("half_rows: %u draws, %llu with every second row, %llu pixels written, %llu wrong\n", d, test_halves, test_written,
		test_wrong);
	return test_wrong != 0;
}
