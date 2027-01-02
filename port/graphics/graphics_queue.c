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
   (port_target_counts.pixels). For a draw left in the queue with its count to come,
   port_raster_list answers 0 and its pixels go there at the next wait for every draw.

   HALO2_PORT_RASTER_QUEUE controls the queue. Unset or 1 enables it.
   With 0 the device thread draws each draw at once. With notes the queue
   also prints counts to the error output from time to time.
   With check it also compares texture and palette hashes at handover.
   It skips a stage if an earlier draw may write its texture or palette. */

#define _GNU_SOURCE

#include <fenv.h>
#include <pthread.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_visibility.h"
#include "graphics_queue_internal.h"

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
   yet ("small draws joined"): the next draw may join it.
   port_raster_held_out puts the draw held into the queue, if there is one */
static int port_raster_held;
static void port_raster_held_out(void);

/* for the notes: what the device's thread waited for */
static unsigned long port_raster_all_asked;            /* the waits for every draw, also with none queued */
static unsigned long port_raster_memory_asked;         /* and for some memory, also with no draw on it */
static unsigned long port_raster_memory_left;          /* the queued draws the second kind need not wait for */
static unsigned long port_raster_waited[PORT_WAIT_KINDS];            /* the waits that found such draws undrawn */
static unsigned long long port_raster_waited_ns[PORT_WAIT_KINDS];    /* their wall time, taken with the notes on */
static unsigned long long port_raster_began_ns;        /* when the queue began, for the time they are a share of */
static unsigned long port_raster_own_copies;           /* stages turned to a copy (port_raster_own_read) */
static unsigned long port_raster_joined;               /* the draws that joined another */
/* Handover counts these without the queue lock while the device can read them for the notes. */
static unsigned long port_raster_queue_checked;        /* stages compared */
static unsigned long port_raster_queue_changed;        /* of them, those whose bytes changed while queued */
static unsigned long port_raster_queue_fed;            /* stages passed over because a queued draw may write them */
static unsigned long port_raster_queue_fog_changed;    /* draws with a pixel program whose fog color changed meanwhile */

static unsigned long port_raster_lists_emptied;        /* the times the places' memory was given back at the bound */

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

/* Return 1 if the texture or any palette entry overlaps queued draw Q's
   target or depth buffer. Both checks hash the whole palette. */
static int port_raster_stage_overlaps_target(struct port_raster_queued const *q,
	struct port_sampler const *sampler, size_t bytes)
{
	return port_raster_target_overlap(q, sampler->bits, bytes) ||
		(sampler->palette && port_raster_target_overlap(q, (BYTE const *)sampler->palette,
			PORT_PALETTE_ENTRIES * sizeof(*sampler->palette)));
}

/* Return 1 if the texture or palette overlaps an earlier queued entry's
   target or depth buffer. Only this thread can reuse a queue slot.
   Acquire the count to see retired draws' writes before hashing their bytes. */
static int port_raster_stage_fed(struct port_sampler const *sampler, size_t bytes)
{
	unsigned long n = __atomic_load_n(&port_raster_drawn_count, __ATOMIC_ACQUIRE);
	for (; n != port_raster_queued_count; n++)
	{
		struct port_raster_queued const *q = &port_raster_queue[n % PORT_RASTER_QUEUE_DRAWS];
		if (port_raster_stage_overlaps_target(q, sampler, bytes))
			return 1;
	}
	return 0;
}

/* Hashes a stage's texture and palette so the queue can check whether they changed.
   Uses FNV-1a's steps with its own starting value, a texture byte or palette word at a time. */
static unsigned long long port_raster_sampler_hash(struct port_sampler const *sampler, size_t bytes)
{
	unsigned long long hash = 1469598103934665603ull;
	size_t i;
	for (i = 0; i < bytes; i++)
		hash = (hash ^ sampler->bits[i]) * 1099511628211ull;
	if (sampler->palette)
		for (i = 0; i < PORT_PALETTE_ENTRIES; i++)
			hash = (hash ^ sampler->palette[i]) * 1099511628211ull;
	return hash;
}

