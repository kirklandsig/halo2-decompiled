/* port/graphics/graphics_queue.c: the software drawing's queue, as the
   device's thread sees it: it puts draws, clears and copies in, goes on with
   the game, and waits only where it has to.

   The device waits through port_raster_wait (graphics_target.c), which calls
   port_raster_finish below, before anything reads or writes memory a draw may
   still write, or reads what a draw counts. So a draw can be queued:
   port_raster copies it (its target's description, its triangles, its
   rectangle and mask, its pixel state and whatever else it can depend on) and
   returns, and the drawing threads draw the queued draws in the order they
   came (graphics_bands.c).

   Every pixel is the same as when the draw is drawn at once: the same code
   works on copies of the same values in the same environment, the draws in
   the same order, and nothing else touches the memory before a wait.

   HALO2_PORT_RASTER_QUEUE: unset or 1, draws are queued; notes, and lines of
   counts on the error output now and then; check, and each stage's bytes
   compared when the draw is handed over; 0, each draw drawn at once by the
   device's own thread. That thread also draws every draw before the device's
   first wait: until then it may be a device without waits. And it waits for a
   queued draw right away where it needs the draw's answer: a visibility test
   counts and takes its count now, or the drawing backend's check keeps its map
   of close calls (port_close_map).

   A queued draw's pixels go to the device's count of the software path's
   pixels (port_target_counts.pixels, to which the device adds port_raster's
   answer: 0 for a queued draw) at the wait that follows it. */

#define _GNU_SOURCE

#include <fenv.h>
#include <math.h>
#include <pthread.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_visibility.h"
#include "graphics_queue.h"

struct port_raster_queued port_raster_queue[PORT_RASTER_QUEUE_DRAWS];
unsigned long port_raster_queued_count, port_raster_drawn_count;
unsigned long port_raster_queue_written;
pthread_mutex_t port_raster_queue_lock = PTHREAD_MUTEX_INITIALIZER;
/* a draw done, for a thread that cannot help while it waits; how many sleep
   (the queue's lock held) */
static pthread_cond_t port_raster_queue_room = PTHREAD_COND_INITIALIZER;
static unsigned port_raster_room_waits;

/* the places that must be free before a device's thread that found none goes
   on: with one alone it would stop again for the next draw */
#define PORT_RASTER_QUEUE_FREED 32

static int port_raster_queue_mode;   /* 0 not decided yet, 1 off, 2 on once a wait has come, 3 on */
int port_raster_queue_notes;
static int port_raster_queue_check;

/* the draw filled in the queue's next place and not in the queue yet ("small
   draws joined"), put into it by whatever comes next */
static int port_raster_held;
static void port_raster_held_out(void);

/* for the notes: the waits for every draw, those that found draws in the
   queue, and the draws that waited for a free place; the clears, copies and
   swizzled targets' rows queued; the waits for some memory alone, those that
   found a draw on it, and the queued draws they left undrawn; the stages
   turned to a copy (port_raster_own_read); the draws that joined another */
static unsigned long port_raster_queue_finishes, port_raster_queue_waits, port_raster_queue_full, port_raster_queue_clears,
	port_raster_queue_copies, port_raster_queue_swizzled, port_raster_queue_memory_asked, port_raster_queue_waits_memory,
	port_raster_queue_memory_left, port_raster_own_copies, port_raster_joined;
/* the check's: stages compared, changed while queued, passed over because a
   queued draw writes them; draws whose fog colour the game changed meanwhile */
static unsigned long port_raster_queue_checked, port_raster_queue_changed, port_raster_queue_fed,
	port_raster_queue_fog_changed;
/* with the notes, the wall time (ns) spent in the waits that did wait: for
   every queued draw, for the draws on some memory alone, and for a free place;
   and when the queue began, for the time they are a share of */
enum { PORT_WAIT_ALL, PORT_WAIT_MEMORY, PORT_WAIT_PLACE, PORT_WAIT_KINDS };
static unsigned long long port_raster_wait_ns[PORT_WAIT_KINDS], port_raster_wait_since_ns;

/* the triangles the places' lists have room for now, the most they had, and
   the times they were given back at the bound. A place keeps its list from
   draw to draw, so without a bound each would grow to the longest it ever
   held, hundreds of millions of bytes together, in a program with 32-bit
   addresses. Past KEPT a place whose list is over four times what its next
   draw needs gives the rest back. Past MOST, which only draws of thousands of
   triangles one after the other reach, the queue is drawn to its end and every
   other place's list is given back before a list grows */
static unsigned long port_raster_lists_room, port_raster_lists_longest, port_raster_lists_emptied;
#define PORT_RASTER_LISTS_KEPT ((128u << 20) / sizeof(struct port_triangle))
#define PORT_RASTER_LISTS_MOST ((256u << 20) / sizeof(struct port_triangle))

/* ---- the parts of a pixel state a draw reads ----

   A queued draw's pixel state (2,952 bytes) is copied into the draw's place
   on the device's thread, and out of it into the band's own copy for every
   band of every draw. Three quarters of it are the four stages' tables of
   16 levels, of which a stage that is on reads its mip_levels first ones
   and a stage that is off none (each reader brings its level below
   mip_levels first, and tests the stage's ON before anything else). So the cache lines that hold
   only levels no reader reaches are left out of both copies. The copy into
   the place goes past the caches, as the triangles' does
   (port_raster_list_copy): the device's thread does not read the place
   again, and the lines were last in the drawing threads' caches.

   HALO2_PORT_RASTER_KEEP: unset or 1, this; 0, the whole state both
   times; check, this, with every line left out filled with 0xa5 bytes, so
   a reader that did reach one would draw something else. */
static int port_raster_keep_mode = -1;

static __attribute__((noinline)) int port_raster_keep_read(void)
{
	char const *asked = getenv("HALO2_PORT_RASTER_KEEP");
	port_raster_keep_mode = asked && !strcmp(asked, "0") ? 0 : asked && !strcmp(asked, "check") ? 2 : 1;
	return port_raster_keep_mode;
}

/* the lines of the state from FROM up to TO (whole lines of 64 bytes from
   the state's start), STREAM: past the caches (OUT at a line's start) */
static inline __attribute__((always_inline)) void port_raster_state_lines(char *out, char const *in, size_t from,
	size_t to, int stream)
{
	for (; from < to; from += 64)
	{
		__m128i a = _mm_loadu_si128((__m128i const *)(in + from)), b = _mm_loadu_si128((__m128i const *)(in + from + 16));
		__m128i c = _mm_loadu_si128((__m128i const *)(in + from + 32)), d = _mm_loadu_si128((__m128i const *)(in + from + 48));
		if (stream)
		{
			_mm_stream_si128((__m128i *)(out + from), a);
			_mm_stream_si128((__m128i *)(out + from + 16), b);
			_mm_stream_si128((__m128i *)(out + from + 32), c);
			_mm_stream_si128((__m128i *)(out + from + 48), d);
		}
		else
		{
			_mm_storeu_si128((__m128i *)(out + from), a);
			_mm_storeu_si128((__m128i *)(out + from + 16), b);
			_mm_storeu_si128((__m128i *)(out + from + 32), c);
			_mm_storeu_si128((__m128i *)(out + from + 48), d);
		}
	}
}

