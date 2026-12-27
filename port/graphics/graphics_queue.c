/* port/graphics/graphics_queue.c: the software drawing's queue, as the
   device's thread sees it: it puts draws, clears and copies in, goes on with
   the game, and waits only where it has to.

   Start at port_raster_list under "the device's draw". It decides whether
   to queue the draw or draw it here. port_raster_enqueue saves the target's
   description, the triangles, the rectangle and mask, the pixel state and
   the drawing environment. The saved state normally points to the game's
   textures and palettes. Their memory must stay valid until the draw
   finishes. See port_raster_own_read for textures the draw itself writes.

   Each band (a set of rows assigned to one worker at a time) draws its rows
   in queue order. Bands can run ahead of one another (graphics_bands.c).
   Each pixel gets the same result as an immediate draw because the same
   code uses copies of the same values in the same environment. Draws that
   share memory across bands wait for one another as needed (graphics_meets.c).

   The device waits before it reads memory a queued draw may still write.
   Before the game changes or frees memory, the device also waits for
   queued draws that still read it. It waits for a draw's count when it
   needs the result. To wait for every draw, port_raster_wait in
   graphics_target.c calls port_raster_finish.

   Draws before the device's first wait are drawn at once, as a device
   without waits (a test's) must have them. The device waits for a queued
   draw whose answer is needed now, as a visibility test's may be, or where
   the drawing backend's check keeps its map of close calls (port_close_map).

   The device adds port_raster_list's answer to the software path's pixel count
   (port_target_counts.pixels). For a draw whose answer may come later,
   port_raster_list answers 0 and its pixels go there at the next wait for every draw.

   HALO2_PORT_RASTER_QUEUE: unset or 1, draws are queued; notes, and lines of
   counts on the error output now and then; check, and stages' bytes compared
   at handover unless an earlier draw may change them; 0, each draw drawn at
   once by the device's own thread. */

#define _GNU_SOURCE

#include <fenv.h>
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

static enum
{
	PORT_QUEUE_UNREAD,      /* the setting not read yet */
	PORT_QUEUE_OFF,
	PORT_QUEUE_WAITING,     /* on once the device's first wait has come */
	PORT_QUEUE_ON
} port_raster_queue_mode;
int port_raster_queue_notes;
static int port_raster_queue_check;

/* whether the queue's next place holds a small draw that is not in the queue
   yet ("small draws joined"): the next draw may join it */
static int port_raster_held;
static void port_raster_held_out(void);

/* for the notes: what the device's thread waits for */
enum port_wait_kind
{
	PORT_WAIT_ALL,         /* every queued draw */
	PORT_WAIT_MEMORY,      /* the draws on some memory alone */
	PORT_WAIT_ONE,         /* one draw: a presented frame's copy, a visibility test's last */
	PORT_WAIT_PLACE,       /* a free place in the queue */
	PORT_WAIT_KINDS
};
static unsigned long port_raster_all_asked;            /* the waits for every draw, also with none queued */
static unsigned long port_raster_memory_asked;         /* and for some memory, also with no draw on it */
static unsigned long port_raster_memory_left;          /* the queued draws the second kind need not wait for */
static unsigned long port_raster_waited[PORT_WAIT_KINDS];            /* the waits that found such draws undrawn */
static unsigned long long port_raster_waited_ns[PORT_WAIT_KINDS];    /* their wall time, taken with the notes on */
static unsigned long long port_raster_began_ns;        /* when the queue began, for the time they are a share of */
/* what was queued beside draws */
static unsigned long port_raster_queue_clears;
static unsigned long port_raster_queue_copies;
static unsigned long port_raster_queue_swizzled;       /* swizzled targets put into rows */
static unsigned long port_raster_own_copies;           /* stages turned to a copy (port_raster_own_read) */
static unsigned long port_raster_joined;               /* the draws that joined another */
/* the check's */
static unsigned long port_raster_queue_checked;        /* stages compared */
static unsigned long port_raster_queue_changed;        /* of them, those whose bytes changed while queued */
static unsigned long port_raster_queue_fed;            /* stages passed over because a queued draw may write them */
static unsigned long port_raster_queue_fog_changed;    /* draws whose fog colour the game changed meanwhile */

/* the triangles the places' lists have room for now, the most they had, and
   the times they were given back at the bound. A place keeps its list from
   draw to draw, so without a bound each would grow to the longest it ever
   held: hundreds of megabytes together, in a program with 32-bit addresses.
   Past KEPT a place whose list is over four times what its next draw needs
   gives the rest back. Past MOST, which only draws of thousands of triangles
   one after the other reach, the queue is drawn to its end and every other
   place's list given back before a list grows */
static unsigned long port_raster_lists_room, port_raster_lists_longest, port_raster_lists_emptied;
#define PORT_RASTER_LIST_MIN 64u
#define PORT_RASTER_LISTS_KEPT ((128u << 20) / sizeof(struct port_triangle))
#define PORT_RASTER_LISTS_MOST ((256u << 20) / sizeof(struct port_triangle))

