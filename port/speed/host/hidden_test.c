/* port/speed/host/hidden_test.c: the hidden blocks of a triangle left out
   before its rows are walked (graphics_raster.c: the farthest
   depth word of each block of eight columns and rows), a host C test of
   port/speed/test.py's. It takes graphics_raster.c in whole and links with
   graphics_pixel.c (the things of other files they read are here).

   Each scene is one memory, colour and depth, and a row of draws on it:
   meshes and large triangles before and behind what is there, some seen
   nearly from their edge, with every depth function, depth writes on and
   off, the stencil with operations that keep and that change a word where
   a test fails, an alpha test, and between two draws now and then a part of
   the depth set by hand, nearer or farther, as a clear or a copy does. A
   scene is drawn three times: with the short way off, on, and on with its
   check, which puts every pixel left out through the test itself. The
   three memories must be the same to the last bit.

   Prints "hidden: <scenes> scenes, <draws> draws, <boxes> triangles made
   smaller or left out, <pixels> pixels of theirs, <wrong> wrong". */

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

#define TEST_WIDTH 200
#define TEST_HEIGHT 160
#define TEST_WORDS (TEST_WIDTH * TEST_HEIGHT)
#define TEST_DRAWS 12
#define TEST_TRIANGLES 48

struct test_draw
{
	struct port_triangle triangles[TEST_TRIANGLES];
	struct port_pixel_state pixel;
	unsigned count;
	int set, box[4];        /* before the draw: the depth words of a box set to WORD */
	DWORD word;
};
static struct test_draw test_draws[TEST_DRAWS];
static DWORD test_before[2][TEST_WORDS], test_after[3][2][TEST_WORDS];
static struct port_pixel_counts test_counts;

/* a distance from the eye between 10^LEAST and 10^MOST */
static float test_far(float least, float most)
{
	return powf(10.0f, least + (most - least) * test_part());
}

static void test_make_draw(struct test_draw *d)
{
	static DWORD const compare[] = { 0x203, 0x203, 0x203, 0x201, 0x202, 0x204, 0x207, 0x206 };
	static DWORD const steps[] = { 0x1e00, 0x1e00, 0x1e00, 0x1e01, 0x1e02, 0x150a };
	struct port_pixel_state *p = &d->pixel;
	unsigned kind = test_next(4), k, i, part;
	float size = kind == 0 ? 400.0f : kind == 1 ? 60.0f : 14.0f, near = test_far(2.0f, 6.5f);
	memset(d, 0, sizeof(*d));
	d->set = test_next(5) == 0;
	d->box[0] = (int)test_next(TEST_WIDTH);
	d->box[1] = d->box[0] + (int)test_next(TEST_WIDTH - (unsigned)d->box[0]);
	d->box[2] = (int)test_next(TEST_HEIGHT);
	d->box[3] = d->box[2] + (int)test_next(TEST_HEIGHT - (unsigned)d->box[2]);
	d->word = test_next(2) ? 0xffffff00u : (DWORD)test_far(1.5f, 6.5f) << 8 | test_next(256);
	/* a program whose last step gives the first colour and its alpha */
	p->on = p->program = 1;
	p->definition.PSCombinerCount = 1;
	p->definition.PSFinalCombinerInputsABCD = 4;
	p->definition.PSFinalCombinerInputsEFG = 0x1400;
	p->counts = &test_counts;
	p->depth = test_next(12) ? 2 : 1;
	p->depth_function = compare[test_next(8)];
	p->writes_depth = test_next(3) != 0;
	p->depth_near = 10.0f;
	p->depth_near_test = 10.0f - 10.0f / 1024.0f;
	p->depth_far = test_next(4) ? 16777215.0f : 3.0e38f;
	if (test_next(4) == 0)
	{
		p->alpha_test = 1;
		p->alpha_function = 0x204;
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
	d->count = kind == 0 ? 1 + test_next(3) : 8 + test_next(TEST_TRIANGLES - 8);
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

static void test_scene(int value, DWORD words[2][TEST_WORDS])
{
	struct port_target target;
	unsigned k;
	port_raster_finish();
	port_raster_coarse_value = value;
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
		int row, column;
		if (d->set)
		{
			port_raster_finish();
			for (row = d->box[2]; row <= d->box[3]; row++)
				for (column = d->box[0]; column <= d->box[1]; column++)
					words[1][row * TEST_WIDTH + column] = d->word;
		}
		pixel.depth_bits = (BYTE *)words[1];
		pixel.depth_pitch = TEST_WIDTH * 4;
		pixel.depth_width = TEST_WIDTH;
		pixel.depth_height = TEST_HEIGHT;
		port_raster(&target, d->triangles, d->count, 0, 0, TEST_WIDTH, TEST_HEIGHT, 0xffffffffu, &pixel);
	}
	port_raster_finish();
}

int main(int argc, char **argv)
{
	unsigned scenes = argc > 1 ? (unsigned)atoi(argv[1]) : 300, s, k, v;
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
		for (v = 0; v < 3; v++)
			test_scene((int)v, test_after[v]);
		for (v = 1; v < 3; v++)
			if (memcmp(test_after[v], test_after[0], sizeof(test_after[0])) != 0 && wrong++ < 5)
				fprintf(stderr, "hidden: scene %u differs with the short way at %u\n", s, v);
	}
	wrong += port_raster_coarse_counts[2];
	printf("hidden: %u scenes, %u draws, %lu triangles made smaller or left out, %lu pixels of theirs, %llu wrong\n", scenes,
		scenes * TEST_DRAWS, port_raster_coarse_counts[0], port_raster_coarse_counts[1], wrong);
	return wrong != 0;
}
