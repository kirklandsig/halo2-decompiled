/* port/speed/host/hidden_blocks_test.c: the hidden blocks of a triangle left
   out before its rows are walked (graphics_raster_hidden.c: the farthest depth word
   of each block of eight columns and rows), a host C test of
   port/speed/test.py's. It takes that file in whole.

   Each scene is one memory, color and depth, and a row of draws on it: meshes
   and large triangles before and behind what is there, some seen nearly from
   their edge, with six depth functions, depth writes on and off, the stencil
   with operations that keep and that change a word where a test fails, an
   alpha test, and between two draws now and then a part of the depth set by
   hand, nearer or farther, as a clear or a copy does. A scene is drawn three
   times: with the short way off, on, and on with its check, which tests every
   pixel left out for less or equal depth. The three memories must be the same
   to the last bit.

   Prints "hidden_blocks: <scenes> scenes, <draws> draws, <boxes> triangles
   made smaller or left out, <pixels> pixels of theirs, <wrong> wrong".
   The check counts a triangle's bounding box separately in each band
   where it shrinks or disappears. It counts all pixels removed from
   those boxes on the band's rows, even outside the triangle. */

#include <math.h>
#include <stdio.h>

#include "../../graphics/graphics_raster_hidden.c"
#include "test_random.h"
#include "test_target.h"

#define TEST_WIDTH 200
#define TEST_HEIGHT 160
#define TEST_WORDS (TEST_WIDTH * TEST_HEIGHT)
#define TEST_DRAWS 12
#define TEST_TRIANGLES 48

/* the values of port_raster_coarse_value, and how many there are */
enum test_coarse_mode { TEST_COARSE_OFF, TEST_COARSE_ON, TEST_COARSE_CHECK, TEST_COARSE_MODES };
/* the places of the check's three counts in port_raster_coarse_counts */
enum { TEST_TRIMMED_BOXES, TEST_SKIPPED_PIXELS, TEST_WRONG_PIXELS };

struct test_draw
{
	struct port_triangle triangles[TEST_TRIANGLES];
	struct port_pixel_state pixel;
	unsigned count;
	/* With SET, the depth words of a box (left, right, top, bottom, the last ones included) are set to WORD
	   before the draw. WORD has the depth in its upper 24 bits and the stencil in the lower 8. */
	int set, box[4];
	DWORD word;
};
static struct test_draw test_draws[TEST_DRAWS];
static DWORD test_before[2][TEST_WORDS], test_after[TEST_COARSE_MODES][2][TEST_WORDS];
static struct port_pixel_counts test_counts;

/* a distance from the eye between 10^LEAST and 10^MOST */
static float test_far(float least, float most)
{
	return powf(10.0f, least + (most - least) * test_part());
}

/* Fills D with a random draw: the box of depth words to set before it, the depth test, now and then an alpha
   test and the stencil, then the triangles. A draw has one to three triangles up to 400 pixels wide, or a mesh of
   triangles up to 60 or 14 pixels wide. NEAR sets the base distance from the eye. STEEP gives each triangle a
   one-in-four chance to run far into the depth, and THIN a one-in-six chance to be nearly a line. */