/* Return the stage hash, zero for an inactive stage or PORT_STAGE_HASH_SKIPPED
   for overlap with the target or depth buffer. Earlier writers to the
   sampled bytes have finished. */
unsigned long long port_pipe_stage_hash(struct port_raster_queued const *q, unsigned stage)
{
	struct port_sampler const *s = &q->pixel.samplers[stage];
	size_t bytes;
	if (!q->pixel_on || !s->on || !s->bits)
		return 0;
	bytes = port_raster_stage_bytes(s);
	if (port_raster_stage_overlaps_target(q, s, bytes))
		return PORT_STAGE_HASH_SKIPPED;
	return port_raster_sampler_hash(s, bytes);
}

/* Return the stage hash or zero for an inactive stage. At enqueue time
   return PORT_STAGE_HASH_SKIPPED if an earlier entry may change the bytes.
   At handover we compare only the stages that passed this check. */
static unsigned long long port_raster_queue_hash(struct port_sampler const *s, int at_enqueue)
{
	size_t bytes;
	if (!s->on || !s->bits)
		return 0;
	bytes = port_raster_stage_bytes(s);
	if (at_enqueue && port_raster_stage_fed(s, bytes))
		return PORT_STAGE_HASH_SKIPPED;
	return port_raster_sampler_hash(s, bytes);
}

static void port_raster_hashes(struct port_raster_queued *q, struct port_pixel_state const *pixel)
{
	unsigned stage;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		q->hashes[stage] = port_raster_queue_hash(&pixel->samplers[stage], 1);
}

/* Checks at handover whether the stage data or fog color changed while the draw was queued.
   Skips stages that earlier queued draws may write.
   The draw uses the fog color it was queued with (port_pixel_fog_hold). */
void port_raster_queue_checks(struct port_raster_queued const *q, unsigned long number)
{
	unsigned stage;
	DWORD now;
	if (!port_raster_queue_check || !q->pixel_on)
		return;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		if (q->hashes[stage] == PORT_STAGE_HASH_SKIPPED)
		{
			__atomic_add_fetch(&port_raster_queue_fed, 1, __ATOMIC_RELAXED);
			continue;
		}
		__atomic_add_fetch(&port_raster_queue_checked, 1, __ATOMIC_RELAXED);
		if (port_raster_queue_hash(&q->pixel.samplers[stage], 0) != q->hashes[stage] &&
			__atomic_add_fetch(&port_raster_queue_changed, 1, __ATOMIC_RELAXED) <= 20)
			fprintf(stderr, "raster queue check: draw %lu, stage %u: the bytes it reads changed while it "
				"was queued\n", number, stage);
	}
	port_pixel_fog_hold(0, 0);
	now = port_pixel_fog_word();
	if (q->pixel.program && now != q->fog_word)
		__atomic_add_fetch(&port_raster_queue_fog_changed, 1, __ATOMIC_RELAXED);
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

/* Waits until the draws before FIRST are drawn. With PORT_WAIT_ALL it ignores
   FIRST, waits until every queued draw is drawn and then adds their pixels to
   port_target_counts.pixels. That is for the device's thread alone. KIND also
   says under which kind the notes count the wait. */
void port_raster_drain_until(unsigned long first, enum port_wait_kind kind)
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

void port_raster_drain(void)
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

/* The memory epoch the queue expects after its own writes.
   The device advances the epoch after a software draw, a clear
   or a copy back to a swizzled target. It skips zero on wraparound.
   The queue expects an increase of one even then. See graphics_target.h
   and graphics_queue_rows.c. If the actual epoch differs, something else
   may have changed the memory. */
static unsigned long port_raster_epoch;
static int port_raster_moved;   /* the epochs differed at the last draw, clear or copy back */

void port_raster_epoch_own(void)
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

int port_raster_queue_on(void)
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