static inline __attribute__((always_inline)) void port_raster_state_parts(struct port_pixel_state *to,
	struct port_pixel_state const *from, int stream)
{
	size_t const lines = sizeof(*from) & ~(size_t)63;
	size_t done = 0, stage;
	int check = port_raster_keep_mode == 2;
	for (stage = 0; stage <= PORT_TEXTURE_STAGES; stage++)
	{
		/* the part up to the stage's last level read, then from the next
		   stage's first word; the last part from after the stages */
		size_t begin = stage ? offsetof(struct port_pixel_state, samplers) + stage * sizeof(struct port_sampler) : 0;
		size_t end = sizeof(*from);
		if (stage < PORT_TEXTURE_STAGES)
		{
			struct port_sampler const *s = &from->samplers[stage];
			DWORD levels = !s->on ? 0 : s->mip_levels < PORT_SAMPLER_LEVELS ? s->mip_levels : PORT_SAMPLER_LEVELS;
			end = offsetof(struct port_pixel_state, samplers) + stage * sizeof(struct port_sampler) +
				offsetof(struct port_sampler, mips) + levels * sizeof(struct port_sampler_level);
		}
		begin &= ~(size_t)63;
		end = (end + 63) & ~(size_t)63;
		if (begin < done)
			begin = done;
		if (end > lines)
			end = lines;
		if (check && begin > done)
			memset((char *)to + done, 0xa5, begin - done);
		if (begin < end)
		{
			port_raster_state_lines((char *)to, (char const *)from, begin, end, stream);
			done = end;
		}
	}
	/* the bytes after the last whole line */
	memcpy((char *)to + lines, (char const *)from + lines, sizeof(*from) - lines);
}

/* into a place (at a line's start), and from it into a band's copy */
static __attribute__((noinline)) void port_raster_state_keep(struct port_pixel_state *to,
	struct port_pixel_state const *from)
{
	if (!(port_raster_keep_mode < 0 ? port_raster_keep_read() : port_raster_keep_mode))
	{
		*to = *from;
		return;
	}
	port_raster_state_parts(to, from, 1);
	/* (seen before the place is published: port_raster_place_filled) */
	_mm_sfence();
}

void port_raster_state_take(struct port_pixel_state *to, struct port_pixel_state const *from)
{
	if (port_raster_keep_mode > 0)
		port_raster_state_parts(to, from, 0);
	else
		*to = *from;
}

/* ---- the queue's check: what a draw reads must not change while it waits ---- */

/* whether the BYTES from BITS on and the LENGTH from OTHER on share any */
static int port_raster_overlap(BYTE const *bits, size_t bytes, BYTE const *other, size_t length)
{
	return bits && other && bits < other + length && other < bits + bytes;
}

/* 1 when a stage's bytes meet memory a queued draw writes (its target's
   rows, its depth buffer's): an earlier draw in the queue can then change
   them before the draw is drawn, as it would have drawn into them first
   without the queue, so the check passes over such a stage */
static int port_raster_stage_fed(struct port_sampler const *sampler, size_t bytes)
{
	unsigned long n;
	for (n = port_raster_drawn_count; n != port_raster_queued_count; n++)
	{
		struct port_raster_queued const *q = &port_raster_queue[n % PORT_RASTER_QUEUE_DRAWS];
		if (port_raster_overlap(sampler->bits, bytes, q->target.bits, (size_t)q->target.pitch * q->target.height) ||
			(q->pixel_on && port_raster_overlap(sampler->bits, bytes, q->pixel.depth_bits,
				(size_t)q->pixel.depth_pitch * q->pixel.depth_height)))
			return 1;
	}
	return 0;
}

/* (FNV-1a) */
unsigned long long port_raster_stage_hash(struct port_pixel_state const *pixel, unsigned stage)
{
	struct port_sampler const *sampler = &pixel->samplers[stage];
	unsigned long long hash = 1469598103934665603ull;
	size_t end, i;
	if (!sampler->on || !sampler->bits)
		return 0;
	end = port_raster_stage_bytes(sampler);
	for (i = 0; i < end; i++)
		hash = (hash ^ sampler->bits[i]) * 1099511628211ull;
	if (sampler->palette)
		for (i = 0; i < 256; i++)
			hash = (hash ^ sampler->palette[i]) * 1099511628211ull;
	return hash;
}

/* a draw's stages hashed as it is queued: 1 for one that a queued draw feeds */
static void port_raster_hashes(struct port_raster_queued *q, struct port_pixel_state const *pixel)
{
	unsigned stage;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_sampler const *s = &pixel->samplers[stage];
		q->hashes[stage] = s->on && s->bits && port_raster_stage_fed(s, port_raster_stage_bytes(s)) ? 1 :
			port_raster_stage_hash(pixel, stage);
	}
}

/* the queue's check of a draw as it is handed over: the bytes
   its stages read, and whether the game has set another fog colour since
   the draw was queued (the colour the draw reads is the one it was queued
   with: port_pixel_fog_hold) */
void port_raster_queue_checks(struct port_raster_queued const *q, unsigned long number)
{
	unsigned stage;
	DWORD now;
	if (!port_raster_queue_check || !q->pixel_on)
		return;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		if (q->hashes[stage] == 1)
		{
			port_raster_queue_fed++;
			continue;
		}
		port_raster_queue_checked++;
		if (port_raster_stage_hash(&q->pixel, stage) != q->hashes[stage] && ++port_raster_queue_changed <= 20)
			fprintf(stderr, "raster queue check: draw %lu, stage %u: the bytes it reads changed while it "
				"was queued\n", number, stage);
	}
	port_pixel_fog_hold(0, 0);
	now = port_pixel_fog_word();
	if (q->pixel.program && now != q->fog_word)
		port_raster_queue_fog_changed++;
}

/* ---- a visibility test's pixels counted in the queue's order ----

   While a visibility test counts (graphics_visibility.c: the game's lens
   flares), port_raster's answer is the draw's own count, so without this
   the draw waits for every queued draw and is drawn at once, and the
   device's thread stands still until the queue is empty. A level's frame
   ends several tests, and the game reads each result two frames later.

   port_raster_visibility_later(1) tells this file that the device takes
   such counts later (graphics_visibility.c calls it at each test's clear
   while the software path alone draws, and passes 0 whenever the Vulkan
   one is on; the call does not look at which backend draws). port_raster
   then queues a test's draw like any other, with the test's serial, and
   answers 0; port_raster_visibility_queued, asked right after, answers 1
   once for it, so the device adds no count and waits for nothing. The
   draw's pixels, added up over its bands when it is counted done, are the
   count port_raster would have answered: the same draws before it, the
   same tests on the same words. port_raster_visibility_read gives the
   counts of the draws done, in their order, one a call (1 when it gave
   one); port_raster_visibility_wait waits for the last queued draw of a
   test (0: of any) first. A draw is queued so only with a pixel state (a
   test's draws have the depth test on).

   HALO2_PORT_RASTER_VISIBILITY: unset or 1, this; 0, a test's draw drawn
   at once; check, this, and each such draw that writes nothing (no
   colour, no depth, no stencil: the flares') drawn at once as well, after
   every queued draw, its count compared with the queued one's. The counts
   go with the queue's notes. */
