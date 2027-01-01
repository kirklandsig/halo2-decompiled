/* port/speed/host/waiting_bands_test.c checks that the queue can assign
   draws to bands while they still wait for earlier draws. See "bands that
   wait" in graphics_bands.c. This host C test for port/speed/test.py
   includes the queue's source files directly.

   Start at main. It calls test_fast_ones to check which processors count
   toward the drawing thread limit. It then calls test_scene twice with
   the same starting memory and random seed, first with the queue off
   and then with it on.

   Each scene is one memory and a long row of draws, clears and copies in it.
   Targets, depth buffers and textures are places in that memory, in two
   pitches, and overlap each other: a draw reads what the one before it wrote
   (a whole picture the same way up, turned over or grown, or at a slant),
   writes what an earlier one still reads, or writes the same bytes laid out
   another way. Now and then the test waits for some memory and writes it
   itself, as the game does, and a second thread waits for the queue while the
   first one goes on. A draw in twelve is made while a visibility test counts
   and has to answer its pixels at once. A scene is drawn at once, a draw after
   the other with no queue, then through the queue: the whole memory, the
   copies, those answers and all the pixels counted must be the same.

   The number of threads, how long they look before they sleep and the rest are
   the settings the test is started with. With HALO2_PORT_RASTER_QUEUE=notes
   the queue's notes come at the end.

   Argument 1: how many scenes.
   Argument 2 asks for a limit of that many allowed processors.
   In automatic mode with 2 to 16 workers, all start active. After the
   first device sleep, the last worker is active only while the device's
   thread reports that it sleeps. The worker checks the limit between
   calls for work.
   With argument 3 three
   of four requests for a list's memory are refused while the draws go through
   the queue. A draw refused a place is made at once, in pieces if its
   own buffer cannot hold the whole list. No draw may be lost.

   Prints "waiting_bands: <scenes> scenes, <draws> draws, <met> draws waiting
   for a whole earlier draw, <passes> draws depending on specific rows,
   <opened> bands opened, <slept> sleeps, <called> called, <waited> waits
   by a second thread, <wrong> wrong". The draw total includes
   clears, copies and direct writes. Each draw counts at most once in
   each of <met> and <passes>. A draw counts in <passes> even if the rows
   are ready when needed. <opened> is how often a waiting band was opened
   again. <slept> and <called> are how often a thread went to sleep and was
   called back to work. */

#define _GNU_SOURCE   /* the clocks, for the settings that need one */
#include <math.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>

static void *test_malloc(size_t bytes);

#define malloc(bytes) test_malloc(bytes)
#include "../../graphics/graphics_queue_triangles.c"
#undef malloc
#include "../../graphics/graphics_queue.c"
#include "../../graphics/graphics_bands.c"
#include "../../graphics/graphics_meets.c"
#include "../../graphics/graphics_threads.c"
#include "../../graphics/graphics_plan.h"
#include "test_random.h"
#include "test_target.h"

#define TEST_SIDE 128
#define TEST_BLOCK (TEST_SIDE * TEST_SIDE)           /* the words of one picture */
#define TEST_BLOCKS 6
#define TEST_DRAWS 240
#define TEST_COPIES 6
#define TEST_MESH 40
#define TEST_POLL_NANOSECONDS 200000

struct test_memory
{
	DWORD words[TEST_BLOCKS * TEST_BLOCK], copies[TEST_COPIES][TEST_BLOCK];
	DWORD answers[TEST_DRAWS], pixels;   /* of the draws a visibility test counts, and of all together */
};
static struct test_memory test_before, test_after[2];
static struct port_pixel_counts test_counts;

/* Stands in for malloc where the queue's triangles ask for memory. While test_refuses is set it refuses three requests of
   four, so a draw that gets no place in the queue may find no memory when it is made at once either. */
static int test_refuses;
static unsigned test_asked, test_refused;

static void *test_malloc(size_t bytes)
{
	if (test_refuses && test_asked++ % 4)
	{
		test_refused++;
		return NULL;
	}
	return malloc(bytes);
}

/* whether a visibility test counts now */
static unsigned long test_counting;

unsigned long port_visibility_serial(void)
{
	return test_counting;
}