/* ---- the parts of a pixel state a draw reads ----

   A queued draw's pixel state (some 3,000 bytes) is copied into the draw's
   place on the device's thread, and out of it into the band's own copy for
   every band of every draw. Three fifths of it are the four stages' tables
   of 16 levels, of which a stage that is on reads its mip_levels first ones
   and a stage that is off none. So the cache lines that hold only levels
   nobody reads are left out of both copies. The copy into the place goes
   past the caches, as the triangles' does (port_raster_list_copy): the
   drawing threads read the place, and the lines were last in their caches.

   HALO2_PORT_RASTER_KEEP: unset or 1, this; 0, the whole state both
   times; check, this, with every line left out filled with 0xa5 bytes, so
   a reader that did reach one would draw something else. */
static int port_raster_keep_mode = -1;   /* -1 not read yet, 0 all, 1 the parts, 2 the check */

/* Read a queue setting that defaults to on and also accepts a check mode. */
static inline __attribute__((always_inline)) int port_raster_check_mode(char const *name)
{
	char const *asked = getenv(name);
	return asked && !strcmp(asked, "0") ? 0 : asked && !strcmp(asked, "check") ? 2 : 1;
}

static __attribute__((noinline)) int port_raster_keep_read(void)
{
	port_raster_keep_mode = port_raster_check_mode("HALO2_PORT_RASTER_KEEP");
	return port_raster_keep_mode;
}

/* how many levels of its table a stage reads */
static inline DWORD port_raster_levels_read(struct port_sampler const *s)
{
	return !s->on ? 0 : s->mip_levels < PORT_SAMPLER_LEVELS ? s->mip_levels : PORT_SAMPLER_LEVELS;
}

/* the state's bytes from FROM up to TO, whole cache lines of 64; STREAM:
   past the caches (OUT is then at a line's start) */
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
			DWORD const levels = port_raster_levels_read(&from->samplers[stage]);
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

/* Does the byte range overlap the queued target or its depth buffer? */
static inline __attribute__((always_inline)) int port_raster_target_overlap(struct port_raster_queued const *q,
	BYTE const *bits, size_t bytes)
{
	return port_raster_overlap(bits, bytes, q->target.bits, (size_t)q->target.pitch * q->target.height) ||
		(q->pixel_on && port_raster_overlap(bits, bytes, q->pixel.depth_bits,
			(size_t)q->pixel.depth_pitch * q->pixel.depth_height));
}

/* 1 when a stage's bytes meet memory a queued draw may write (its target's
   rows, its depth buffer's): an earlier draw in the queue can then change
   them before the draw is drawn, as it would have drawn into them first
   without the queue, so the check passes over such a stage */
static int port_raster_stage_fed(struct port_sampler const *sampler, size_t bytes)
{
	unsigned long n;
	for (n = port_raster_drawn_count; n != port_raster_queued_count; n++)
	{
		struct port_raster_queued const *q = &port_raster_queue[n % PORT_RASTER_QUEUE_DRAWS];
		if (port_raster_target_overlap(q, sampler->bits, bytes))
			return 1;
	}
	return 0;
}

/* Hashes a stage's texture and palette so the queue can check whether they changed.
   Uses FNV-1a's steps with its own starting value, a texture byte or palette word at a time. */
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
		for (i = 0; i < PORT_PALETTE_ENTRIES; i++)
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