#define PORT_RASTER_VISIBILITY_OUT 512   /* counts kept: more than the queue's draws */
static struct port_raster_visibility
{
	unsigned long serial, number, pixels;
	int done;
} port_raster_visibility_outs[PORT_RASTER_VISIBILITY_OUT];
/* the counts asked for (the device's thread moves it on) and given back
   (the device's thread), and the next to be filled (as draws are counted
   done, in their order, with the queue's lock held) */
static unsigned long port_raster_visibility_asked, port_raster_visibility_given, port_raster_visibility_filled;
static int port_raster_visibility_on, port_raster_visibility_last;
static int port_raster_visibility_mode = -1;
/* the notes: the waits for a test's counts that did wait; the check's:
   counts compared, and different */
static unsigned long port_raster_visibility_waited, port_raster_visibility_checked, port_raster_visibility_different;

void port_raster_visibility_later(int on)
{
	if (port_raster_visibility_mode < 0)
	{
		char const *asked = getenv("HALO2_PORT_RASTER_VISIBILITY");
		port_raster_visibility_mode = asked && !strcmp(asked, "0") ? 0 : asked && !strcmp(asked, "check") ? 2 : 1;
	}
	port_raster_visibility_on = on && port_raster_visibility_mode;
}

int port_raster_visibility_queued(void)
{
	int last = port_raster_visibility_last;
	port_raster_visibility_last = 0;
	return last;
}

void port_raster_visibility_done(unsigned long pixels)
{
	struct port_raster_visibility *v =
		&port_raster_visibility_outs[port_raster_visibility_filled++ % PORT_RASTER_VISIBILITY_OUT];
	v->pixels = pixels;
	__atomic_store_n(&v->done, 1, __ATOMIC_RELEASE);
}

int port_raster_visibility_read(unsigned long *serial, unsigned long *pixels)
{
	struct port_raster_visibility *v;
	if (port_raster_visibility_given == port_raster_visibility_asked)
		return 0;
	v = &port_raster_visibility_outs[port_raster_visibility_given % PORT_RASTER_VISIBILITY_OUT];
	if (!__atomic_load_n(&v->done, __ATOMIC_ACQUIRE))
		return 0;
	*serial = v->serial;
	*pixels = v->pixels;
	port_raster_visibility_given++;
	return 1;
}

/* ---- the device's waits ---- */

void port_raster_drawn_told(void)
{
	if (port_raster_room_waits)
		pthread_cond_broadcast(&port_raster_queue_room);
}

/* the device's thread until the draws before FIRST are drawn: it draws with
   the other threads meanwhile. There is one place for a thread that does; a
   second one that waits at the same time (a resource another of the game's
   threads gives back) sleeps until then */