/* a picture's place: whole blocks, half a block on now and then, and one
   place in four with rows twice as long (half as many). AT is the number of
   its first word in the memory, PITCH a row's bytes, WIDTH and HEIGHT are in
   pixels */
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

static void test_texture(struct port_sampler *s, DWORD *words, struct test_place p)
{
	memset(s, 0, sizeof(*s));
	s->on = 1;
	s->kind = PORT_TEXEL_ARGB8888;
	s->format = TEST_LINEAR_ARGB8888;
	s->linear = 1;
	s->mip_levels = 1;
	s->mag_filter = s->min_filter = test_next(2) ? D3DTEXF_LINEAR : D3DTEXF_POINT;
	s->address_u = s->address_v = test_next(3) ? D3DTADDRESS_CLAMP : D3DTADDRESS_WRAP;
	s->bits = (BYTE *)(words + p.at);
	s->width = p.width;
	s->height = p.height;
	s->depth = 1;
	s->bytes = 4;
	test_levels_in_memory(s, 4);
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

/* the game's own write, after a wait for that memory alone */
static void test_own_write(struct test_memory *m)
{
	struct test_place p = test_place(0);
	DWORD *to = m->words + p.at + test_next(TEST_BLOCK / 2), word = test_next(0x10000) * 65521u;
	unsigned k;
	unsigned const words = 1000;
	port_raster_wait_memory(to, words * sizeof(*to));
	for (k = 0; k < words; k++)
		to[k] = word + k * 257u;
	port_memory_epoch++;
}

/* Copy the whole target through the queue. If the queue declines the
   copy, wait for all draws to finish and copy the target directly.
   The next function uses the same fallback for a partial clear. */
static void test_copy(struct port_target *target, DWORD *to)
{
	unsigned long ticket = 0;
	if (!port_raster_copy(target, to, &ticket))
	{
		port_raster_finish();
		memcpy(to, target->bits, TEST_BLOCK * sizeof(*to));
	}
}

static void test_clear(struct port_target *target)
{
	DWORD x = test_next(target->width), y = test_next(target->height), color = test_next(0x10000) * 65537u;
	DWORD width = target->width - x, height = target->height - y, mask = test_next(2) ? 0xffffffffu : 0x00ff00ffu, i, j;
	if (port_raster_clear(target, x, y, width, height, mask, color))
		return;
	port_raster_finish();
	for (j = y; j < y + height; j++)
		for (i = x; i < x + width; i++)
		{
			DWORD *at = (DWORD *)(target->bits + j * target->pitch) + i;
			*at = (*at & ~mask) | (color & mask);
		}
}

/* a draw's state: a texel times the first color plus a zero constant.
   Each texture can be the previous target (BEFORE) or a random place,
   including a depth buffer */
static void test_random_state(struct test_memory *m, struct port_pixel_state *p, struct test_place target, struct test_place before)
{
	unsigned k, stages;
	memset(p, 0, sizeof(*p));
	p->on = p->program = 1;
	p->definition.PSCombinerCount = 1;
	p->definition.PSFinalCombinerInputsABCD = 0x08040001;
	p->definition.PSFinalCombinerInputsEFG = 0x00001800;
	p->counts = &test_counts;
	test_near_and_far(p);
	if (test_next(3) == 0)
		test_blend_by_alpha(p);
	if (test_next(3) == 0)
	{
		struct test_place d = test_place(1);
		if (d.pitch == target.pitch)
		{
			p->depth = TEST_DEPTH_Z;
			p->depth_function = test_next(2) ? D3DCMP_LESSEQUAL : D3DCMP_ALWAYS;
			p->writes_depth = test_next(3) != 0;
			test_depth_in(p, m->words + d.at, d.width, d.height);
		}
	}
	stages = test_next(6) ? 1 : 2;
	for (k = 0; k < stages; k++)
	{
		struct test_place of = test_next(2) ? before : test_place(test_next(8) == 0);
		p->texture_modes[k] = PORT_MODE_FLAT;
		test_texture(&p->samplers[k], m->words, of);
	}
}

/* a pass, over the whole target or a part of it, with the whole texture or a
   part, now and then turned over; two triangles */
static unsigned test_random_pass(struct port_triangle *list, struct port_target const *target, struct port_sampler const *s)
{
	float at[4] = { 0, 0, (float)target->width, (float)target->height };
	float from[4] = { 0, 0, (float)s->width, (float)s->height };
	unsigned k;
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
	return 2;
}

/* a mesh of small rectangles; its triangles */
static unsigned test_random_mesh(struct port_triangle *list, struct port_target const *target)
{
	unsigned const count = 1 + test_next(TEST_MESH);
	unsigned k;
	for (k = 0; k < count; k++)
	{
		float x = (float)target->width * test_part(), y = (float)target->height * test_part(), size = 2 + 20 * test_part();
		float at[4] = { x, y, x + size, y + size };
		float from[4] = { x / 2, y / 2, x / 2 + size, y / 2 + size };
		test_rectangle(list + 2 * k, at, from, test_next(3) == 0);
	}
	return 2 * count;
}

/* the device's thread asleep for a moment, as it is until a blank of the display */
static void test_sleep(void)
{
	struct timespec const nap = { 0, TEST_POLL_NANOSECONDS };
	port_raster_device_sleeps(1);
	nanosleep(&nap, NULL);
	port_raster_device_sleeps(0);
}

/* a scene, drawn with the queue as it is: every random number is drawn
   whatever way the draws go */
static void test_scene(struct test_memory *m, unsigned long long state)
{
	static struct port_triangle list[2 * TEST_MESH];
	struct test_place target_at = { 0, TEST_SIDE * 4, TEST_SIDE, TEST_SIDE }, before;
	struct port_pixel_state pixel;
	struct port_target target;
	unsigned n, copies = 0, often;
	test_state = state;
	*m = test_before;
	often = 2 + test_next(8);
	port_target_counts.pixels = 0;
	for (n = 0; n < TEST_DRAWS; n++)
	{
		unsigned const kind = test_next(40);
		before = target_at;
		if (test_next(often) == 0)
			target_at = test_place(0);
		target = test_target_of(m->words + target_at.at, target_at.width, target_at.height);
		if (test_next(12) == 0)
			test_sleep();
		if (test_refuses && n % 4 == 0)   /* (a place keeps its memory, and would soon ask for none) */
		{
			port_queued_triangles_free(&port_raster_at_once);
			port_raster_lists_empty(NULL);
		}
		if (kind == 0)
			test_own_write(m);
		else if (kind == 1 && target_at.pitch == TEST_SIDE * 4 && copies < TEST_COPIES)
			test_copy(&target, m->copies[copies++]);
		else if (kind <= 3)
			test_clear(&target);
		else
		{
			unsigned long written;
			unsigned count;
			test_random_state(m, &pixel, target_at, before);
			count = test_next(3) ? test_random_pass(list, &target, &pixel.samplers[0]) : test_random_mesh(list, &target);
			test_counting = test_next(12) == 0;
			written = port_raster(&target, list, count, 0, 0, target.width, target.height, 0xffffffffu, &pixel);
			if (test_counting)
				m->answers[n] = (DWORD)written;
			m->pixels += (DWORD)written;
			test_counting = 0;
		}
	}
	port_raster_finish();
	m->pixels += (DWORD)port_target_counts.pixels;
}

/* a second thread that waits for draws now and then while the first one
   queues them and waits itself, until test_ends */
static int test_ends;
static unsigned long test_waited;

static void *test_waits(void *argument)
{
	(void)argument;
	while (!__atomic_load_n(&test_ends, __ATOMIC_ACQUIRE))
	{
		struct timespec nap = { 0, TEST_POLL_NANOSECONDS };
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

/* Check four groups of processors. Return true if each count matches
   the number of processors at least half as fast as the fastest one. */
static int test_fast_ones(void)
{
	static long const alike[4] = { 1024, 1024, 1024, 1024 }, phone[8] = { 290, 290, 290, 290, 780, 780, 780, 1024 };
	static long const two[8] = { 160, 160, 160, 160, 160, 160, 1024, 1024 }, near[4] = { 640, 640, 1024, 1024 };
	return port_raster_fast_ones(alike, 4) == 4 && port_raster_fast_ones(phone, 8) == 4 &&
		port_raster_fast_ones(two, 8) == 2 && port_raster_fast_ones(near, 4) == 4;
}

/* Try to limit the program to COUNT of its allowed processors, or all
   of them if there are fewer. Remove the thread count setting so the
   drawing chooses how many threads to start. */
static void test_hold_to(unsigned count)
{
	cpu_set_t allowed, held;
	int i;
	unsetenv("HALO2_PORT_RASTER_THREADS");   /* (the emulator's runs ask for a count) */
	CPU_ZERO(&held);
	if (sched_getaffinity(0, sizeof(allowed), &allowed) != 0)
		return;
	for (i = 0; i < CPU_SETSIZE && (unsigned)CPU_COUNT(&held) < count; i++)
		if (CPU_ISSET(i, &allowed))
			CPU_SET(i, &held);
	sched_setaffinity(0, sizeof(held), &held);
}

/* Return true if the active limit ranges from all but one thread to all threads and now excludes the last one.
   With fewer than two threads there is none to park, and the answer is true. */
static int test_last_thread_lent(void)
{
	return port_pipe_threads < 2 || (port_pipe_active == port_pipe_threads - 1 &&
		port_pipe_follow_least == port_pipe_threads - 1 && port_pipe_follow_most == port_pipe_threads);
}

int main(int argc, char **argv)
{
	unsigned scenes = test_count_of(argc, argv, 100), s, k, wrong = !test_fast_ones();
	unsigned long slept, called;
	int const held = argc > 2, refuses = argc > 3;
	pthread_t other;
	if (held)
		test_hold_to((unsigned)atoi(argv[2]));
	port_raster_queue_on();   /* (its setting read, before the modes set here) */
	if (pthread_create(&other, NULL, test_waits, NULL) != 0)
		return 2;
	for (s = 0; s < scenes; s++)
	{
		unsigned long long state;
		for (k = 0; k < TEST_BLOCKS * TEST_BLOCK; k++)
			test_before.words[k] = k >= (TEST_BLOCKS - 2) * TEST_BLOCK ? 0x00c00000u + k * 977u % 0x400000u : k * 2654435761u;
		state = test_state;
		port_raster_queue_mode = PORT_QUEUE_OFF;
		test_scene(&test_after[0], state);
		port_raster_queue_mode = PORT_QUEUE_ON;
		test_refuses = refuses;
		test_scene(&test_after[1], state);
		test_refuses = 0;
		if (memcmp(&test_after[1], &test_after[0], sizeof(test_after[0])) != 0 && wrong++ < 5)
		{
			BYTE const *immediate = (BYTE const *)&test_after[0], *queued = (BYTE const *)&test_after[1];
			for (k = 0; k < sizeof(test_after[0]) && immediate[k] == queued[k]; k++)
				;
			fprintf(stderr, "waiting_bands: scene %u differs through the queue, first at word %u\n", s, (unsigned)(k / sizeof(DWORD)));
		}
		/* (the next scene starts seven random numbers after this one's start) */
		test_state = state;
		for (k = 0; k < 7; k++)
			test_next(2);
	}
	__atomic_store_n(&test_ends, 1, __ATOMIC_RELEASE);
	if (port_raster_queue_notes)
		port_raster_notes();
	/* (HALO2_PORT_RASTER_PIPE=check: what it found) */
	wrong += (unsigned)port_pipe_totals.check_failures;
	if (refuses && test_refused < 10 * scenes)
	{
		fprintf(stderr, "waiting_bands: only %u lists refused\n", test_refused);
		wrong++;
	}
	if (held && !test_last_thread_lent())
	{
		fprintf(stderr, "waiting_bands: %u threads, at work %u, between %u and %u\n", port_pipe_threads, port_pipe_active,
			port_pipe_follow_least, port_pipe_follow_most);
		wrong++;
	}
	pthread_join(other, NULL);
	/* The drawing workers are detached. They can still go to sleep after the last draw. */
	pthread_mutex_lock(&port_pipe_lock);
	slept = port_pipe_slept;
	called = port_pipe_called;
	pthread_mutex_unlock(&port_pipe_lock);
	printf("waiting_bands: %u scenes, %u draws, %lu draws waiting for a whole earlier draw, %lu draws depending on specific rows, "
		"%lu bands opened, %lu sleeps, %lu called, %lu waits by a second thread, %u wrong\n", scenes, scenes * TEST_DRAWS,
		port_pipe_totals.whole_waits, port_pipe_totals.row_waits, port_pipe_opened,
		slept, called, test_waited, wrong);
	return wrong != 0;
}