/* Checks at handover whether the stage data or fog color changed while the draw was queued.
   Skips a stage if its texture overlaps an earlier queued target or depth buffer.
   The hash includes the palette, but the overlap test checks only the texture.
   The draw uses the fog color it was queued with (port_pixel_fog_hold). */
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
   flares and water), port_raster_list can answer the draw's own count. To do so
   the device's thread waits for the draw and every earlier one, drawing
   with the others meanwhile. A level's frame ends several tests, but the
   game reads each result two frames later.

   So where the device says that it takes such counts later
   (port_raster_visibility_later), a test's draw is queued like any other,
   with the test's serial, and port_raster_list answers 0. The draw's pixels,
   added up over its bands when it is counted done, are the count that would
   have been answered: the same draws before it, the same tests on the same
   words. The device asks for the counts when it wants them, in the draws'
   order (port_raster_visibility_read; graphics_raster.h has the calls). A
   draw is queued so only with a pixel state, which a test's draws have, as
   the depth test is on.

   HALO2_PORT_RASTER_VISIBILITY: unset or 1, this; 0, a test's count answered
   at once; check, this, and each such draw that writes nothing (no
   colour, no depth, no stencil: the flares') drawn at once as well, after
   every queued draw, its count compared with the queued one's. The counts
   go with the queue's notes. */
#define PORT_RASTER_VISIBILITY_OUT 512   /* counts kept: more than the queue's draws */
static struct port_raster_visibility
{
	unsigned long serial, number, pixels;   /* the test's, the draw's in the queue, and its count */
	int done;                               /* the count is there */
} port_raster_visibility_outs[PORT_RASTER_VISIBILITY_OUT];
/* the counts asked for and given back, both by the device's thread, and the
   next to be filled (as draws are counted done, in their order, with the
   queue's lock held) */
static unsigned long port_raster_visibility_asked, port_raster_visibility_given, port_raster_visibility_filled;
static int port_raster_visibility_on;          /* the device takes the counts later */
static int port_raster_visibility_last;        /* the last draw's count is to come; port_raster_visibility_queued clears this */
static int port_raster_visibility_mode = -1;   /* -1 not read yet, 0 off, 1 on, 2 the check */
static unsigned long port_raster_visibility_waited;       /* for the notes: the waits for a count that did wait */
static unsigned long port_raster_visibility_checked, port_raster_visibility_different;   /* the check's */

void port_raster_visibility_later(int on)
{
	if (port_raster_visibility_mode < 0)
		port_raster_visibility_mode = port_raster_check_mode("HALO2_PORT_RASTER_VISIBILITY");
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

/* Waits for all draws numbered before FIRST to finish. FIRST itself
   is outside the wait. One waiting thread at a time helps the drawing
   threads. Other waiting threads sleep until a draw finishes and try again. */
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

/* until the draws before FIRST are drawn; or with PORT_WAIT_ALL until every
   queued one is, and then their pixels counted (the device's thread alone) */
static void port_raster_drain_until(unsigned long first, enum port_wait_kind kind)
{
	int const all = kind == PORT_WAIT_ALL;
	unsigned long written;
	unsigned long long began = 0;
	if (!port_pipe_threads)
		return;
	/* (the draw held too, unless the wait is for earlier ones) */
	if (all || (long)(first - __atomic_load_n(&port_raster_queued_count, __ATOMIC_ACQUIRE)) > 0)
		port_raster_held_out();
	pthread_mutex_lock(&port_raster_queue_lock);
	/* (the thread that waits for all is the one that queues, so the queued
	   count stands still here) */
	if (all)
		first = port_raster_queued_count;
	if ((long)(port_raster_drawn_count - first) < 0)
	{
		port_raster_waited[kind]++;
		if (port_raster_queue_notes)
			began = port_steady_ns();
	}
	pthread_mutex_unlock(&port_raster_queue_lock);
	port_raster_wait_drawn(first);
	pthread_mutex_lock(&port_raster_queue_lock);
	written = all ? port_raster_queue_written : 0;
	if (all)
		port_raster_queue_written = 0;
	if (began)
		port_raster_waited_ns[kind] += port_steady_ns() - began;
	pthread_mutex_unlock(&port_raster_queue_lock);
	if (written)
		port_target_counts.pixels += written;
}

static void port_raster_drain(void)
{
	port_raster_all_asked++;
	port_raster_drain_until(0, PORT_WAIT_ALL);
}

/* Returns the pixel count accumulated for completed queued draws but not yet added to port_target_counts.pixels,
   without waiting for draws. A present can skip the full wait that transfers this count.
   Only the device thread combines the two counts, since it alone transfers pixels between them. */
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

/* the memory's epoch (graphics_target.h) as this file's own draws, clears and
   copies leave it: the device moves it on by one after each. Where it has
   gone further than that, the memory may have changed */
static unsigned long port_raster_epoch;
static int port_raster_moved;   /* it had, at the last draw */

/* one more draw, clear or copy that writes the memory */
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

static int port_raster_queue_on(void)
{
	if (!port_raster_queue_mode)
	{
		char const *asked = getenv("HALO2_PORT_RASTER_QUEUE");
		port_raster_queue_check = asked && !strcmp(asked, "check");
		port_raster_queue_notes = asked && (!strcmp(asked, "notes") || port_raster_queue_check);
		port_raster_queue_mode = asked && !strcmp(asked, "0") ? PORT_QUEUE_OFF : PORT_QUEUE_WAITING;
	}
	return port_raster_queue_mode == PORT_QUEUE_ON;
}

/* a wait has come: from the first one on, draws may be queued */
static void port_raster_queue_begun(void)
{
	if (!port_raster_queue_mode)
		port_raster_queue_on();
	if (port_raster_queue_mode == PORT_QUEUE_WAITING)
		port_raster_queue_mode = PORT_QUEUE_ON;
}

/* the queue's notes, a line for each subject: every 4096 waits for all
   draws, and every 32768 draws after the last ones, as a run may have few
   such waits. Each count stands behind its name: port/speed/measure/drawing_log.py
   makes a table of them */
static unsigned long port_raster_notes_at, port_raster_notes_asked;   /* the draws and the waits by the last ones */

static void port_raster_notes(void)
{
	unsigned long long const since = port_raster_began_ns ? port_steady_ns() - port_raster_began_ns : 0;
	port_raster_notes_at = port_raster_queued_count;
	port_raster_notes_asked = port_raster_all_asked;
	fprintf(stderr, "raster notes, queue: draws queued %lu, small draws put behind the one before them %lu, clears queued %lu, "
		"copies queued %lu, swizzled targets' rows queued %lu, stages read from a copy as the draw writes their memory %lu\n",
		port_raster_queued_count, port_raster_joined, port_raster_queue_clears, port_raster_queue_copies,
		port_raster_queue_swizzled, port_raster_own_copies);
	fprintf(stderr, "raster notes, waits of the device's thread: for every draw %lu, of them with draws in the queue %lu, "
		"for some memory alone %lu, of them for queued draws on it %lu, queued draws left undrawn by them %lu, "
		"for a copy or a visibility test %lu, for a free place %lu, ms since the queue began %llu, "
		"ms waited for every draw %llu, ms waited for some memory %llu, ms waited for a copy or a visibility test %llu, "
		"ms waited for a free place %llu\n", port_raster_all_asked, port_raster_waited[PORT_WAIT_ALL],
		port_raster_memory_asked, port_raster_waited[PORT_WAIT_MEMORY], port_raster_memory_left,
		port_raster_waited[PORT_WAIT_ONE], port_raster_waited[PORT_WAIT_PLACE], since / 1000000ull,
		port_raster_waited_ns[PORT_WAIT_ALL] / 1000000ull, port_raster_waited_ns[PORT_WAIT_MEMORY] / 1000000ull,
		port_raster_waited_ns[PORT_WAIT_ONE] / 1000000ull, port_raster_waited_ns[PORT_WAIT_PLACE] / 1000000ull);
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
	port_pipe_note();
	port_threads_note();
}

/* Finish every draw before invalidating and reclaiming cached texture levels. */
static inline __attribute__((always_inline)) void port_raster_drain_and_invalidate(void)
{
	port_raster_drain();
	port_pixel_kept_moved();
	port_pixel_kept_tidy(port_raster_queued_count, port_raster_queued_count);
}

/* Waits for all queued drawing to finish and adds its pixels to the device's count. */
void port_raster_finish(void)
{
	port_raster_queue_begun();
	port_raster_drain_and_invalidate();
	if (port_raster_queue_notes && port_raster_all_asked - port_raster_notes_asked >= 4096)
		port_raster_notes();
}

/* ---- a place in the queue ---- */

/* the queue's next free place, waited for; NULL when the host gives no
   thread. It is the device's thread's until port_raster_place_filled. The
   first one starts the drawing threads */
static struct port_raster_queued *port_raster_place(void)
{
	port_raster_held_out();
	if (!port_pipe_threads)
	{
		if (!port_pipe_start())
		{
			port_raster_queue_mode = PORT_QUEUE_OFF;
			return NULL;
		}
		port_raster_began_ns = port_steady_ns();
	}
	/* (this thread alone queues, and the drawn count moves on once a draw's
	   place is done with) */
	if (port_raster_queued_count - __atomic_load_n(&port_raster_drawn_count, __ATOMIC_ACQUIRE) >= PORT_RASTER_QUEUE_DRAWS)
	{
		unsigned long long const began = port_raster_queue_notes ? port_steady_ns() : 0;
		port_raster_waited[PORT_WAIT_PLACE]++;
		port_raster_wait_drawn(port_raster_queued_count - (PORT_RASTER_QUEUE_DRAWS - PORT_RASTER_QUEUE_FREED));
		if (began)
			port_raster_waited_ns[PORT_WAIT_PLACE] += port_steady_ns() - began;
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

   The menus draw each letter of a text as a draw of its own: two triangles,
   about a hundred pixels, and all else as for the letter before it. Two in
   three draws of a heavy menu's frame are such letters and marks. But a draw
   costs the drawing threads as much with two triangles as with two hundred
   (its place in the queue, its plan, its list of corners, a wake-up and a
   look by every band it touches): some fifty times a letter's own pixels.

   So a small draw is filled in its place in the queue and held there. If the
   next draw is small too and the same in all but its triangles, they go
   behind those of the draw held, and nothing else is done for it. Any other
   draw, clear, copy or wait puts the draw held into the queue first; a wait
   for some memory does so when the draw held reads or writes it. (A wait for
   earlier draws leaves it held, so that how many join does not go by the
   threads' timing.)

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

   Each draw that joins has at most PORT_RASTER_JOIN_COUNT triangles, the
   draw they make at most PORT_RASTER_JOIN_MOST. And nothing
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

unsigned short port_raster_x87_control(void)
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
   stage reads need not be kept: port_raster_state_keep) */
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
		DWORD const levels = port_raster_levels_read(s);
		if (memcmp(s, &b->samplers[stage], offsetof(struct port_sampler, mips)) != 0 ||
			memcmp(s->mips, b->samplers[stage].mips, levels * sizeof(s->mips[0])) != 0)
			return 0;
	}
	return 1;
}

/* in the SSE unit's control word, the marks of exceptions so far:
   no part of a draw's rounding */
#define PORT_SSE_MARKS 0x3fu

/* whether a stage is of texture mode 6, which moves its read by numbers of
   the device's (port_pixel_push_words); the first stage cannot be */
static int port_raster_reads_pushed(struct port_pixel_state const *pixel)
{
	return pixel->texture_modes[1] == 6 || pixel->texture_modes[2] == 6 || pixel->texture_modes[3] == 6;
}

static void port_raster_list_fill(struct port_triangle *to, struct port_triangle_list const *list);

/* Replace a slot's triangle capacity and track the queue's total and peak. */
static inline __attribute__((always_inline)) void port_raster_set_room(struct port_raster_queued *q, unsigned room)
{
	port_raster_lists_room = port_raster_lists_room - q->room + room;
	q->room = room;
	if (port_raster_lists_longest < port_raster_lists_room)
		port_raster_lists_longest = port_raster_lists_room;
}

/* a small draw put behind the one held, where all but its triangles is the
   same: 1 when it is */
static int port_raster_join(struct port_target const *target, struct port_triangle_list const *list, DWORD x0, DWORD y0,
	DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state const *pixel)
{
	struct port_raster_queued *q = &port_raster_queue[port_raster_queued_count % PORT_RASTER_QUEUE_DRAWS];
	unsigned const count = list->count;
	struct port_raster_holes holes;
	DWORD push[PORT_TEXTURE_STAGES][4];
	/* (past KEPT the queue's places give long lists back as small draws go
	   round them, so each goes by itself) */
	if (port_raster_lists_room > PORT_RASTER_LISTS_KEPT || q->count + count > PORT_RASTER_JOIN_MOST ||
		q->x0 != x0 || q->y0 != y0 || q->x1 != x1 || q->y1 != y1 || q->mask != mask ||
		memcmp(&q->target, target, sizeof(*target)) != 0 ||
		q->sse_control != (_mm_getcsr() & ~PORT_SSE_MARKS) || q->x87_control != port_raster_x87_control() ||
		q->fog_word != port_pixel_fog_word() || !port_raster_state_same(&q->pixel, pixel))
		return 0;
	port_raster_holes_of(&holes);
	if (holes.on != q->holes.on || (holes.on && memcmp(holes.rows, q->holes.rows, sizeof(holes.rows)) != 0))
		return 0;
	if (port_raster_reads_pushed(pixel))
	{
		port_pixel_push_words(push);
		if (memcmp(push, q->push, sizeof(push)) != 0)
			return 0;
	}
	if (q->count + count > q->room)
	{
		/* (twice the room: a draw's list has 64 triangles' at first) */
		unsigned room = q->room * 2;
		struct port_triangle *more;
		if (port_raster_lists_room + q->room > PORT_RASTER_LISTS_MOST)
			return 0;
		more = realloc(q->triangles, (size_t)room * sizeof(*more));
		if (!more)
			return 0;
		q->triangles = more;
		port_raster_set_room(q, room);
	}
	port_raster_list_fill(q->triangles + q->count, list);
	q->count += count;
	port_raster_joined++;
	return 1;
}

/* ---- a draw put into the queue ---- */

/* Copies COUNT triangles from FROM to TO. For a queued draw, the drawing
   threads read the copy and the device thread has no further use for it.
   Stores that bypass the caches take a third less time here than the
   processor's own string move. The copy starts one word at a time up to
   the first 16-byte boundary, then stores 16 bytes at a time and finishes
   with the remaining words.

   Handing the caller's list to the drawing threads would save nothing.
   The device would write its next triangles into a list the drawing
   threads read last. Each list in turn would grow to fit the longest draw. */
static inline __attribute__((always_inline)) void port_raster_list_copy(struct port_triangle *to,
	struct port_triangle const *from, unsigned count)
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
}

/* Copies the draw's triangles into its queue slot. If the device supplies
   corner numbers, this thread builds the triangles here for the first
   time, four at a time in local storage. Four triangles occupy 87 blocks
   of 16 bytes, so each full group preserves the starting alignment.
   An aligned group takes 87 stores of 16 bytes.
   The fence makes the stores visible before port_raster_place_filled
   publishes the slot. This function stays out of line so a sampling
   profiler shows the copy under this name. */
static __attribute__((noinline)) void port_raster_list_fill(struct port_triangle *to, struct port_triangle_list const *list)
{
	struct port_triangle four[4];
	unsigned i, k, n;
	if (list->triangles)
		port_raster_list_copy(to, list->triangles, list->count);
	else
		for (i = 0; i < list->count; i += n)
		{
			n = list->count - i < 4 ? list->count - i : 4;
			for (k = 0; k < n; k++)
				port_triangle_of_places(&four[k], list->vertices, list->corners[i + k]);
			port_raster_list_copy(to + i, four, n);
		}
	_mm_sfence();
}

/* the same list written out, for the few draws whose triangles the device's
   thread reads itself; the next such list reuses the memory; 0 without room */
static int port_raster_list_written(struct port_triangle_list *list)
{
	static struct port_triangle *written;
	static unsigned room;
	if (list->triangles)
		return 1;
	if (room < list->count)
	{
		struct port_triangle *more = realloc(written, (size_t)list->count * sizeof(*more));
		if (!more)
			return 0;
		written = more;
		room = list->count;
	}
	port_raster_list_fill(written, list);
	list->triangles = written;
	return 1;
}

/* every other place's list given back, once the queue is drawn */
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
			port_raster_set_room(&port_raster_queue[i], 0);
		}
}

