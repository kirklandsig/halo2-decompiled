/* port/speed/host/list_test.c: draws that wait for earlier ones, handed to
   the bands all the same (graphics_raster.c, "bands that wait, and threads
   that are called"), a host C test of port/speed/test.py's. It takes
   graphics_raster.c in whole and links with graphics_pixel.c (the things of
   other files they read are here).

   Each scene is one memory and a long row of draws, clears and copies in
   it. Targets, depth buffers and textures are places in that memory, in two
   pitches, and overlap each other: a draw reads what the one before it
   wrote (a whole picture the same way up, turned over or grown, or at a
   slant), writes what an earlier one still reads, or writes the same bytes
   laid out another way. Now and then the test waits for some memory and
   writes it itself, as the game does, and a second thread waits for the
   queue while the first one goes on. A scene is drawn at once, a draw
   after the other with no queue, then through the queue with the waiting
   bands, then with the hand-over that waits: the whole memory, the copies
   and the pixels counted must be the same.

   The number of threads, how long they look before they sleep and the rest
   are the settings the test is started with.

   Prints "list: <scenes> scenes, <draws> draws, <met> of them behind an
   earlier one they meet, <passes> behind some rows, <opened> bands opened,
   <slept> sleeps, <called> called, <waited> waits by a second thread,
   <wrong> wrong". */

#define _GNU_SOURCE   /* the clocks, for the settings that need one */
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

#define TEST_SIDE 128
#define TEST_BLOCK (TEST_SIDE * TEST_SIDE)           /* the words of one picture */
#define TEST_BLOCKS 6
#define TEST_DRAWS 240
#define TEST_COPIES 6
#define TEST_MESH 24
#define TEST_KIND 1                  /* a word a texel, alpha on top (graphics_pixel.c) */

struct test_memory
{
	DWORD words[TEST_BLOCKS * TEST_BLOCK], copies[TEST_COPIES][TEST_BLOCK];
};
static struct test_memory test_before, test_after[3];
static struct port_pixel_counts test_counts;

/* a picture's place: whole blocks, half a block on now and then, and one
   place in four with rows twice as long (half as many) */
struct test_place
{
	unsigned at, pitch, width, height;
};

static struct test_place test_place(int depth)
{
	struct test_place p;
	unsigned wide = test_next(4) == 0;
	/* (the depth buffers have the last two blocks, where a draw's target
	   never lies: a target over its own depth buffer has no one answer) */
	p.at = depth ? TEST_BLOCK * (TEST_BLOCKS - 2 + test_next(2)) :
		TEST_BLOCK / 2 * test_next(2 * (TEST_BLOCKS - 2) - 1);
	p.pitch = TEST_SIDE * 4 * (wide ? 2 : 1);
	p.width = TEST_SIDE * (wide ? 2 : 1);
	p.height = TEST_SIDE / (wide ? 2 : 1);
	return p;
}

static void test_target(struct port_target *target, DWORD *words, struct test_place p)
{
	memset(target, 0, sizeof(*target));
	target->bits = (BYTE *)(words + p.at);
	target->width = p.width;
	target->height = p.height;
	target->pitch = p.pitch;
	target->format = 0x12;
}

static void test_texture(struct port_sampler *s, DWORD *words, struct test_place p)
{
	memset(s, 0, sizeof(*s));
	s->on = 1;
	s->kind = TEST_KIND;
	s->format = 0x12;
	s->linear = 1;
	s->mip_levels = 1;
	s->mag_filter = s->min_filter = test_next(2) ? 2 : 1;
	s->address_u = s->address_v = test_next(3) ? 3 : 1;
	s->bits = (BYTE *)(words + p.at);
	s->mips[0].width = s->width = p.width;
	s->mips[0].height = s->height = p.height;
	s->mips[0].pitch = s->pitch = p.pitch;
	s->mips[0].size = s->mips[0].slice = s->size = s->slice = p.pitch * p.height;
	s->mips[0].depth = s->depth = s->levels = 1;
	s->bytes = 4;
}

/* a rectangle's two triangles, its texture's rectangle flat over it, or
   (TILTED) seen at a slant */
static void test_rectangle(struct port_triangle *t, float const at[4], float const texture[4], int tilted)
{
	float color[4], far = 1000.0f + 60000.0f * test_part();
	unsigned k, i, part, stage;
	for (part = 0; part < 4; part++)
		color[part] = 0.25f + 0.75f * test_part();
	for (k = 0; k < 2; k++)
		for (i = 0; i < 3; i++)
		{
			unsigned corner = k ? (i == 0 ? 0 : i + 1) : i, right = corner == 1 || corner == 2, low = corner >= 2;
			t[k].x[i] = at[right ? 2 : 0];
			t[k].y[i] = at[low ? 3 : 1];
			t[k].w[i] = tilted ? (low ? 40.0f : 160.0f) : 1.0f;
			t[k].z[i] = far;
			t[k].fog[i] = 0.5f;
			for (part = 0; part < 4; part++)
				t[k].color[i][part] = color[part];
			for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			{
				t[k].texture[i][stage][0] = texture[right ? 2 : 0];
				t[k].texture[i][stage][1] = texture[low ? 3 : 1];
				t[k].texture[i][stage][2] = 0;
				t[k].texture[i][stage][3] = 1.0f;
			}
		}
}