static void port_raster_wait_drawn(unsigned long first)
{
	static int taken;
	while (!port_pipe_reached(&first))
	{
		int none = 0;
		if (__atomic_compare_exchange_n(&taken, &none, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
		{
			port_pipe_wait(first);
			__atomic_store_n(&taken, 0, __ATOMIC_RELEASE);
			continue;
		}
		pthread_mutex_lock(&port_raster_queue_lock);
		port_raster_room_waits++;
		if (!port_pipe_reached(&first))
			pthread_cond_wait(&port_raster_queue_room, &port_raster_queue_lock);
		port_raster_room_waits--;
		pthread_mutex_unlock(&port_raster_queue_lock);
	}
}

/* every queued draw drawn, and their pixels counted (the device's thread,
   which takes bands of the draws while it waits) */
static void port_raster_drain_until(unsigned long first, int all)
{
	unsigned long written;
	unsigned long long began = 0;
	if (!port_pipe_threads)
		return;
	/* (a draw held, unless the wait is for earlier ones) */
	if (all || (long)(first - __atomic_load_n(&port_raster_queued_count, __ATOMIC_ACQUIRE)) > 0)
		port_raster_held_out();
	pthread_mutex_lock(&port_raster_queue_lock);
	/* (the device's thread alone queues, and it alone waits for all, so
	   the queued count stands still here) */
	if (all)
		first = port_raster_queued_count;
	if ((long)(port_raster_drawn_count - first) < 0)
	{
		if (all)
			port_raster_queue_waits++;
		else
			port_raster_queue_waits_memory++;
		if (port_raster_queue_notes)
			began = port_steady_ns();
	}
	pthread_mutex_unlock(&port_raster_queue_lock);
	port_raster_wait_drawn(first);
	pthread_mutex_lock(&port_raster_queue_lock);
	/* the drawn draws' pixels counted when every draw is drawn */
	written = all ? port_raster_queue_written : 0;
	if (all)
		port_raster_queue_written = 0;
	if (began)
		port_raster_wait_ns[all ? PORT_WAIT_ALL : PORT_WAIT_MEMORY] += port_steady_ns() - began;
	pthread_mutex_unlock(&port_raster_queue_lock);
	/* (the device's thread's count: another that waits leaves it alone) */
	if (written)
		port_target_counts.pixels += written;
}

/* the memory's epoch (graphics_target.h) as this file's own draws, clears and
   copies leave it: each moves it on by one after its call here. Anything
   else that moved it since: the memory may have changed */
static unsigned long port_raster_epoch;
static int port_raster_moved;   /* it had been, at the last own draw */

static void port_raster_epoch_own(void)
{
	port_raster_moved = port_memory_epoch != port_raster_epoch;
	port_pixel_kept_beat();
	if (port_raster_moved)
	{
		port_raster_epoch = port_memory_epoch;
		port_pixel_kept_moved();
	}
	port_raster_epoch++;
}

/* the pixels of the queued draws already drawn that
   port_target_counts.pixels does not have yet (it takes them when every
   draw is waited for, and a frame is presented without that wait), without
   waiting for any draw. The two together are every pixel written so far
   but those of the draws still in the queue. The device's thread calls it
   (it alone moves the count over) */
unsigned long port_raster_queued_pixels(void)
{
	unsigned long written;
	if (!port_pipe_threads)
		return 0;
	pthread_mutex_lock(&port_raster_queue_lock);
	written = port_raster_queue_written;
	pthread_mutex_unlock(&port_raster_queue_lock);
	return written;
}

static void port_raster_drain(void)
{
	port_raster_drain_until(0, 1);
}

static int port_raster_queue_on(void)
{
	if (!port_raster_queue_mode)
	{
		char const *asked = getenv("HALO2_PORT_RASTER_QUEUE");
		port_raster_queue_check = asked && !strcmp(asked, "check");
		port_raster_queue_notes = asked && (!strcmp(asked, "notes") || port_raster_queue_check);
		/* on unless 0 is asked */
		port_raster_queue_mode = asked && !strcmp(asked, "0") ? 1 : 2;
	}
	return port_raster_queue_mode == 3;
}

/* a wait has come: from the first one on, draws may be queued */
static void port_raster_queue_begun(void)
{
	if (!port_raster_queue_mode)
		port_raster_queue_on();
	if (port_raster_queue_mode == 2)
		port_raster_queue_mode = 3;
}

/* the queue's notes, a line for each subject: every 4096 waits, or every
   32768 draws queued since the last ones (the waits for every draw are few,
   so a run could end without a line). Each count stands behind its name:
   port/speed/run.py makes a table of them */
static unsigned long port_raster_notes_at;

static void port_raster_notes(void)
{
	unsigned long long const since = port_raster_wait_since_ns ? port_steady_ns() - port_raster_wait_since_ns : 0;
	port_raster_notes_at = port_raster_queued_count;
	fprintf(stderr, "raster notes, queue: draws queued %lu, small draws put behind the one before them %lu, clears queued %lu, "
		"copies queued %lu, swizzled targets' rows queued %lu, stages read from a copy as the draw writes their memory %lu\n",
		port_raster_queued_count, port_raster_joined, port_raster_queue_clears, port_raster_queue_copies,
		port_raster_queue_swizzled, port_raster_own_copies);
	fprintf(stderr, "raster notes, waits of the device's thread: for every draw %lu, of them with draws in the queue %lu, "
		"for some memory alone %lu, of them for queued draws on it %lu, queued draws left undrawn by them %lu, "
		"for a free place %lu, ms since the queue began %llu, ms waited for every draw %llu, ms waited for some memory %llu, "
		"ms waited for a free place %llu\n", port_raster_queue_finishes, port_raster_queue_waits,
		port_raster_queue_memory_asked, port_raster_queue_waits_memory, port_raster_queue_memory_left, port_raster_queue_full,
		since / 1000000ull, port_raster_wait_ns[PORT_WAIT_ALL] / 1000000ull,
		port_raster_wait_ns[PORT_WAIT_MEMORY] / 1000000ull, port_raster_wait_ns[PORT_WAIT_PLACE] / 1000000ull);
	fprintf(stderr, "raster notes, queue's check: stages compared %lu, changed while queued %lu, passed over as a queued draw "
		"writes them %lu, draws whose fog colour changed while queued %lu\n", port_raster_queue_checked,
		port_raster_queue_changed, port_raster_queue_fed, port_raster_queue_fog_changed);
	fprintf(stderr, "raster notes, visibility tests: draws queued with their counts to come %lu, waits for their counts %lu, "
		"counts compared %lu, different %lu\n", port_raster_visibility_asked, port_raster_visibility_waited,
		port_raster_visibility_checked, port_raster_visibility_different);
	fprintf(stderr, "raster notes, triangles' memory: million bytes %u, at most %u, given back at the bound %lu\n",
		(unsigned)(port_raster_lists_room * sizeof(struct port_triangle) / 1000000u),
		(unsigned)(port_raster_lists_longest * sizeof(struct port_triangle) / 1000000u), port_raster_lists_emptied);
	port_pixel_kept_report(stderr);
	port_triangles_note();
	port_pipe_note();
	port_threads_note();
}

/* the device's wait for every draw (graphics_raster.h) */
void port_raster_finish(void)
{
	port_raster_queue_begun();
	port_raster_drain();
	port_pixel_kept_moved();
	port_pixel_kept_tidy(port_raster_queued_count, port_raster_queued_count);
	if (port_raster_queue_notes && !(++port_raster_queue_finishes & 4095))
		port_raster_notes();
}

/* ---- a place in the queue ---- */

/* the queue's next free place, waited for; NULL when there are no threads. It
   is the device's thread's until port_raster_place_filled */
static struct port_raster_queued *port_raster_place(void)
{
	port_raster_held_out();
	if (!port_pipe_threads)
	{
		if (!port_pipe_start())
		{
			port_raster_queue_mode = 1;
			return NULL;
		}
		port_raster_wait_since_ns = port_steady_ns();
	}
	/* (this thread alone queues; the drawn count is stored once a draw's place
	   is done with) */
	if (port_raster_queued_count - __atomic_load_n(&port_raster_drawn_count, __ATOMIC_ACQUIRE) >= PORT_RASTER_QUEUE_DRAWS)
	{
		unsigned long long const began = port_raster_queue_notes ? port_steady_ns() : 0;
		port_raster_queue_full++;
		port_raster_wait_drawn(port_raster_queued_count - (PORT_RASTER_QUEUE_DRAWS - PORT_RASTER_QUEUE_FREED));
		if (began)
			port_raster_wait_ns[PORT_WAIT_PLACE] += port_steady_ns() - began;
	}
	return &port_raster_queue[port_raster_queued_count % PORT_RASTER_QUEUE_DRAWS];
}

/* the place is filled: what it holds is in the queue, for any thread */
static void port_raster_place_filled(void)
{
	__atomic_store_n(&port_raster_queued_count, port_raster_queued_count + 1, __ATOMIC_SEQ_CST);
	port_pipe_call_on();
	if (port_raster_queue_notes && port_raster_queued_count - port_raster_notes_at >= 32768)
		port_raster_notes();
}

/* ---- small draws joined ----

   The menus draw a line of text a letter a draw: two triangles, about a
   hundred pixels, and everything about the draw as for the letter before
   it; two in three of the draws of a heavy menu's frame are such letters
   and marks. A draw in the queue costs the drawing threads as much whether
   it has two triangles or two hundred (its place in the queue, its plan,
   its list of corners, a wake-up and a look by every band it touches),
   about fifty times what a letter's own pixels take.

   So a small draw is filled in its place in the queue and held there: the
   next draw, when it is small too and the same in all but its triangles,
   puts them behind those of the draw held, and nothing else is done for
   it. Any other draw, clear, copy or wait puts the draw held into the queue
   first; so does a wait for some memory, when the draw held reads or
   writes it. (A wait for earlier draws leaves it held, so how many join
   does not go by the threads' timing.)

   One draw of both lists gives every pixel what the two draws gave it: a
   band takes a draw's triangles in their order, each one's tests, blend
   and writes after those of the triangles before it at the same pixel (the
   pixels that wait for a later triangle go out before a pixel at their
   place is looked at). The same in all but its triangles: the target, the
   rectangle, the mask, the pixel state with every level its stages read,
   the processor's rounding, the fog's colour, the stipple pattern and the
   numbers of texture mode 6. And nothing but this file's draws may have
   touched the memory since (port_memory_epoch). Never joined: a draw that
   reads its own target or depth buffer as a texture, a visibility test's
   draw, and any draw under the queue's check.

   A joined draw has at most PORT_RASTER_JOIN_COUNT triangles: larger draws
   differ in their constants, so a higher bound joins no more. And nothing
   is joined while the queue's lists hold more than they keep: they are
   given back as the queue's places go round, which joined draws hold up.

   HALO2_PORT_RASTER_JOIN=0: never. */
#define PORT_RASTER_JOIN_COUNT 32       /* the most triangles of a draw that joins, or is held */
#define PORT_RASTER_JOIN_MOST 512       /* and of the draw they make */

static int port_raster_join_value = -1;
static int port_raster_reads_own;          /* the draw at hand reads its own target or depth buffer (port_raster_own_read) */

static __attribute__((noinline)) int port_raster_join_read(void)
{
	char const *asked = getenv("HALO2_PORT_RASTER_JOIN");
	port_raster_join_value = !(asked && !strcmp(asked, "0"));
	return port_raster_join_value;
}

static void port_raster_held_out(void)
{
	if (port_raster_held)
	{
		port_raster_held = 0;
		port_raster_place_filled();
	}
}

static unsigned short port_raster_x87_control(void)
{
	unsigned short word;
#if defined(__i386__) || defined(__x86_64__)
	__asm__ __volatile__("fnstcw %0" : "=m"(word));
#else
	word = port_x87_control_word();
#endif
	return word;
}

/* whether a draw's state is the queued one's (whose levels past those a
   stage reads are not kept: port_raster_state_keep) */
static int port_raster_state_same(struct port_pixel_state const *a, struct port_pixel_state const *b)
{
	unsigned stage;
	size_t past = offsetof(struct port_pixel_state, samplers) + sizeof(a->samplers);
	if (memcmp(a, b, offsetof(struct port_pixel_state, samplers)) != 0 ||
		memcmp((char const *)a + past, (char const *)b + past, sizeof(*a) - past) != 0)
		return 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_sampler const *s = &a->samplers[stage];
		DWORD levels = !s->on ? 0 : s->mip_levels < PORT_SAMPLER_LEVELS ? s->mip_levels : PORT_SAMPLER_LEVELS;
		if (memcmp(s, &b->samplers[stage], offsetof(struct port_sampler, mips)) != 0 ||
			memcmp(s->mips, b->samplers[stage].mips, levels * sizeof(s->mips[0])) != 0)
			return 0;
	}
	return 1;
}

/* a small draw behind the one held: 1 when it is */
static int port_raster_join(struct port_target const *target, struct port_triangle const *triangles, unsigned count,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state const *pixel)
{
	struct port_raster_queued *q = &port_raster_queue[port_raster_queued_count % PORT_RASTER_QUEUE_DRAWS];
	struct port_raster_holes holes;
	DWORD push[PORT_TEXTURE_STAGES][4];
	/* (past KEPT the queue's places give long lists back as small draws go
	   round them, so each goes by itself) */
	if (port_raster_lists_room > PORT_RASTER_LISTS_KEPT || q->count + count > PORT_RASTER_JOIN_MOST ||
		q->x0 != x0 || q->y0 != y0 || q->x1 != x1 || q->y1 != y1 || q->mask != mask ||
		memcmp(&q->target, target, sizeof(*target)) != 0 ||
		q->sse_control != (_mm_getcsr() & ~0x3fu) || q->x87_control != port_raster_x87_control() ||
		q->fog_word != port_pixel_fog_word() || !port_raster_state_same(&q->pixel, pixel))
		return 0;
	port_raster_holes_of(&holes);
	if (holes.on != q->holes.on || (holes.on && memcmp(holes.rows, q->holes.rows, sizeof(holes.rows)) != 0))
		return 0;
	if (pixel->texture_modes[1] == 6 || pixel->texture_modes[2] == 6 || pixel->texture_modes[3] == 6)
	{
		port_pixel_push_words(push);
		if (memcmp(push, q->push, sizeof(push)) != 0)
			return 0;
	}
	if (q->count + count > q->room)
	{
		/* (twice the room: a draw's list has 64 triangles' at first) */
		unsigned room = q->room * 2;
		struct port_triangle *list;
		if (port_raster_lists_room + q->room > PORT_RASTER_LISTS_MOST)
			return 0;
		list = realloc(q->triangles, (size_t)room * sizeof(*list));
		if (!list)
			return 0;
		port_raster_lists_room += room - q->room;
		if (port_raster_lists_longest < port_raster_lists_room)
			port_raster_lists_longest = port_raster_lists_room;
		q->triangles = list;
		q->room = room;
	}
	memcpy(q->triangles + q->count, triangles, count * sizeof(*triangles));
	q->count += count;
	port_raster_joined++;
	return 1;
}

/* ---- a draw put into the queue ---- */

/* the draw's triangles copied into its place, as a call of this file's own, so a
   sampled run shows the copy under its name and not as one of the C library's.
   The place's list is read by the drawing threads and never by this thread
   again, so the words are stored past the caches: a third less time than the
   processor's own string move takes, and the drawing threads read the list as
   fast. The words up to the first 16-byte boundary of the place's list go one at
   a time, then 16 bytes a store, then the rest; the fence makes the stores seen
   before the place is published (port_raster_place_filled).

   (Handing the caller's list over instead would save nothing: the device would
   then write its next triangles into a list that the drawing threads read last,
   and the lists would go round until each had grown to the longest draw) */
static __attribute__((noinline)) void port_raster_list_copy(struct port_triangle *to, struct port_triangle const *from,
	unsigned count)
{
	typedef char port_triangle_in_words[sizeof(struct port_triangle) % 4 == 0 ? 1 : -1];
	size_t words = (size_t)count * (sizeof(*from) / 4);
	unsigned *t = (unsigned *)to;
	unsigned const *f = (unsigned const *)from;
	(void)sizeof(port_triangle_in_words);
	while (words && ((size_t)t & 15))
	{
		*t++ = *f++;
		words--;
	}
	while (words >= 4)
	{
		_mm_stream_si128((__m128i *)t, _mm_loadu_si128((__m128i const *)f));
		t += 4;
		f += 4;
		words -= 4;
	}
	while (words)
	{
		*t++ = *f++;
		words--;
	}
	_mm_sfence();
}

/* every place's list but BUT's given back, once the queue is drawn */
static __attribute__((noinline)) void port_raster_lists_empty(struct port_raster_queued const *but)
{
	unsigned i;
	port_raster_drain();
	port_raster_lists_emptied++;
	for (i = 0; i < PORT_RASTER_QUEUE_DRAWS; i++)
		if (&port_raster_queue[i] != but && port_raster_queue[i].triangles)
		{
			free(port_raster_queue[i].triangles);
			port_raster_queue[i].triangles = NULL;
			port_raster_lists_room -= port_raster_queue[i].room;
			port_raster_queue[i].room = 0;
		}
}

/* room for COUNT triangles in a place; 0 without memory for it. (The old
   list's triangles are drawn: nothing of it is kept) */
static int port_raster_list_room(struct port_raster_queued *q, unsigned count)
{
	unsigned room = 64;
	if (q->room >= count && !(q->room / 4 > count && q->room > 64 && port_raster_lists_room > PORT_RASTER_LISTS_KEPT))
		return 1;
	while (room < count)
		room *= 2;
	if (room > q->room && port_raster_lists_room - q->room + room > PORT_RASTER_LISTS_MOST)
		port_raster_lists_empty(q);
	free(q->triangles);
	port_raster_lists_room -= q->room;
	q->triangles = malloc((size_t)room * sizeof(*q->triangles));
	q->room = q->triangles ? room : 0;
	port_raster_lists_room += q->room;
	if (port_raster_lists_longest < port_raster_lists_room)
		port_raster_lists_longest = port_raster_lists_room;
	return q->triangles != NULL;
}

/* a visibility test's draw is queued, its count to come */
static void port_raster_visibility_ask(struct port_raster_queued *q)
{
	struct port_raster_visibility *v =
		&port_raster_visibility_outs[port_raster_visibility_asked % PORT_RASTER_VISIBILITY_OUT];
	v->serial = q->visibility = port_visibility_serial();
	v->number = port_raster_queued_count;
	v->pixels = 0;
	__atomic_store_n(&v->done, 0, __ATOMIC_RELEASE);
	port_raster_visibility_asked++;
	port_raster_visibility_last = 1;
}

/* the draw into the queue; 0 when it cannot be (no thread, no memory for
   its triangles): then it is drawn at once. ANSWERED: the caller waits for it
   and takes its pixels */
static int port_raster_enqueue(struct port_target const *target, struct port_triangle const *triangles, unsigned count,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state const *pixel, int answered)
{
	struct port_raster_queued *q;
	/* a small draw joins the one before it, or waits for the next */
	int joins = count <= PORT_RASTER_JOIN_COUNT && pixel && !port_raster_reads_own && !port_raster_queue_check &&
		!answered && !port_visibility_serial() &&
		(port_raster_join_value < 0 ? port_raster_join_read() : port_raster_join_value);
	if (port_raster_held && joins && !port_raster_moved &&
		port_raster_join(target, triangles, count, x0, y0, x1, y1, mask, pixel))
		return 1;
	q = port_raster_place();
	if (!q || !port_raster_list_room(q, count))
		return 0;
	port_raster_list_copy(q->triangles, triangles, count);
	q->kind = PORT_QUEUED_DRAW;
	q->target = *target;
	q->count = count;
	q->x0 = x0;
	q->y0 = y0;
	q->x1 = x1;
	q->y1 = y1;
	q->mask = mask;
	q->visibility = 0;
	q->answered = answered;
	q->pixel_on = pixel != NULL;
	if (pixel)
	{
		port_raster_state_keep(&q->pixel, pixel);
		if (port_raster_queue_check)
			port_raster_hashes(q, pixel);
		if (pixel->texture_modes[1] == 6 || pixel->texture_modes[2] == 6 || pixel->texture_modes[3] == 6)
			port_pixel_push_words(q->push);
	}
	fegetenv(&q->environment);
	q->x87_control = port_raster_x87_control();
	/* (without the marks of what the device's thread has rounded) */
	q->sse_control = _mm_getcsr() & ~0x3fu;
	q->fog_word = port_pixel_fog_word();
	port_raster_holes_of(&q->holes);
	if (!answered && port_visibility_serial())
		port_raster_visibility_ask(q);
	if (joins)
		port_raster_held = 1;
	else
		port_raster_place_filled();
	return 1;
}

/* the last queued draw of the test with this serial (0: of any test)
   drawn, so port_raster_visibility_read has its counts */
void port_raster_visibility_wait(unsigned long serial)
{
	unsigned long n = port_raster_visibility_asked;
	while (n != port_raster_visibility_given)
	{
		struct port_raster_visibility const *v = &port_raster_visibility_outs[--n % PORT_RASTER_VISIBILITY_OUT];
		if (serial && v->serial != serial)
			continue;
		if (!__atomic_load_n(&v->done, __ATOMIC_ACQUIRE))
		{
			port_raster_visibility_waited++;
			port_raster_drain_until(v->number + 1, 0);
		}
		return;
	}
}

/* ---- a clear in the queue's order, and a wait for some memory alone ----

   A clear done by the device itself has to wait for every queued draw
   first, and the queue runs empty behind it. port_raster_clear puts the
   clear in the queue instead, between the draws queued before it and after
   it: each band sets its own rows of the rectangle, in its order with the
   draws (a row's pixels are drawn and cleared by the row's band alone, so
   every pixel sees the draws and clears in their order, and gets the words
   the device's own clear gives: the masked bytes from the colour, the
   others kept). It waits, as a draw does, for earlier draws that read the
   memory it writes or write it laid out another way (another start or
   pitch); a later draw that reads the memory waits for it. It answers 1
   when the clear is queued (the device has then nothing to wait for and
   nothing to set), 0 when it is not (the queue off or not begun, a
   visibility test on, an empty rectangle, or
   HALO2_PORT_RASTER_CLEAR=0): the device then waits and clears itself.

   port_raster_wait_memory is the wait for the queued draws and clears
   that read or write some memory alone (a resource's, at a busy test of
   that resource): it returns when the last of them is drawn, and at once
   when there is none, where port_raster_finish waits for every queued
   draw. The game asks whether a resource is busy before it frees or
   writes that resource's memory, a few hundred times a frame in a level;
   what the answer lets it do touches no other queued draw's memory. */

static int port_raster_clear_mode(void)
{
	static int mode = -1;
	if (mode < 0)
	{
		char const *asked = getenv("HALO2_PORT_RASTER_CLEAR");
		mode = !(asked && !strcmp(asked, "0"));
	}
	return mode;
}

/* the queue's next place for a clear or a copy of KIND over TARGET's rectangle
   X0, Y0 to X1, Y1; NULL when it cannot go through the queue */
static struct port_raster_queued *port_raster_place_of(enum port_queued_kind kind, struct port_target const *target, DWORD x0,
	DWORD y0, DWORD x1, DWORD y1)
{
	struct port_raster_queued *q;
	if (!port_raster_clear_mode() || !port_raster_queue_on() || port_close_map || port_visibility_serial())
		return NULL;
	q = port_raster_place();
	if (!q)
		return NULL;
	q->kind = kind;
	q->target = *target;
	q->count = 0;
	q->x0 = x0;
	q->y0 = y0;
	q->x1 = x1;
	q->y1 = y1;
	q->mask = 0;
	q->pixel_on = 0;
	q->visibility = 0;
	q->answered = 0;
	q->rows = NULL;
	return q;
}

/* the queue's next place for a copy of all of TARGET to or from ROWS */
static struct port_raster_queued *port_raster_queue_copy(enum port_queued_kind kind, struct port_target const *target, BYTE *rows)
{
	struct port_raster_queued *q = port_raster_place_of(kind, target, 0, 0, target->width, target->height);
	if (q)
		q->rows = rows;
	return q;
}

int port_raster_clear(struct port_target const *target, DWORD x, DWORD y, DWORD width, DWORD height, DWORD mask,
	D3DCOLOR color)
{
	struct port_raster_queued *q;
	if (!target || !target->bits || !width || !height || x + width > target->width || y + height > target->height)
		return 0;
	q = port_raster_place_of(PORT_QUEUED_CLEAR, target, x, y, x + width, y + height);
	if (!q)
		return 0;
	q->mask = mask;
	q->clear_color = color;
	port_raster_epoch_own();
	port_pixel_kept_written(target->bits, (size_t)target->pitch * target->height);
	port_raster_queue_clears++;
	port_raster_place_filled();
	return 1;
}

/* The present in the queue's order: port_raster_copy queues a copy of a
   target's pixels (the back buffer's, for the window or a frame file)
   between the draws queued before and after it. Each band copies its own
   rows when its turn comes, so the copy holds every pixel as the draws
   and clears queued before the call left it and none of those queued
   after, which is the frame a full wait at the present would have read
   from the memory; and the device's thread goes on to the next frame
   meanwhile. OUT takes the target's height rows of width times four
   bytes; the caller leaves it alone until the copy is whole
   (port_raster_copy_wait with the ticket the call gave, which returns
   when the copy's last band is done: by then the frame before is whole
   too). 1 when the copy is queued, 0 when it is not (as port_raster_clear;
   the caller then waits and reads the memory itself). */
int port_raster_copy(struct port_target const *target, void *out, unsigned long *ticket)
{
	if (!target || !target->bits || !out || !ticket || !target->width || !target->height ||
		!port_raster_queue_copy(PORT_QUEUED_COPY, target, out))
		return 0;
	/* the copy's number in the queue, plus one: drawn that far, it is whole */
	*ticket = port_raster_queued_count + 1;
	port_raster_queue_copies++;
	/* a frame's end, waited for or not */
	port_pixel_kept_moved();
	port_pixel_kept_tidy(port_raster_queued_count, __atomic_load_n(&port_raster_drawn_count, __ATOMIC_ACQUIRE));
	port_raster_place_filled();
	return 1;
}

void port_raster_copy_wait(unsigned long ticket)
{
	port_raster_drain_until(ticket, 0);
}

/* ---- a swizzled target's rows in the queue's order ----

   The software path draws and clears a swizzled target in a copy of its
   pixels in rows, made before the draw and put back after it
   (graphics_target.c's port_swizzled_open and port_swizzled_close). Done
   by the device itself, each of the two waits for every queued draw, and a
   level's frame has several.

   port_raster_swizzled_open queues the copy into rows and gives the
   target to draw on (ROWS: the swizzled one with its bits the copy's);
   port_raster_swizzled_close queues the copy back. Each band copies its
   own rows' pixels when its turn comes, between the draws queued before
   and after, so every pixel is read after the draws that wrote it and
   written before those that come after, as with the two waits; and a band
   that copies out what it put back itself waits for no other
   (port_pipe_banded). A later draw that reads the target as a texture
   waits for the copy back, as for any draw it meets. Both answer 1 when
   the copy is queued, 0 when it is not (as port_raster_clear: the device
   then waits and copies itself, from ROWS' bits after an open that was
   queued). The rows stay this file's: one memory for each size met, used
   again for the next draw of that size without a wait, since each band
   uses it in the queue's order. HALO2_PORT_RASTER_CLEAR=0 turns both off
   with the clears. */
#define PORT_RASTER_SWIZZLED_SIZES 8
static struct port_raster_swizzled
{
	DWORD width, height;
	BYTE *rows;
} port_raster_swizzled_sizes[PORT_RASTER_SWIZZLED_SIZES];

int port_raster_swizzled_open(struct port_target const *swizzled, struct port_target *rows)
{
	struct port_raster_swizzled *size = port_raster_swizzled_sizes;
	unsigned i;
	if (!swizzled || !swizzled->bits || !swizzled->swizzled || !swizzled->width || !swizzled->height ||
		swizzled->pitch != swizzled->width * 4)
		return 0;
	for (i = 0; i < PORT_RASTER_SWIZZLED_SIZES && size->rows && (size->width != swizzled->width ||
		size->height != swizzled->height); i++)
		size++;
	if (i == PORT_RASTER_SWIZZLED_SIZES)
		return 0;   /* (more sizes than the game has: the device's own way) */
	if (!size->rows)
	{
		size->rows = malloc((size_t)swizzled->pitch * swizzled->height);
		if (!size->rows)
			return 0;
		size->width = swizzled->width;
		size->height = swizzled->height;
	}
	if (!port_raster_queue_copy(PORT_QUEUED_UNSWIZZLE, swizzled, size->rows))
		return 0;
	port_raster_queue_swizzled++;
	port_raster_place_filled();
	*rows = *swizzled;
	rows->bits = size->rows;
	return 1;
}

int port_raster_swizzled_close(struct port_target const *swizzled, struct port_target const *rows)
{
	unsigned i;
	for (i = 0; i < PORT_RASTER_SWIZZLED_SIZES; i++)
		if (port_raster_swizzled_sizes[i].rows && port_raster_swizzled_sizes[i].rows == rows->bits)
		{
			if (!port_raster_queue_copy(PORT_QUEUED_SWIZZLE, swizzled, rows->bits))
				return 0;
			port_raster_epoch_own();
			port_pixel_kept_written(swizzled->bits, (size_t)swizzled->pitch * swizzled->height);
			port_raster_place_filled();
			return 1;
		}
	return 0;
}

/* 1 when a queued draw (or clear) reads or writes any of the BYTES from BITS
   on: its target's rows, its depth buffer's, a stage's texture or palette */
static int port_raster_queued_touches(struct port_raster_queued const *q, BYTE const *bits, size_t bytes)
{
	unsigned stage;
	if (port_raster_overlap(bits, bytes, q->target.bits, (size_t)q->target.pitch * q->target.height))
		return 1;
	if (!q->pixel_on)
		return 0;
	if (port_raster_overlap(bits, bytes, q->pixel.depth_bits, (size_t)q->pixel.depth_pitch * q->pixel.depth_height))
		return 1;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_sampler const *sampler = &q->pixel.samplers[stage];
		if (sampler->on && sampler->bits &&
			(port_raster_overlap(bits, bytes, sampler->bits, port_raster_stage_bytes(sampler)) ||
				port_raster_overlap(bits, bytes, (BYTE const *)sampler->palette, 256 * sizeof(*sampler->palette))))
			return 1;
	}
	return 0;
}