/* room for COUNT triangles in a place; 0 without memory for it. (The old
   list's triangles are drawn: nothing of it is kept) */
static int port_raster_list_room(struct port_raster_queued *q, unsigned count)
{
	unsigned room = PORT_RASTER_LIST_MIN;
	if (q->room >= count && !(q->room / 4 > count && q->room > PORT_RASTER_LIST_MIN &&
		port_raster_lists_room > PORT_RASTER_LISTS_KEPT))
		return 1;
	while (room < count)
		room *= 2;
	if (room > q->room && port_raster_lists_room - q->room + room > PORT_RASTER_LISTS_MOST)
		port_raster_lists_empty(q);
	free(q->triangles);
	q->triangles = malloc((size_t)room * sizeof(*q->triangles));
	port_raster_set_room(q, q->triangles ? room : 0);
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

/* Set the target rectangle and reset the draw fields when reusing a queue slot.
   Keep the triangle storage and its capacity for later draws. */
static inline __attribute__((always_inline)) void port_raster_prepare_slot(struct port_raster_queued *q,
	enum port_queued_kind kind, struct port_target const *target, DWORD x0, DWORD y0, DWORD x1, DWORD y1)
{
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
}

/* Returns 1 if the queue takes the draw, including a draw held for
   joining or added to an earlier draw. Returns 0 if no drawing thread
   starts or there is no room for the triangles. The caller then tries
   to draw the triangles itself.
   With ANSWERED set, the caller waits for the draw and takes its pixel count. */
static int port_raster_enqueue(struct port_target const *target, struct port_triangle_list const *list, DWORD x0, DWORD y0,
	DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state const *pixel, int answered)
{
	struct port_raster_queued *q;
	unsigned const count = list->count;
	/* a small draw joins the one before it, or waits for the next */
	int joins = count <= PORT_RASTER_JOIN_COUNT && pixel && !port_raster_reads_own && !port_raster_queue_check &&
		!answered && !port_visibility_serial() &&
		(port_raster_join_value < 0 ? port_raster_join_read() : port_raster_join_value);
	if (port_raster_held && joins && !port_raster_moved &&
		port_raster_join(target, list, x0, y0, x1, y1, mask, pixel))
		return 1;
	q = port_raster_place();
	if (!q || !port_raster_list_room(q, count))
		return 0;
	port_raster_list_fill(q->triangles, list);
	port_raster_prepare_slot(q, PORT_QUEUED_DRAW, target, x0, y0, x1, y1);
	q->count = count;
	q->mask = mask;
	q->answered = answered;
	q->pixel_on = pixel != NULL;
	if (pixel)
	{
		port_raster_state_keep(&q->pixel, pixel);
		if (port_raster_queue_check)
			port_raster_hashes(q, pixel);
		if (port_raster_reads_pushed(pixel))
			port_pixel_push_words(q->push);
	}
	fegetenv(&q->environment);
	q->x87_control = port_raster_x87_control();
	q->sse_control = _mm_getcsr() & ~PORT_SSE_MARKS;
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
			port_raster_drain_until(v->number + 1, PORT_WAIT_ONE);
		}
		return;
	}
}