/* a scene, drawn with the queue as it is: every random number is drawn
   whatever way the draws go */
static unsigned long test_scene(struct test_memory *m, unsigned long long state)
{
	static struct port_triangle list[2 * TEST_MESH];
	struct test_place target_at = { 0, TEST_SIDE * 4, TEST_SIDE, TEST_SIDE }, before;
	struct port_pixel_state pixel;
	struct port_target target;
	unsigned long ticket = 0;
	unsigned n, k, copies = 0, count, stages, often;
	test_state = state;
	*m = test_before;
	often = 2 + test_next(8);
	port_target_counts.pixels = 0;
	for (n = 0; n < TEST_DRAWS; n++)
	{
		unsigned kind = test_next(40);
		before = target_at;
		if (test_next(often) == 0)
			target_at = test_place(0);
		test_target(&target, m->words, target_at);
		if (kind == 0)
		{
			/* the game's own write, after a wait for that memory alone */
			struct test_place p = test_place(0);
			DWORD *to = m->words + p.at + test_next(TEST_BLOCK / 2), word = test_next(0x10000) * 65521u;
			port_raster_wait_memory(to, 4000);
			for (k = 0; k < 1000; k++)
				to[k] = word + k * 257u;
			port_memory_epoch++;
			continue;
		}
		if (kind == 1 && target_at.pitch == TEST_SIDE * 4 && copies < TEST_COPIES)
		{
			if (!port_raster_copy(&target, m->copies[copies], &ticket))
			{
				port_raster_finish();
				memcpy(m->copies[copies], target.bits, sizeof(m->copies[0]));
			}
			copies++;
			continue;
		}
		if (kind <= 3)
		{
			DWORD x = test_next(target.width), y = test_next(target.height), color = test_next(0x10000) * 65537u;
			DWORD width = target.width - x, height = target.height - y, mask = test_next(2) ? 0xffffffffu : 0x00ff00ffu, i, j;
			if (!port_raster_clear(&target, x, y, width, height, mask, color))
			{
				port_raster_finish();
				for (j = y; j < y + height; j++)
					for (i = x; i < x + width; i++)
					{
						DWORD *at = (DWORD *)(target.bits + j * target.pitch) + i;
						*at = (*at & ~mask) | (color & mask);
					}
			}
			continue;
		}
		memset(&pixel, 0, sizeof(pixel));
		pixel.on = pixel.program = 1;
		pixel.definition.PSCombinerCount = 1;
		pixel.definition.PSFinalCombinerInputsABCD = 0x08040001;   /* the texel times the first colour, and a constant */
		pixel.definition.PSFinalCombinerInputsEFG = 0x00001800;
		pixel.counts = &test_counts;
		pixel.depth_near = 10.0f;
		pixel.depth_near_test = 10.0f - 10.0f / 1024.0f;
		pixel.depth_far = 16777215.0f;
		if (test_next(3) == 0)
		{
			pixel.blend = 1;
			pixel.source_factor = 0x302;
			pixel.destination_factor = 0x303;
			pixel.operation = 0x8006;
		}
		if (test_next(3) == 0)
		{
			struct test_place d = test_place(1);
			if (d.pitch == target_at.pitch)
			{
				pixel.depth = 1;
				pixel.depth_function = test_next(2) ? 0x203 : 0x207;
				pixel.writes_depth = test_next(3) != 0;
				pixel.depth_bits = (BYTE *)(m->words + d.at);
				pixel.depth_pitch = d.pitch;
				pixel.depth_width = d.width;
				pixel.depth_height = d.height;
			}
		}
		stages = test_next(6) ? 1 : 2;
		for (k = 0; k < stages; k++)
		{
			/* most often what the draw before wrote; else anything, the
			   depth buffers among it */
			struct test_place p = test_next(2) ? before : test_place(test_next(8) == 0);
			pixel.texture_modes[k] = 1;
			test_texture(&pixel.samplers[k], m->words, p);
		}
		if (test_next(3))
		{
			/* a pass: the whole target, or a part of it */
			float at[4] = { 0, 0, (float)target.width, (float)target.height };
			float from[4] = { 0, 0, (float)pixel.samplers[0].width, (float)pixel.samplers[0].height };
			if (test_next(3) == 0)
				for (k = 0; k < 4; k++)
					at[k] += (float)test_next(60) - 30.0f + (test_next(2) ? 0.25f : 0);
			if (test_next(3) == 0)
				for (k = 0; k < 4; k++)
					from[k] += (float)test_next(80) - 40.0f + 0.5f;
			if (test_next(6) == 0)
			{
				float low = from[1];
				from[1] = from[3];
				from[3] = low;
			}
			test_rectangle(list, at, from, test_next(5) == 0);
			count = 2;
		}
		else
		{
			/* a mesh of small rectangles */
			count = 1 + test_next(TEST_MESH);
			for (k = 0; k < count; k++)
			{
				float x = (float)target.width * test_part(), y = (float)target.height * test_part(), size = 2 + 20 * test_part();
				float at[4] = { x, y, x + size, y + size };
				float from[4] = { x / 2, y / 2, x / 2 + size, y / 2 + size };
				test_rectangle(list + 2 * k, at, from, test_next(3) == 0);
			}
			count *= 2;
		}
		port_raster(&target, list, count, 0, 0, target.width, target.height, 0xffffffffu, &pixel);
	}
	port_raster_finish();
	return (unsigned long)port_target_counts.pixels;
}