void port_raster_wait_memory(void const *bits, size_t bytes)
{
	unsigned long n, last = 0, queued;
	int found = 0;
	port_raster_queue_begun();
	if (!bits || !bytes)
	{
		port_raster_drain();
		port_pixel_kept_moved();
		port_pixel_kept_tidy(port_raster_queued_count, port_raster_queued_count);
		return;
	}
	if (!port_pipe_threads)
	{
		port_pixel_kept_changes(bits, bytes);
		return;
	}
	port_raster_queue_memory_asked++;
	/* (the draw held, when it touches the memory; it is held on
	   otherwise) */
	if (port_raster_held && port_raster_queued_touches(&port_raster_queue[port_raster_queued_count % PORT_RASTER_QUEUE_DRAWS],
			(BYTE const *)bits, bytes))
		port_raster_held_out();
	/* the queued draws not drawn yet, each place as the device's thread
	   (this one) left it */
	n = __atomic_load_n(&port_raster_drawn_count, __ATOMIC_ACQUIRE);   /* (without the lock) */
	queued = port_raster_queued_count;
	for (; n != queued; n++)
		if (port_raster_queued_touches(&port_raster_queue[n % PORT_RASTER_QUEUE_DRAWS], (BYTE const *)bits, bytes))
		{
			last = n;
			found = 1;
		}
	if (!found)
		port_raster_queue_memory_left += queued - __atomic_load_n(&port_raster_drawn_count, __ATOMIC_RELAXED);
	else
	{
		port_raster_queue_memory_left += queued - (last + 1);
		port_raster_drain_until(last + 1, 0);
	}
	/* after the wait: a draw still reading the memory could find a kept
	   level right once more, and the game writes it next */
	port_pixel_kept_changes(bits, bytes);
}