/* ---- a clear in the queue's order ----

   A clear done by the device itself has to wait for every queued draw first,
   and the queue runs empty behind it. So port_raster_clear puts the clear
   into the queue, between the draws queued before it and after it. Each band
   sets its own rows of the rectangle, in its order with the draws, so every
   pixel sees the draws and clears in their order and gets the word the
   device's own clear gives: the masked bytes from the colour, the others
   kept. A clear waits for earlier draws and is waited for by later ones as a
   draw is (graphics_meets.c).

   It is not queued with the queue off or not begun, while a visibility test
   counts, while the backend's check keeps its map, or with
   HALO2_PORT_RASTER_CLEAR=0, which holds for the copies below too: the device
   then waits and does the work itself. */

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

/* the queue's next place for a clear or a copy (KIND) over TARGET's rectangle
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
	port_raster_prepare_slot(q, kind, target, x0, y0, x1, y1);
	q->rows = NULL;
	return q;
}

/* the queue's next place for a copy of all of TARGET to or from ROWS */
static struct port_raster_queued *port_raster_place_of_copy(enum port_queued_kind kind, struct port_target const *target,
	BYTE *rows)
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

/* Queues a copy of the presented frame for the window or frame file. Each band copies its rows in queue
   order, so the copy includes only the draws and clears before it. On success the queue owns OUT,
   with room for the target's rows at four bytes per pixel, until port_raster_copy_wait returns for the ticket.
   A return of 0 leaves the caller to wait for queued draws before reading the target itself. */
