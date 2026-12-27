/* port/speed/host/half_rows_test.c: the setting that works out every second row
   of a scene, or every second column of those too (HALO2_PORT_RASTER_HALF). A
   host C test of port/speed/test.py's. It takes graphics_raster.c in whole, to
   turn the setting on and off.

   Each random draw is made twice on the same memory, whose rows are alike two
   by two: with the setting off, then on. The draws are a few triangles on a
   target of 400 rows, the least the setting works on. They are queued: a group
   with the setting off, then the same group with it on.

   The setting applies to draws with a pixel stage and a depth test unless
   the run uses "whole". In row mode the even rows must match the first draw
   in color, depth and stencil. Each odd row must match the even row above it.
   With "columns" the same rule also applies to pairs of columns.
   Draws outside these modes must match the first draw everywhere.

   Argument 1: how many draws. Behind it, one of
     whole    for a run whose other settings ask for a form of drawing that this
              one does not reach: every draw must be the first one's
     count    for a run without the queue, where each draw gives its count of
              pixels at once. It must be twice the count of the draw with the
              setting off through a stipple pattern that lets the even rows
              alone through
   and, alone or last,
     columns  the setting's second value. The even columns of the even rows are
              the first draw's, each pixel stands in two columns of two rows, and
              a count is four times that of the even columns of the even rows

   Prints "half_rows: <draws> draws, <of them> with every second row, <words>
   words changed, <wrong> wrong". The count includes changed color and depth
   words separately. */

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
static unsigned long long test_wrong, test_words_changed, test_halves, test_counted;
static int test_count_too;      /* "count": the draws' counts are compared as well */
static int test_whole;          /* "whole": a form the setting does not reach */
static int test_value = 1;      /* the setting's value: 2 with "columns" */

/* Return the even row's word, also taking the even column in two-column mode. */
static inline __attribute__((always_inline)) unsigned test_source_word(unsigned word)
{
	if (word / TEST_WIDTH % 2)
		word -= TEST_WIDTH;
	return test_value == 2 ? word & ~1u : word;
}

/* the memory M with the setting on against the draw with it off */
static void test_compare(struct test_memory const *m)
{
	unsigned k, bad = 0;
	int half = m->pixel.depth && !m->plain && !test_whole, part;
	test_halves += half;
	for (k = 0; k < TEST_WORDS; k++)
	{
		unsigned from = half ? test_source_word(k) : k;
		for (part = 0; part < 2; part++)
		{
			test_words_changed += m->half[part][k] != m->before[part][k];
			bad += m->half[part][k] != m->whole[part][from];
		}
	}
	if (bad && test_wrong++ < 5)
		fprintf(stderr, "half_rows: %u words of the target and the depth buffer wrong%s\n", bad, half ? "" : " (a whole draw)");
}

/* Restores the triangles and drawing state saved in M for the next call
   to test_make. */
static void test_again(struct test_memory const *m)
{
	memcpy(test_triangles, m->triangles, sizeof(test_triangles));
	test_pixel = m->pixel;
	test_mask = m->mask;
	test_count = m->count;
	test_plain = m->plain;
}

/* the stipple pattern that lets through what the setting works out: the even
   rows, or their even columns (the top bit is column 0) */
static DWORD test_rows[32];

/* Save a random draw and give both runs the same matching pairs of rows and, if requested, columns. */
static inline __attribute__((always_inline)) void test_prepare_draw(struct test_memory *m)
{
	unsigned w;
	test_draw(TEST_WIDTH - 8, TEST_HEIGHT - 8);
	memcpy(m->triangles, test_triangles, sizeof(m->triangles));
	m->pixel = test_pixel;
	m->mask = test_mask;
	m->count = test_count;
	m->plain = test_plain;
	for (w = 0; w < TEST_WORDS; w++)
	{
		unsigned above = test_source_word(w);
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
	memcpy(m->whole, m->before, sizeof(m->whole));
	memcpy(m->half, m->before, sizeof(m->half));
}

/* Queue a full-resolution draw for each set of buffers. */
static void test_draw_group(void)
{
	unsigned k;
	port_raster_half_value = 0;
	for (k = 0; k < TEST_WAITING; k++)
	{
		test_prepare_draw(&test_memories[k]);
		test_make(test_memories[k].whole);
	}
}

/* Replay the draw at the requested resolution and check immediate pixel counts against the stipple pattern. */
static inline __attribute__((always_inline)) void test_replay_draw(struct test_memory *m)
{
	unsigned long made, even;
	test_again(m);
	made = test_make(m->half);
	if (!test_count_too || !m->pixel.depth || m->plain)
		return;
	memcpy(test_other, m->before, sizeof(test_other));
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

int main(int argc, char **argv)
{
	unsigned draws = test_count_of(argc, argv, 480), d, k;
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
		test_draw_group();
		port_raster_finish();
		port_raster_half_value = test_value;
		for (k = 0; k < TEST_WAITING; k++)
			test_replay_draw(&test_memories[k]);
		port_raster_finish();
		for (k = 0; k < TEST_WAITING; k++)
			test_compare(&test_memories[k]);
	}
	if (test_count_too && !test_counted)
		test_wrong++;
	printf("half_rows: %u draws, %llu with every second row, %llu words changed, %llu wrong\n", d, test_halves, test_words_changed,
		test_wrong);
	return test_wrong != 0;
}