/* ---- the device's draw ---- */

/* a draw drawn here and now, whole, by this thread alone; the pixels written.
   The queue's draws are compared with it */
static unsigned long port_raster_alone(struct port_target const *target, struct port_triangle const *triangles, unsigned count,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state *pixel)
{
	struct port_raster_holes holes;
	struct port_pixel_plan *plan;
	unsigned long written = 0, weighed;
	x1 = x1 < target->width ? x1 : target->width;
	y1 = y1 < target->height ? y1 : target->height;
	if (x0 >= x1 || y0 >= y1)
		return 0;
	port_raster_holes_of(&holes);
	port_raster_holes_hold(&holes);
	plan = pixel ? port_pixel_plan_begin(pixel) : NULL;   /* (none with HALO2_PORT_PIXEL_PLAN=0: interpreted) */
	port_pixel_plan_dark(plan, pixel, mask);
	port_raster_plan_own(plan, target, pixel, triangles, count);
	if (port_raster_bands_of(target, triangles, count, x0, y0, x1, y1, pixel, plan, 1, NULL, &weighed))
		written = port_raster_band(target, triangles, count, x0, y0, x1, y1, mask, pixel, plan, 0, 1, NULL);
	port_pixel_counts.perspective += weighed;
	port_pixel_plan_end(plan);
	port_raster_holes_hold(NULL);
	return written;
}