int port_raster_copy(struct port_target const *target, void *out, unsigned long *ticket)
{
	if (!target || !target->bits || !out || !ticket || !target->width || !target->height ||
		!port_raster_place_of_copy(PORT_QUEUED_COPY, target, out))
		return 0;
	/* the number of the draw after it: drawn up to there, it is whole */
	*ticket = port_raster_queued_count + 1;
	port_raster_queue_copies++;
	/* (a frame's end) */
	port_pixel_kept_moved();
	port_pixel_kept_tidy(port_raster_queued_count, __atomic_load_n(&port_raster_drawn_count, __ATOMIC_ACQUIRE));
	port_raster_place_filled();
	return 1;
}

void port_raster_copy_wait(unsigned long ticket)
{
	port_raster_drain_until(ticket, PORT_WAIT_ONE);
}

/* ---- a swizzled target's rows in the queue's order ----

   The software path draws and clears a swizzled target in a copy of its
   pixels in rows, made before the draw and put back after it
   (graphics_target.c's port_swizzled_open and port_swizzled_close). Done by
   the device itself, each of the two waits for every queued draw, and a
   level's frame has several. So both go into the queue, where each band
   copies its own rows' pixels in its turn; a band that copies out what it
   put back itself waits for no other (port_pipe_banded), and a later draw
   that reads the target as a texture waits for the copy back, as for any
   draw it meets (graphics_meets.c).

   The rows stay this file's: one memory for each size met, used again for
   the next draw of that size without a wait, since each band uses it in the
   queue's order. Where the copy back cannot be queued after an open that
   was, the device waits and copies it itself from those rows. */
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
	if (!port_raster_place_of_copy(PORT_QUEUED_UNSWIZZLE, swizzled, size->rows))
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
			if (!port_raster_place_of_copy(PORT_QUEUED_SWIZZLE, swizzled, rows->bits))
				return 0;
			port_raster_epoch_own();
			port_pixel_kept_written(swizzled->bits, (size_t)swizzled->pitch * swizzled->height);
			port_raster_place_filled();
			return 1;
		}
	return 0;
}