/* The queue's notes have a line for each subject. port_raster_finish prints
   them after at least 4096 waits for all draws since the last report.
   A run may have few waits, so PORT_RASTER_NOTE_DRAWS sets a second
   interval at compile time, by default 32768 queue entries. Each count follows its name so
   port/speed/measure/drawing_log.py can read the pairs into a table. */
#ifndef PORT_RASTER_NOTE_DRAWS
#define PORT_RASTER_NOTE_DRAWS 32768
#endif
static unsigned long port_raster_notes_at, port_raster_notes_asked;   /* the draws and the waits by the last ones */

static void port_raster_notes(void)
{
	unsigned long long const since = port_raster_began_ns ? port_steady_ns() - port_raster_began_ns : 0;
	unsigned long waits;
	unsigned long long waited_ns;
	/* A second thread can wait for a frame copy. Read its counters under
	   the same lock as port_raster_drain_until, then release it before printing. */
	pthread_mutex_lock(&port_raster_queue_lock);
	waits = port_raster_waited[PORT_WAIT_ONE];
	waited_ns = port_raster_waited_ns[PORT_WAIT_ONE];
	pthread_mutex_unlock(&port_raster_queue_lock);
	port_raster_notes_at = port_raster_queued_count;
	port_raster_notes_asked = port_raster_all_asked;
	fprintf(stderr, "raster notes, queue: draws queued %lu, small draws merged with the preceding draw %lu, clears queued %lu, "
		"copies queued %lu, swizzled targets' rows queued %lu, stages read from a copy as the draw writes their memory %lu\n",
		port_raster_queued_count, port_raster_joined, port_raster_rows_queued.clears,
		port_raster_rows_queued.copies, port_raster_rows_queued.swizzled, port_raster_own_copies);
	fprintf(stderr, "raster notes, waits of the device's thread: for every draw %lu, of them with draws in the queue %lu, "
		"for some memory alone %lu, of them for queued draws on it %lu, queued draws left undrawn by them %lu, "
		"for a copy or a visibility test %lu, for a free place %lu, ms since the queue began %llu, "
		"ms waited for every draw %llu, ms waited for some memory %llu, ms waited for a copy or a visibility test %llu, "
		"ms waited for a free place %llu\n", port_raster_all_asked, port_raster_waited[PORT_WAIT_ALL],
		port_raster_memory_asked, port_raster_waited[PORT_WAIT_MEMORY], port_raster_memory_left,
		waits, port_raster_waited[PORT_WAIT_PLACE], since / 1000000ull,
		port_raster_waited_ns[PORT_WAIT_ALL] / 1000000ull, port_raster_waited_ns[PORT_WAIT_MEMORY] / 1000000ull,
		waited_ns / 1000000ull, port_raster_waited_ns[PORT_WAIT_PLACE] / 1000000ull);
	fprintf(stderr, "raster notes, queue's check: stages compared %lu, changed while queued %lu, passed over as a queued draw "
		"writes them %lu, draws whose fog color changed while queued %lu\n",
		__atomic_load_n(&port_raster_queue_checked, __ATOMIC_RELAXED),
		__atomic_load_n(&port_raster_queue_changed, __ATOMIC_RELAXED),
		__atomic_load_n(&port_raster_queue_fed, __ATOMIC_RELAXED),
		__atomic_load_n(&port_raster_queue_fog_changed, __ATOMIC_RELAXED));
	port_raster_visibility_note();
	fprintf(stderr, "raster notes, triangles' memory: million bytes %u, at most %u, given back at the bound %lu\n",
		(unsigned)(port_queued_bytes / 1000000u), (unsigned)(port_queued_bytes_most / 1000000u), port_raster_lists_emptied);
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

/* Returns 1 while a wait for every draw has nothing to do: no drawing thread has started, and no texture level or written
   range is kept. port_raster_wait asks this before it waits, so asking counts as a wait: from the first one on, draws may
   be queued. */
int port_raster_unused(void)
{
	port_raster_queue_begun();
	return !port_pipe_threads && port_pixel_kept_none();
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
struct port_raster_queued *port_raster_place(void)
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
void port_raster_place_filled(void)
{
	__atomic_store_n(&port_raster_queued_count, port_raster_queued_count + 1, __ATOMIC_SEQ_CST);
	port_pipe_call_on();
	if (port_raster_queue_notes && port_raster_queued_count - port_raster_notes_at >= PORT_RASTER_NOTE_DRAWS)
		port_raster_notes();
}

/* ---- small draws joined ----

   The menus draw each letter of a text as a draw of its own: two triangles,
   about a hundred pixels, and all else as for the letter before it. Two in
   three draws of a heavy menu's frame are such letters and marks. Even
   for two triangles the drawing threads can have a plan to prepare, a
   list of corners to fill and bands to wake. That overhead can cost some
   fifty times a letter's own pixels.

   So a small draw eligible for joining is held in its place in the queue.
   If the next draw is also eligible and differs only in its triangles,
   the queue appends them to the held draw. Any other draw, clear, copy
   or wait for all draws puts the draw held into the queue first. A wait
   for some memory does so when the draw held reads or writes it. (A wait for
   earlier draws leaves it held, so that how many join does not go by the
   threads' timing.)

   One draw of both lists gives every pixel what the two draws gave it: a
   band takes a draw's triangles in their order, each one's tests, blend
   and writes after those of the triangles before it at the same pixel (the
   pixels that wait for a later triangle go out before a pixel at their
   place is looked at). The same in all but its triangles: the target, the
   rectangle, the mask, the pixel state with every level its stages read,
   the processor's rounding, the fog's color, the stipple pattern and the
   numbers of texture mode 6. And nothing but this file's draws may have
   touched the memory since (port_memory_epoch). Never joined: a draw that
   reads its own target or depth buffer as a texture, a visibility test's
   draw, and any draw under the queue's check.

   Each draw that joins has at most PORT_RASTER_JOIN_COUNT triangles, the
   draw they make at most PORT_RASTER_JOIN_MOST. And nothing is joined
   while the triangle buffers together hold more than PORT_QUEUED_KEPT
   bytes. A place can take a smaller buffer only when its turn comes round
   again, and a draw that joins another does not move the queue on.

   HALO2_PORT_RASTER_JOIN=0: never. */
#define PORT_RASTER_JOIN_COUNT 32       /* the most triangles in each draw before joining */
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

/* in the SSE unit's control word, the marks of exceptions so far:
   no part of a draw's rounding */
#define PORT_SSE_MARKS 0x3fu

/* whether a stage is of texture mode 6, which moves its read by numbers of
   the device's (port_pixel_push_words); the first stage cannot be */
static int port_raster_reads_pushed(struct port_pixel_state const *pixel)
{
	return pixel->texture_modes[1] == PORT_MODE_BUMP || pixel->texture_modes[2] == PORT_MODE_BUMP ||
		pixel->texture_modes[3] == PORT_MODE_BUMP;
}

/* On 64-bit hosts the padding between physical and bits can differ from draw to draw. */
static int port_raster_target_same(struct port_target const *a, struct port_target const *b)
{
	return a->physical == b->physical && a->bits == b->bits && a->width == b->width && a->height == b->height &&
		a->pitch == b->pitch && a->format == b->format && a->depth == b->depth && a->swizzled == b->swizzled;
}

/* Tries to append a small draw's triangles to the held draw.
   The draws must match in their target, rectangle, mask, pixel state,
   rounding controls, fog color and active stipple pattern. The comparison
   includes each active sampler's first mip_levels entries and the bump
   matrices if a stage uses texture mode 6.
   Returns 1 if it appends them or 0 if it leaves the held draw intact. */
static int port_raster_join(struct port_target const *target, struct port_triangle_list const *list, DWORD x0, DWORD y0,
	DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state const *pixel)
{
	struct port_raster_queued *q = &port_raster_queue[port_raster_queued_count % PORT_RASTER_QUEUE_DRAWS];
	struct port_raster_holes holes;
	DWORD push[PORT_TEXTURE_STAGES][4];
	/* (past KEPT the queue's places give long lists back as small draws go
	   round them, so each goes by itself) */
	if (port_queued_bytes > PORT_QUEUED_KEPT || q->triangles.band_list.count + list->count > PORT_RASTER_JOIN_MOST ||
		q->x0 != x0 || q->y0 != y0 || q->x1 != x1 || q->y1 != y1 || q->mask != mask ||
		!port_raster_target_same(&q->target, target) ||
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
	if (!port_queued_triangles_add(&q->triangles, list))
		return 0;
	port_raster_joined++;
	return 1;
}

/* ---- a draw put into the queue ---- */

void port_raster_lists_empty(struct port_queued_triangles const *but)
{
	unsigned i;
	port_raster_drain();
	port_raster_lists_emptied++;
	port_pipe_lists_empty();
	for (i = 0; i < PORT_RASTER_QUEUE_DRAWS; i++)
		if (&port_raster_queue[i].triangles != but)
			port_queued_triangles_free(&port_raster_queue[i].triangles);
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
	/* Only a small draw with pixel state and a deferred answer can join or wait for the next. */
	int joins = list->count <= PORT_RASTER_JOIN_COUNT && pixel && !port_raster_reads_own && !port_raster_queue_check &&
		!answered && !port_visibility_serial() &&
		(port_raster_join_value < 0 ? port_raster_join_read() : port_raster_join_value);
	if (port_raster_held && joins && !port_raster_moved &&
		port_raster_join(target, list, x0, y0, x1, y1, mask, pixel))
		return 1;
	q = port_raster_place();
	if (!q || !port_queued_triangles_put(&q->triangles, list, joins ? PORT_RASTER_JOIN_MOST : 0))
		return 0;
	port_raster_prepare_slot(q, PORT_QUEUED_DRAW, target, x0, y0, x1, y1);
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

/* the triangles of a draw made at once, which has no place in the queue */
static struct port_queued_triangles port_raster_at_once;

/* Draws a draw here and now, by this thread alone: at once, or piece by piece if there is no memory for all its triangles.
   Returns the number of pixels that pass the tests. The visibility check compares a queued draw's count with it. */
static unsigned long port_raster_alone(struct port_target const *target, struct port_triangle_list const *list,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state *pixel)
{
	struct port_band_triangles piece;
	struct port_raster_holes holes;
	struct port_pixel_plan *plan;
	unsigned long written = 0, weighed;
	unsigned from;
	int whole;   /* there is memory for all the triangles */
	x1 = x1 < target->width ? x1 : target->width;
	y1 = y1 < target->height ? y1 : target->height;
	if (x0 >= x1 || y0 >= y1)
		return 0;
	whole = port_queued_triangles_put(&port_raster_at_once, list, 0);
	if (whole)
		piece = port_raster_at_once.band_list;
	port_raster_holes_of(&holes);
	port_raster_holes_hold(&holes);
	plan = pixel ? port_pixel_plan_begin(pixel) : NULL;   /* (none with HALO2_PORT_PIXEL_PLAN=0: interpreted) */
	port_pixel_plan_dark(plan, pixel, mask);
	for (from = 0; from < list->count; from += piece.count)
	{
		if (!whole)
			port_triangles_piece(&piece, list, from);
		port_raster_plan_own(plan, target, pixel, &piece);
		if (port_raster_bands_of(target, &piece, x0, y0, x1, y1, pixel, plan, 1, NULL, &weighed))
			written += port_raster_band(target, &piece, x0, y0, x1, y1, mask, pixel, plan, 0, 1, NULL);
		port_pixel_counts.perspective += weighed;
	}
	port_pixel_plan_end(plan);
	port_raster_holes_hold(NULL);
	return written;
}

/* each stage's copy of the texture bytes that a draw both reads and writes (port_raster_own_read), and its size */
static BYTE *port_raster_own_copy[PORT_TEXTURE_STAGES];
static size_t port_raster_own_room[PORT_TEXTURE_STAGES];

/* Returns 1 if each pixel of the draw is known to read its own texel alone at this stage. A list of more than
   PORT_OWN_TRIANGLES triangles is not looked at and gives 0. */
static int port_raster_list_own_texel(struct port_target const *target, struct port_pixel_state const *pixel, unsigned stage,
	struct port_triangle_list const *list)
{
	struct port_triangle written[PORT_OWN_TRIANGLES];
	unsigned t;
	if (list->count > PORT_OWN_TRIANGLES)
		return 0;
	if (list->triangles)
		return port_raster_own_texel(target, pixel, stage, list->triangles, list->count);
	for (t = 0; t < list->count; t++)
		port_triangle_of_places(&written[t], list->vertices, list->corners[t]);
	return port_raster_own_texel(target, pixel, stage, written, list->count);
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
static struct port_pixel_state *port_raster_own_read(struct port_target const *target, struct port_triangle_list const *list,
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
		copy_target = mask && target_overlap && !port_raster_list_own_texel(target, pixel, stage, list);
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
		/* Bypass cached levels here. A later copy can reuse the same bytes. */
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
	return !port_visibility_serial() || (pixel && port_raster_visibility_takes());
}

unsigned long port_raster_list(struct port_target const *target, struct port_triangle_list const *list,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state *pixel)
{
	static unsigned since;   /* the draws counted here, to tidy the kept levels now and then */
	struct port_pixel_state own;
	int later;
	port_raster_epoch_own();
	/* Every 1024 draws, tidy the kept levels unless a draw is held outside
	   the queued count. Queuing a frame copy does it too, but a run that shows
	   its frames nowhere copies none and may never wait for every draw. */
	if ((++since & 1023) == 0 && !port_raster_held)
		port_pixel_kept_tidy(port_raster_queued_count, __atomic_load_n(&port_raster_drawn_count, __ATOMIC_ACQUIRE));
	/* a draw that writes no color still runs its depth and stencil tests, and
	   while a visibility test counts, its pixels are counted; with none of
	   these it changes nothing */
	if ((!mask && !pixel && !port_visibility_serial()) || x0 >= x1 || y0 >= y1)
		return 0;
	if (pixel)
		pixel = port_raster_own_read(target, list, mask, pixel, &own);
	port_pixel_kept_written(target->bits, (size_t)target->pitch * target->height);
	if (pixel)
		port_pixel_kept_written(pixel->depth_bits, (size_t)pixel->depth_pitch * pixel->depth_height);
	later = port_raster_later(pixel);
	if (!port_raster_queue_on() || !port_raster_enqueue(target, list, x0, y0, x1, y1, mask, pixel, !later))
	{
		port_raster_drain();
		return port_raster_alone(target, list, x0, y0, x1, y1, mask, pixel);
	}
	if (!later)
	{
		unsigned long const number = port_raster_queued_count;
		port_raster_wait_drawn(number);
		return port_raster_queue[(number - 1) % PORT_RASTER_QUEUE_DRAWS].pixels;
	}
	if (port_raster_visibility_checks() && !mask && !pixel->writes_depth && !pixel->stencil)
	{
		/* (it writes nothing, so it can be drawn again, after every queued draw) */
		port_raster_drain();
		port_raster_visibility_compare(port_raster_alone(target, list, x0, y0, x1, y1, 0, pixel));
	}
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

/* Reports the current and peak capacity in bytes of the triangle buffers.
   This includes the queue slots and the device thread's buffer for immediate draws. */
void port_raster_lists_bytes(unsigned long bytes[2])
{
	bytes[0] = port_queued_bytes;
	bytes[1] = port_queued_bytes_most;
}