static void test_make_draw(struct test_draw *d)
{
	static DWORD const compare[] = { D3DCMP_LESSEQUAL, D3DCMP_LESSEQUAL, D3DCMP_LESSEQUAL, TEST_CMP_LESS,
		D3DCMP_EQUAL, D3DCMP_GREATER, D3DCMP_ALWAYS, D3DCMP_GREATEREQUAL };
	static DWORD const steps[] = { D3DSTENCILOP_KEEP, D3DSTENCILOP_KEEP, D3DSTENCILOP_KEEP,
		D3DSTENCILOP_REPLACE, PORT_PIXEL_STENCIL_INCREMENT_SATURATE, PORT_PIXEL_STENCIL_INVERT };
	struct port_pixel_state *p = &d->pixel;
	unsigned size_class = test_next(4), k, i, part;
	float size = size_class == 0 ? 400.0f : size_class == 1 ? 60.0f : 14.0f, near = test_far(2.0f, 6.5f);
	memset(d, 0, sizeof(*d));
	d->set = test_next(5) == 0;
	d->box[0] = (int)test_next(TEST_WIDTH);
	d->box[1] = d->box[0] + (int)test_next(TEST_WIDTH - (unsigned)d->box[0]);
	d->box[2] = (int)test_next(TEST_HEIGHT);
	d->box[3] = d->box[2] + (int)test_next(TEST_HEIGHT - (unsigned)d->box[2]);
	d->word = test_next(2) ? 0xffffff00u : (DWORD)test_far(1.5f, 6.5f) << 8 | test_next(256);
	test_first_color_alone(p);
	p->counts = &test_counts;
	p->depth = test_next(12) ? D3DZB_USEW : TEST_DEPTH_Z;
	p->depth_function = compare[test_next(8)];
	p->writes_depth = test_next(3) != 0;
	test_near_and_far(p);
	if (test_next(4) == 0)
		p->depth_far = 3.0e38f;
	if (test_next(4) == 0)
	{
		p->alpha_test = 1;
		p->alpha_function = D3DCMP_GREATER;
		p->alpha_reference = 100;
	}
	if (test_next(3) == 0)
	{
		p->stencil = 1;
		p->stencil_function = compare[test_next(8)];
		p->stencil_reference = test_next(256);
		p->stencil_mask = p->stencil_write_mask = 255;
		p->stencil_pass = steps[test_next(6)];
		p->stencil_fail = steps[test_next(6)];
		p->stencil_depth_fail = steps[test_next(6)];
	}
	d->count = size_class == 0 ? 1 + test_next(3) : 8 + test_next(TEST_TRIANGLES - 8);
	for (k = 0; k < d->count; k++)
	{
		struct port_triangle *t = &d->triangles[k];
		float x = TEST_WIDTH * (1.2f * test_part() - 0.1f), y = TEST_HEIGHT * (1.2f * test_part() - 0.1f);
		float own = near * (0.8f + 0.4f * test_part()), steep = test_next(4) ? 0.1f : 20.0f, thin = test_next(6) ? 1.0f : 0.02f;
		for (i = 0; i < 3; i++)
		{
			t->x[i] = x + size * (test_part() - 0.5f) * thin;
			t->y[i] = y + size * (test_part() - 0.5f);
			t->w[i] = own * (1.0f + steep * test_part());
			t->z[i] = 1000.0f + 16000000.0f * test_part();
			t->fog[i] = 1.0f;
			for (part = 0; part < 4; part++)
				t->color[i][part] = test_part();
		}
	}
}

static void test_scene(enum test_coarse_mode mode)
{
	DWORD (*words)[TEST_WORDS] = test_after[mode];
	struct port_target target = test_target_of(words[0], TEST_WIDTH, TEST_HEIGHT);
	unsigned k;
	port_raster_finish();
	port_raster_coarse_value = mode;
	memcpy(words, test_before, sizeof(test_before));
	for (k = 0; k < TEST_DRAWS; k++)
	{
		struct test_draw *d = &test_draws[k];
		struct port_pixel_state pixel = d->pixel;
		int row, column;
		if (d->set)
		{
			port_raster_finish();
			for (row = d->box[2]; row <= d->box[3]; row++)
				for (column = d->box[0]; column <= d->box[1]; column++)
					words[1][row * TEST_WIDTH + column] = d->word;
		}
		test_depth_in(&pixel, words[1], TEST_WIDTH, TEST_HEIGHT);
		port_raster(&target, d->triangles, d->count, 0, 0, TEST_WIDTH, TEST_HEIGHT, 0xffffffffu, &pixel);
	}
	port_raster_finish();
}

int main(int argc, char **argv)
{
	unsigned scenes = test_count_of(argc, argv, 300), s, k;
	enum test_coarse_mode mode;
	unsigned long long wrong = 0;
	for (s = 0; s < scenes; s++)
	{
		DWORD ground = test_next(3) ? 0xffffff00u : (DWORD)test_far(3.0f, 6.0f) << 8;
		for (k = 0; k < TEST_WORDS; k++)
		{
			test_before[0][k] = k * 2654435761u;
			test_before[1][k] = ground | (test_next(16) ? 0 : test_next(256));
		}
		for (k = 0; k < TEST_DRAWS; k++)
			test_make_draw(&test_draws[k]);
		for (mode = TEST_COARSE_OFF; mode < TEST_COARSE_MODES; mode++)
			test_scene(mode);
		for (mode = TEST_COARSE_ON; mode < TEST_COARSE_MODES; mode++)
			if (memcmp(test_after[mode], test_after[TEST_COARSE_OFF], sizeof(test_before)) != 0 && wrong++ < 5)
				fprintf(stderr, "hidden_blocks: scene %u differs with the short way at %u\n", s, (unsigned)mode);
	}
	wrong += port_raster_coarse_counts[TEST_WRONG_PIXELS];
	printf("hidden_blocks: %u scenes, %u draws, %lu triangles made smaller or left out, %lu pixels of theirs, %llu wrong\n", scenes,
		scenes * TEST_DRAWS, port_raster_coarse_counts[TEST_TRIMMED_BOXES],
		port_raster_coarse_counts[TEST_SKIPPED_PIXELS], wrong);
	return wrong != 0;
}