/* ---- a wait for some memory alone ----

   The game asks whether a resource is busy before it frees or writes that
   resource's memory, a few hundred times a frame in a level. What the answer
   lets it do touches no other queued draw's memory, so the wait is for the
   last queued draw that reads or writes that memory, and there is none where
   no draw does. A null address or zero bytes waits for every draw. */

/* 1 when the BYTES from BITS on meet a queued draw's, clear's or copy's
   target, a depth buffer, a stage's texture or palette */
static int port_raster_queued_touches(struct port_raster_queued const *q, BYTE const *bits, size_t bytes)
{
	unsigned stage;
	if (port_raster_target_overlap(q, bits, bytes))
		return 1;
	if (!q->pixel_on)
		return 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_sampler const *sampler = &q->pixel.samplers[stage];
		if (sampler->on && sampler->bits &&
			(port_raster_overlap(bits, bytes, sampler->bits, port_raster_stage_bytes(sampler)) ||
				port_raster_overlap(bits, bytes, (BYTE const *)sampler->palette,
					PORT_PALETTE_ENTRIES * sizeof(*sampler->palette))))
			return 1;
	}
	return 0;
}

void port_raster_wait_memory(void const *bits, size_t bytes)
{
	unsigned long drawn, queued, until;
	port_raster_queue_begun();
	if (!bits || !bytes)
	{
		port_raster_drain_and_invalidate();
		return;
	}
	if (!port_pipe_threads)
	{
		port_pixel_kept_changes(bits, bytes);
		return;
	}
	port_raster_memory_asked++;
	/* (the draw held is held on when it does not touch the memory) */
	if (port_raster_held && port_raster_queued_touches(&port_raster_queue[port_raster_queued_count % PORT_RASTER_QUEUE_DRAWS],
			(BYTE const *)bits, bytes))
		port_raster_held_out();
	/* Look back to the last draw that touches this memory. UNTIL is the
	   ticket just past it. Both counters can wrap through zero. */
	drawn = __atomic_load_n(&port_raster_drawn_count, __ATOMIC_ACQUIRE);
	queued = port_raster_queued_count;
	for (until = queued; until != drawn; until--)
		if (port_raster_queued_touches(&port_raster_queue[(until - 1) % PORT_RASTER_QUEUE_DRAWS], bits, bytes))
			break;
	if (until == drawn)
		port_raster_memory_left += queued - __atomic_load_n(&port_raster_drawn_count, __ATOMIC_RELAXED);
	else
	{
		port_raster_memory_left += queued - until;
		port_raster_drain_until(until, PORT_WAIT_MEMORY);
	}
	/* (after the wait, or a draw still at the memory could find a kept level
	   right once more, just before the game writes it) */
	port_pixel_kept_changes(bits, bytes);
}

/* ---- the device's draw ---- */

/* a draw drawn here and now, whole, by this thread alone; the pixels written.
   The visibility check compares a queued draw's count with it */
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

/* Returns the pixel state for this draw. It returns PIXEL unless it
   copies at least one texture. Then it returns OWN, a copy of PIXEL
   whose affected stages point to the saved texture bytes.

   As in the drawing backend, a stage that reads memory the draw writes
   gets a copy taken before the draw. Otherwise bands running at the same
   time could read old or new pixels from other rows depending on which
   thread gets there first. Even one thread could read pixels it just drew.

   A stage that reads only each pixel's own texel needs no target copy.
   port_raster_own_texel recognizes the game's once-a-frame copy of the
   whole screen onto itself.

   Before reusing the storage, this thread waits for all earlier draws
   to finish so none still reads it. If allocation fails for a stage,
   that stage reads the original memory as it stands. */
static BYTE *port_raster_own_copy[PORT_TEXTURE_STAGES];
static size_t port_raster_own_room[PORT_TEXTURE_STAGES];