/* a second thread that waits for draws now and then while the first one
   queues them and waits itself, until TEST_ENDS */
static int test_ends;
static unsigned long test_waited;

static void *test_waits(void *argument)
{
	(void)argument;
	while (!__atomic_load_n(&test_ends, __ATOMIC_ACQUIRE))
	{
		struct timespec nap = { 0, 200000 };
		unsigned long queued = __atomic_load_n(&port_raster_queued_count, __ATOMIC_ACQUIRE);
		if ((long)(queued - __atomic_load_n(&port_raster_drawn_count, __ATOMIC_ACQUIRE)) > 0)
		{
			port_raster_copy_wait(queued);
			test_waited++;
		}
		nanosleep(&nap, NULL);
	}
	return NULL;
}

/* the processors that get a drawing thread: a PC's all, a phone's large ones */
static int test_fast_ones(void)
{
	static long const alike[4] = { 1024, 1024, 1024, 1024 }, phone[8] = { 290, 290, 290, 290, 780, 780, 780, 1024 };
	static long const two[8] = { 160, 160, 160, 160, 160, 160, 1024, 1024 }, near[4] = { 640, 640, 1024, 1024 };
	return port_raster_fast_ones(alike, 4) == 4 && port_raster_fast_ones(phone, 8) == 4 &&
		port_raster_fast_ones(two, 8) == 2 && port_raster_fast_ones(near, 4) == 4;
}

int main(int argc, char **argv)
{
	unsigned scenes = argc > 1 ? (unsigned)atoi(argv[1]) : 100, s, k, v, wrong = !test_fast_ones();
	pthread_t other;
	if (pthread_create(&other, NULL, test_waits, NULL) != 0)
		return 2;
	for (s = 0; s < scenes; s++)
	{
		unsigned long long state;
		for (k = 0; k < TEST_BLOCKS * TEST_BLOCK; k++)
			test_before.words[k] = k >= (TEST_BLOCKS - 2) * TEST_BLOCK ? 0x00c00000u + k * 977u % 0x400000u : k * 2654435761u;
		state = test_state;
		/* a draw after the other, no queue */
		port_raster_queue_mode = 1;
		test_scene(&test_after[0], state);
		/* the queue, the bands that wait and the hand-over that waits */
		port_raster_queue_mode = 3;
		for (v = 1; v < 3; v++)
		{
			port_pipe_list_value = v == 1;
			test_scene(&test_after[v], state);
			if (memcmp(&test_after[v], &test_after[0], sizeof(test_after[0])) != 0 && wrong++ < 5)
			{
				for (k = 0; k < sizeof(test_after[0]) / 4 && ((DWORD *)&test_after[v])[k] == ((DWORD *)&test_after[0])[k]; k++)
					;
				fprintf(stderr, "list: scene %u differs with the hand-over that %s, first at word %u\n", s,
					v == 1 ? "goes on" : "waits", k);
			}
		}
		test_state = state;
		for (k = 0; k < 7; k++)
			test_next(2);
	}
	__atomic_store_n(&test_ends, 1, __ATOMIC_RELEASE);
	/* (HALO2_PORT_RASTER_PIPE=check: what it found) */
	wrong += (unsigned)port_pipe_changed;
	pthread_join(other, NULL);
	printf("list: %u scenes, %u draws, %lu of them behind an earlier one they meet, %lu behind some rows, %lu bands opened, "
		"%lu sleeps, %lu called, %lu waits by a second thread, %u wrong\n", scenes, scenes * TEST_DRAWS,
		port_pipe_waited_meet, port_pipe_passes_count, port_pipe_opened, port_pipe_slept, port_pipe_called, test_waited, wrong);
	return wrong != 0;
}
