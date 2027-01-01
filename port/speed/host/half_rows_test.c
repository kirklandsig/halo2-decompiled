/* port/speed/host/half_rows_test.c: the setting that works out every second row
   of a scene, or every second column of those too (HALO2_PORT_RASTER_HALF). A
   host C test of port/speed/test.py's. It takes graphics_raster.c in whole, to
   turn the setting on and off.

   Each random draw runs on separate copies of the same initial memory, whose
   rows are alike two by two. The setting is off first, then on. With "count",
   draws with a pixel stage and a depth test run a third time with stippling.
   The draws are a few triangles on a target of 400 rows, the least the
   setting works on. The test draws a group with the setting off, then
   the same group with it on. Draws can be queued after the first group.

   A fourth of the draws are lights: a texture, half of it black, added to the
   picture, so that many spans leave the colors as they were.

   The setting applies to draws with a pixel stage and a depth test unless
   the run uses "whole". In row mode the even rows must match the first draw
   in color, depth and stencil. Each odd row must match the even row above it.
   With "columns" the same rule also applies to pairs of columns.
   Draws outside these modes must match the first draw everywhere.

   The first argument gives the draw count, rounded up to a multiple of 24. It can be followed by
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
#include "../../graphics/graphics_plan.h"
#define TEST_WIDTH 96
#define TEST_HEIGHT 400
#include "test_plain_draws.h"

/* One draw and its memory. BEFORE, WHOLE and HALF are the memory as it was, after
   the draw with the setting off and after the one with it on (the colors, then the
   depth words). The other fields are the draw itself, which test_again sets up once
   more. */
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
/* what was found wrong; the words changed with the setting on; the draws that the setting reaches; and with "count"
   the pixels of the even rows, of which there must be some */
static unsigned long long test_wrong, test_words_changed, test_halves, test_counted;
static int test_count_too;      /* "count": the draws' counts are compared as well */
static int test_whole;          /* "whole": a form the setting does not reach */
static int test_value = 1;      /* the setting's value: 2 with "columns" */

/* Returns the index of the word that the word at index WORD must equal: the one in the even row, and with
   "columns" in the even column too. */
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
   rows, or their even columns (the first word is the lowest row, and the top
   bit of each byte its first column) */
static DWORD test_rows[32];

/* Makes the draw just made a light's: a texture in rows added to the picture. Every other stretch of 32 texels is black.
   There red, green and blue stay as they are, while the alpha, a depth or a stencil may still be written, in both rows.
   test_weighing_program in test_twice.h explains the words of a color program. */
static void test_as_light(void)
{
	static DWORD __attribute__((aligned(64))) texels[64 * 64];
	struct port_sampler *s = &test_pixel.samplers[0];
	D3DPIXELSHADERDEF *p = &test_pixel.definition;
	unsigned k, i;
	for (k = 0; k < 64 * 64; k++)
		texels[k] = k & 32 ? 0xff000000u : 0xff404040u + k;
	memset(s, 0, sizeof(*s));
	s->on = 1;
	s->kind = PORT_TEXEL_ARGB8888;
	s->bits = (BYTE *)texels;
	s->linear = 1;
	s->bytes = 4;
	s->width = s->height = 64;
	s->depth = 1;
	s->mip_levels = 1;
	test_levels_in_memory(s, 4);
	s->address_u = s->address_v = s->address_w = D3DTADDRESS_CLAMP;
	s->mag_filter = s->min_filter = D3DTEXF_POINT;
	test_pixel.texture_modes[0] = PORT_MODE_FLAT;
	memset(p, 0, sizeof(*p));
	p->PSCombinerCount = TEST_SEPARATE_CONSTANTS | 1;
	p->PSRGBInputs[0] = 0x08200000;        /* the texel by 1, */
	p->PSRGBOutputs[0] = 0xc0;             /* into R0 */
	test_add_light(&test_pixel);
	test_plain = 0;
	for (k = 0; k < test_count; k++)
		for (i = 0; i < 3; i++)
		{
			struct port_triangle *t = &test_triangles[k];
			t->texture[i][0][0] = 64.0f * test_part();
			t->texture[i][0][1] = 64.0f * test_part();
			t->texture[i][0][3] = 1.0f;
		}
}

/* Save a random draw and give both runs the same matching pairs of rows and, if requested, columns. */
static inline __attribute__((always_inline)) void test_prepare_draw(struct test_memory *m)
{
	unsigned w;
	test_draw(TEST_WIDTH - 8, TEST_HEIGHT - 8);
	if (test_next(4) == 0)
		test_as_light();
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
		test_initial_pixel(m->before, w);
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
		test_rows[31 - k] = k & 1 ? 0 : test_value == 2 ? 0xaaaaaaaau : ~(DWORD)0;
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