static struct port_pixel_state *port_raster_own_read(struct port_target const *target, struct port_triangle_list *list,
	DWORD mask, struct port_pixel_state *pixel, struct port_pixel_state *own)
{
	struct port_pixel_state *with = pixel;
	unsigned stage;
	port_raster_reads_own = 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_sampler const *s = &pixel->samplers[stage];
		size_t const page_mask = PORT_VIDEO_PAGE - 1;
		size_t bytes, off, needed;
		int target_overlap, depth_overlap, copy_target, copy_depth;
		BYTE *to;
		if (!s->on || !s->bits)
			continue;
		bytes = port_raster_stage_bytes(s);
		target_overlap = port_raster_overlap(s->bits, bytes, target->bits, (size_t)target->height * target->pitch);
		depth_overlap = port_raster_overlap(s->bits, bytes, pixel->depth_bits,
			(size_t)pixel->depth_height * pixel->depth_pitch);
		/* Even a read that needs no copy prevents joining this draw to another. */
		port_raster_reads_own |= target_overlap || depth_overlap;
		copy_target = mask && target_overlap &&
			!(port_raster_list_written(list) && port_raster_own_texel(target, pixel, stage, list->triangles, list->count));
		copy_depth = depth_overlap && ((pixel->depth && pixel->writes_depth) || pixel->stencil);
		if (!copy_target && !copy_depth)
			continue;
		if (with == pixel)
			port_raster_drain();
		/* Allow one page to round the allocation up and another to restore
		   the original offset for aligned reads and alignment tests. */
		off = (size_t)s->bits & page_mask;
		needed = bytes + 2 * PORT_VIDEO_PAGE;
		if (port_raster_own_room[stage] < needed)
		{
			free(port_raster_own_copy[stage]);
			port_raster_own_copy[stage] = malloc(needed);
			port_raster_own_room[stage] = port_raster_own_copy[stage] ? needed : 0;
			if (!port_raster_own_copy[stage])
				continue;
		}
		if (with == pixel)
		{
			*own = *pixel;
			with = own;
		}
		to = (BYTE *)(((size_t)port_raster_own_copy[stage] + page_mask) & ~page_mask) + off;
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
   its map, which it reads at a present; and a visibility test's draw only
   where the device takes its count later, and there is room for it */
static int port_raster_later(struct port_pixel_state const *pixel)
{
	if (port_close_map)
		return 0;
	return !port_visibility_serial() || (port_raster_visibility_on && pixel &&
		port_raster_visibility_asked - port_raster_visibility_given < PORT_RASTER_VISIBILITY_OUT);
}

unsigned long port_raster_list(struct port_target const *target, struct port_triangle_list const *given,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state *pixel)
{
	struct port_triangle_list list = *given;
	static unsigned since;   /* the draws counted here, to tidy the kept levels now and then */
	struct port_pixel_state own;
	int later;
	port_raster_epoch_own();
	/* (else a frame's end does it, but a run that shows its frames nowhere
	   copies none and may never wait for every draw) */
	if ((++since & 1023) == 0 && !port_raster_held)
		port_pixel_kept_tidy(port_raster_queued_count, __atomic_load_n(&port_raster_drawn_count, __ATOMIC_ACQUIRE));
	/* a draw that writes no colour still runs its depth and stencil tests, and
	   while a visibility test counts, its pixels are counted; with none of
	   these it changes nothing */
	if ((!mask && !pixel && !port_visibility_serial()) || x0 >= x1 || y0 >= y1)
		return 0;
	if (pixel)
		pixel = port_raster_own_read(target, &list, mask, pixel, &own);
	port_pixel_kept_written(target->bits, (size_t)target->pitch * target->height);
	if (pixel)
		port_pixel_kept_written(pixel->depth_bits, (size_t)pixel->depth_pitch * pixel->depth_height);
	later = port_raster_later(pixel);
	if (!port_raster_queue_on() || !port_raster_enqueue(target, &list, x0, y0, x1, y1, mask, pixel, !later))
	{
		port_raster_drain();
		return port_raster_list_written(&list) ?
			port_raster_alone(target, list.triangles, list.count, x0, y0, x1, y1, mask, pixel) : 0;
	}
	if (!later)
	{
		unsigned long const number = port_raster_queued_count;
		port_raster_wait_drawn(number);
		return port_raster_queue[(number - 1) % PORT_RASTER_QUEUE_DRAWS].pixels;
	}
	if (port_raster_visibility_last && port_raster_visibility_mode == 2 && !mask && !pixel->writes_depth && !pixel->stencil &&
		port_raster_list_written(&list))
		port_raster_visibility_compare(target, list.triangles, list.count, x0, y0, x1, y1, pixel);
	return 0;
}

/* ---- for the tests ---- */

/* Sets the starting draw number for a test before the drawing threads start. */
void port_raster_number_from(unsigned long number)
{
	if (port_pipe_threads)
		return;
	port_raster_queued_count = port_raster_drawn_count = number;
	port_pipe_number_from(number);
	port_raster_notes_at = number;
}

/* Reports the current and peak capacity of the queue's triangle lists in bytes. */
void port_raster_lists_bytes(unsigned long bytes[2])
{
	bytes[0] = port_raster_lists_room * sizeof(struct port_triangle);
	bytes[1] = port_raster_lists_longest * sizeof(struct port_triangle);
}