/* the check of a test's draw just queued: every queued draw drawn, then
   the draw again at once, which writes nothing, for its count */
static void port_raster_visibility_compare(struct port_target const *target, struct port_triangle const *triangles,
	unsigned count, DWORD x0, DWORD y0, DWORD x1, DWORD y1, struct port_pixel_state *pixel)
{
	struct port_raster_visibility const *v =
		&port_raster_visibility_outs[(port_raster_visibility_asked - 1) % PORT_RASTER_VISIBILITY_OUT];
	unsigned long now;
	port_raster_drain();
	now = port_raster_alone(target, triangles, count, x0, y0, x1, y1, 0, pixel);
	port_raster_visibility_checked++;
	if ((!v->done || v->pixels != now) && ++port_raster_visibility_different <= 20)
		fprintf(stderr, "raster visibility check: test %lu: %lu pixels counted in the queue, %lu at once\n",
			v->serial, v->pixels, now);
}

/* a draw that reads the memory it writes. The bands of one draw go on at
   the same time, so a pixel that read its own target at other rows would
   find old or new pixels as the threads happened to run, and even one
   thread would find those it had just drawn. So such a stage reads a copy
   of its memory taken before the draw, as the drawing backend does
   (graphics_vulkan.c). A stage each of whose pixels reads its own texel
   alone (port_raster_own_texel: the game's copy of the whole screen onto
   itself, once a frame) needs none. The copies are this thread's: a copy is
   written once every draw before is drawn, so none still reads it. Answers
   the state to draw with: PIXEL itself, or OWN, its copy with the stages
   turned to the copies. Without memory for a copy the draw reads its
   target as it stands */
