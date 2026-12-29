/* port/speed/host/test_plain_draws.h: random draws of triangles that show
   their corners' colours, for the host tests of what a draw leaves alone. The
   test defines TEST_WIDTH and TEST_HEIGHT, its target's. */

#ifndef PORT_SPEED_TEST_PLAIN_DRAWS_H
#define PORT_SPEED_TEST_PLAIN_DRAWS_H

#include <stdio.h>

#include "test_random.h"
#include "test_target.h"

#define TEST_WORDS (TEST_WIDTH * TEST_HEIGHT)
#define TEST_WAITING 24      /* the queued draws between two waits */
#define TEST_TRIANGLES 40

static struct port_triangle test_triangles[TEST_TRIANGLES];
static unsigned test_count;
static struct port_pixel_state test_pixel;
static struct port_pixel_counts test_counts;
static DWORD test_mask;  /* the bits of a colour that the draw may write */
static int test_plain;   /* no pixel stage: the corners' colours alone */

/* Give pixel K a random color and a depth and stencil derived from its index.
   The color is bits of the generator's own state. The call of test_next only
   moves that state on. */
static inline __attribute__((always_inline)) void test_initial_pixel(DWORD before[2][TEST_WORDS], unsigned k)
{
	before[0][k] = test_state >> 9 & 0xffffffffu;
	test_next(2);
	before[1][k] = ((DWORD)(k * 2654435761u) & 0xffffff00u) | (k & 0xff);
}

/* corner I of T at a place, its depth and colours random */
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

/* Sets test_pixel, test_mask and test_plain at random. The depth test, the
   stencil and the channels written vary. The alpha test is off or keeps an
   alpha above 100. The blend is off or by alpha. One draw in eight has no
   pixel stage. */
static void test_random_state(void)
{
	static DWORD const compare[] = { D3DCMP_ALWAYS, D3DCMP_ALWAYS, D3DCMP_LESSEQUAL, D3DCMP_GREATER, TEST_CMP_LESS };
	static DWORD const steps[] = { D3DSTENCILOP_REPLACE, D3DSTENCILOP_KEEP, PORT_PIXEL_STENCIL_INCREMENT_SATURATE, PORT_PIXEL_STENCIL_INVERT, TEST_STENCIL_ZERO };
	memset(&test_pixel, 0, sizeof(test_pixel));
	test_first_colour_alone(&test_pixel);
	test_pixel.counts = &test_counts;
	test_plain = test_next(8) == 0;
	test_mask = test_next(4) ? 0xffffffffu : test_next(2) ? 0xffffffu : 0;
	if (test_next(3) == 0)
		test_blend_by_alpha(&test_pixel);
	if (test_next(4) == 0)
	{
		test_pixel.alpha_test = 1;
		test_pixel.alpha_function = D3DCMP_GREATER;
		test_pixel.alpha_reference = 100;
	}
	if (test_next(4))
	{
		test_pixel.depth = test_next(2) ? D3DZB_USEW : TEST_DEPTH_Z;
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
}

/* Builds a random rectangle or a set of independent triangles of varying
   sizes. The rectangle starts left of LEFT and above TOP and ends within
   the target or on its edge. LEFT and TOP must be positive and no larger
   than the target's width and height, respectively. */
static void test_draw(unsigned left, unsigned top)
{
	unsigned kind = test_next(4), k, i;
	int weighed = test_next(2);
	test_random_state();
	memset(test_triangles, 0, sizeof(test_triangles));
	if (kind == 0)
	{
		float x0 = test_next(2) ? 0.0f : (float)test_next(left), y0 = test_next(2) ? 0.0f : (float)test_next(top);
		float x1 = x0 + 1.0f + (float)test_next(TEST_WIDTH - (unsigned)x0), y1 = y0 + 1.0f + (float)test_next(TEST_HEIGHT - (unsigned)y0);
		float w = 100.0f + 1000.0f * test_part();
		test_count = 2;
		for (k = 0; k < 2; k++)
		{
			/* (its upper right half, then its lower left one) */
			test_corner(&test_triangles[k], 0, x0, y0, w);
			test_corner(&test_triangles[k], 1, x1, k ? y1 : y0, weighed ? w * 1.7f : w);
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

/* Draws into WORDS, with the color target first and the depth buffer second.
   Returns the number of pixels written, or zero if the draw stays in the
   queue. */
static unsigned long test_make(DWORD words[2][TEST_WORDS])
{
	struct port_target target = test_target_of(words[0], TEST_WIDTH, TEST_HEIGHT);
	test_depth_in(&test_pixel, words[1], TEST_WIDTH, TEST_HEIGHT);
	return port_raster(&target, test_triangles, test_count, 0, 0, TEST_WIDTH, TEST_HEIGHT, test_mask, test_plain ? NULL : &test_pixel);
}

#endif
