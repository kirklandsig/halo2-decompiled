/* port/speed/host/stipple_test.c: the holes of the stipple pattern in the
   software drawing (graphics_raster.c). A host C test of port/speed/test.py's.

   Each random draw runs on separate copies of the same initial memory,
   first with the stipple off, then with a random pattern of 32 words.
   An immediate draw of one triangle runs again with the inverse pattern.
   A pixel whose bit is set must have the
   first draw's bytes, color, depth and stencil; a hole must have what was there
   before. The bottom row comes first. Each word starts with the leftmost
   byte, each byte with its highest bit (graphics/docs/picture_rules.md).
   For an immediate draw of one triangle, the pixel
   counts through the pattern and its inverse must add up to the count
   without the pattern.

   The draws are a few triangles in many states (test_plain_draws.h), one in
   eight of them with no pixel stage, as those go through the pattern too.

   The first quarter of the draws is made at once. The others can go into the queue,
   where a draw must keep the pattern it was queued with. The test sometimes sets
   another pattern, clears it or turns the stipple off right after a draw.
   It checks the memory at the end of each batch.

   Argument 1: how many draws.

   Prints "stipple: <draws> draws at once, <pixels> pixels, <holes> holes;
   <draws> queued, <pixels> pixels, <holes> holes; <wrong> wrong".
   The printed pixel and hole totals count words that change without the
   pattern. A pixel contributes twice if both its color and depth words
   change. */

#define TEST_WIDTH 208
#define TEST_HEIGHT 112
#include "test_plain_draws.h"

/* a draw's own memory: as it was, after the draw without the pattern and
   after the one with it (the colors, then the depth words) */
struct test_memory
{
	DWORD before[2][TEST_WORDS], whole[2][TEST_WORDS], holed[2][TEST_WORDS];
	DWORD pattern[32];
	unsigned long pixels, kept;
};
static struct test_memory test_memories[TEST_WAITING];
static unsigned long long test_wrong, test_drawn[2], test_holes[2];

/* Fills ROWS with a random pattern: one pixel alone (kind 0), one hole or none
   (1), some pixels of each four by four, as the game's own has them (2), or any
   bits. CELLS is the order in which the 16 pixels of a four by four are set,
   the same as the game's. Each number is 4 times the pixel's row plus its bit. */
static void test_pattern(DWORD rows[32])
{
	unsigned k, kind = test_next(6), few = test_next(17);
	static unsigned char const cells[16] = { 0, 10, 8, 2, 5, 15, 7, 13, 4, 14, 3, 9, 1, 11, 12, 6 };
	for (k = 0; k < 32; k++)
		rows[k] = kind == 0 ? 0 : kind == 1 ? ~0u : test_word();
	if (kind == 0)
		rows[test_next(32)] = 1u << test_next(32);
	else if (kind == 1)
		rows[test_next(32)] ^= test_next(8) ? 1u << test_next(32) : 0;
	else if (kind == 2)
	{
		memset(rows, 0, 32 * sizeof(rows[0]));
		for (k = 0; k < 8 * few; k++)
			rows[cells[k / 8] / 4 + 4 * (k % 8)] |= 0x11111111u << (cells[k / 8] % 4);
	}
}

/* Checks M against the draw without the pattern. A pixel that the pattern keeps
   must have that draw's words, and a hole the words from before. The words that
   the draw without the pattern changed are added to test_drawn or test_holes,
   at the index QUEUED. A draw with any wrong word adds 1 to test_wrong. */
static void test_compare(struct test_memory const *m, int queued)
{
	unsigned k, bad = 0;
	for (k = 0; k < TEST_WORDS; k++)
	{
		unsigned column = k % TEST_WIDTH, row = k / TEST_WIDTH;
		unsigned bit = 8 * (column % 32 / 8) + 7 - column % 8;
		int hole = !(m->pattern[31 - row % 32] >> bit & 1), part;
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
	unsigned draws = test_count_of(argc, argv, 2000), once = draws / 4, k, d;
	static DWORD patterns[2 * TEST_WAITING][32];
	for (d = 0; d < draws; d++)
	{
		unsigned slot = d < once ? 0 : (d - once) % TEST_WAITING;
		struct test_memory *m = &test_memories[slot];
		DWORD *pattern = patterns[slot];
		if (d == once)
			port_raster_finish();   /* the first wait: draws can be queued from here on */
		test_draw(100, 60);
		test_pattern(pattern);
		memcpy(m->pattern, pattern, sizeof(m->pattern));
		for (k = 0; k < TEST_WORDS; k++)
			test_initial_pixel(m->before, k);
		memcpy(m->whole, m->before, sizeof(m->before));
		memcpy(m->holed, m->before, sizeof(m->before));
		/* off: a pattern that is there must do nothing */
		D3D__RenderState[D3DRS_STIPPLEENABLE] = 0;
		port_graphics.stipple = pattern;
		m->pixels = test_make(m->whole);
		D3D__RenderState[D3DRS_STIPPLEENABLE] = 1;
		m->kept = test_make(m->holed);
		if (d < once)
		{
			/* a draw of one triangle writes a pixel once, so its pixels
			   through the pattern and those through its inverse are all
			   of them. The second slot is free until draws are queued */
			if (test_count == 1)
			{
				DWORD turned[32];
				unsigned long rest;
				for (k = 0; k < 32; k++)
					turned[k] = ~pattern[k];
				memcpy(test_memories[1].whole, m->before, sizeof(m->before));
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