static BYTE *port_raster_own_copy[PORT_TEXTURE_STAGES];
static size_t port_raster_own_room[PORT_TEXTURE_STAGES];

static struct port_pixel_state *port_raster_own_read(struct port_target const *target, struct port_triangle const *triangles,
	unsigned count, DWORD mask, struct port_pixel_state *pixel, struct port_pixel_state *own)
{
	struct port_pixel_state *with = pixel;
	unsigned stage;
	port_raster_reads_own = 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_sampler const *s = &pixel->samplers[stage];
		size_t bytes, off;
		BYTE *to;
		if (!s->on || !s->bits)
			continue;
		bytes = port_raster_stage_bytes(s);
		/* (such a draw is not joined to another) */
		port_raster_reads_own |= port_raster_overlap(s->bits, bytes, target->bits, (size_t)target->height * target->pitch) ||
			port_raster_overlap(s->bits, bytes, pixel->depth_bits, (size_t)pixel->depth_height * pixel->depth_pitch);
		if (!(mask && port_raster_overlap(s->bits, bytes, target->bits, (size_t)target->height * target->pitch) &&
				!port_raster_own_texel(target, pixel, stage, triangles, count)) &&
			!(((pixel->depth && pixel->writes_depth) || pixel->stencil) &&
				port_raster_overlap(s->bits, bytes, pixel->depth_bits, (size_t)pixel->depth_height * pixel->depth_pitch)))
			continue;
		if (with == pixel)
			port_raster_drain();
		/* (at the same place within a page, so no address differs in the
		   bits a read's speed or an alignment test looks at) */
		off = (size_t)s->bits & 4095;
		if (port_raster_own_room[stage] < bytes + 8192)
		{
			free(port_raster_own_copy[stage]);
			port_raster_own_copy[stage] = malloc(bytes + 8192);
			port_raster_own_room[stage] = port_raster_own_copy[stage] ? bytes + 8192 : 0;
			if (!port_raster_own_copy[stage])
				continue;
		}
		if (with == pixel)
		{
			*own = *pixel;
			with = own;
		}
		to = (BYTE *)(((size_t)port_raster_own_copy[stage] + 4095) & ~(size_t)4095) + off;
		/* no level of the copy is kept worked out: the next draw's copy lies at
		   the same place */
		port_pixel_kept_written(to, bytes);
		memcpy(to, s->bits, bytes);
		own->samplers[stage].bits = to;
		port_raster_own_copies++;
	}
	return with;
}

/* whether a draw's answer may come later: not while the backend's check keeps
   its map, which it reads after each draw; and a visibility test's draw only
   where the device takes its count later, and there is room for it */
static int port_raster_later(struct port_pixel_state const *pixel)
{
	if (port_close_map)
		return 0;
	return !port_visibility_serial() || (port_raster_visibility_on && pixel &&
		port_raster_visibility_asked - port_raster_visibility_given < PORT_RASTER_VISIBILITY_OUT);
}

unsigned long port_raster(struct port_target const *target, struct port_triangle const *triangles, unsigned count,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state *pixel)
{
	static unsigned since;   /* the draws since the kept levels were last tidied here */
	struct port_pixel_state own;
	int later;
	port_raster_epoch_own();
	/* (a run that shows its frames nowhere copies none, and may never wait
	   for every draw) */
	if ((++since & 1023) == 0 && !port_raster_held)
		port_pixel_kept_tidy(port_raster_queued_count, __atomic_load_n(&port_raster_drawn_count, __ATOMIC_ACQUIRE));
	/* a draw that writes no colour still runs its depth and stencil tests, and
	   while a visibility test counts, its pixels are counted; with none of
	   these it changes nothing */
	if ((!mask && !pixel && !port_visibility_serial()) || x0 >= x1 || y0 >= y1)
		return 0;
	if (pixel)
		pixel = port_raster_own_read(target, triangles, count, mask, pixel, &own);
	port_pixel_kept_written(target->bits, (size_t)target->pitch * target->height);
	if (pixel)
		port_pixel_kept_written(pixel->depth_bits, (size_t)pixel->depth_pitch * pixel->depth_height);
	later = port_raster_later(pixel);
	if (!port_raster_queue_on() || !port_raster_enqueue(target, triangles, count, x0, y0, x1, y1, mask, pixel, !later))
	{
		port_raster_drain();
		return port_raster_alone(target, triangles, count, x0, y0, x1, y1, mask, pixel);
	}
	if (!later)
	{
		unsigned long const number = port_raster_queued_count;
		port_raster_wait_drawn(number);
		return port_raster_queue[(number - 1) % PORT_RASTER_QUEUE_DRAWS].pixels;
	}
	if (port_raster_visibility_last && port_raster_visibility_mode == 2 && !mask && !pixel->writes_depth && !pixel->stencil)
		port_raster_visibility_compare(target, triangles, count, x0, y0, x1, y1, pixel);
	return 0;
}

/* ---- for the tests ---- */

/* the draws' numbers start at NUMBER (before the first draw alone) */
void port_raster_number_from(unsigned long number)
{
	if (port_pipe_threads)
		return;
	port_raster_queued_count = port_raster_drawn_count = number;
	port_pipe_number_from(number);
	port_raster_notes_at = number;
}

/* the bytes of triangles the queue's places have room for, now and at most */
void port_raster_lists_bytes(unsigned long bytes[2])
{
	bytes[0] = port_raster_lists_room * sizeof(struct port_triangle);
	bytes[1] = port_raster_lists_longest * sizeof(struct port_triangle);
}
