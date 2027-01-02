/* port/graphics/graphics_bands.c divides queued draws among drawing threads
   by assigning rows to bands.

   Start at port_pipe_work. A thread hands ready draws to their bands,
   then looks for an open band to draw. If it does neither, it can
   prepare queued draws ahead of time.

   Blocks of PORT_RASTER_BAND_ROWS consecutive rows go to the bands in
   turn, starting at band 0 for row 0. One thread at a time hands
   draws to their bands in queue order (port_pipe_hand_some).

   One thread at a time draws each band. Bands can run ahead of each other,
   but each pixel belongs to one band and sees the draws in queue order,
   with the state saved for each draw.

   Where two draws share memory across bands, the later draw may have to
   wait for the whole earlier draw or just for certain rows (graphics_meets.c).
   A draw finishes with its last band. In queue order we add up the counts,
   end the plans and free the draws' places.

   HALO2_PORT_RASTER_PIPE=check compares hashes of each stage's texture
   levels and palette before and after drawing. It skips stages that
   overlap the draw's own target or depth buffer. The first 20 failures,
   including draws wrongly seen as apart, go to the error output.
   The queue's notes count conflicts by cause,
   including those that require no wait because the earlier draw is done. */

#define _GNU_SOURCE

#include <fenv.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_queue.h"

/* the draws in flight at once, a power of two (HALO2_PORT_RASTER_FLIGHT, 8 to
   PORT_PIPE_DRAWS, to measure with: more showed no gain). Draw N has the place
   and the plan N modulo this. What each band draws is the same whatever
   the number */
static unsigned port_pipe_flight = 64;

/* Use at least 32 bands so each thread can take small shares of a draw.
   A draw that waits for an entire earlier draw cannot start until the
   last band of that draw finishes. A screen 480 rows high has 30 blocks
   of 16 rows. With 16 bands, 14 bands get two blocks each. With 32 bands,
   each block has a band of its own. */
#define PORT_PIPE_BANDS_LEAST 32

/* A band's ring holds draw numbers in queue order. TAIL is the next draw
   to take and HEAD the next place to fill.

   An empty band has no draws. An open band has a bit in port_pipe_open
   so a thread can take it. A held band belongs to one thread. A waiting
   band's next draw depends on earlier work ("bands that wait").

   When this band waits for another band's rows, the other band must
   finish its draws before UNTIL. Its FOLLOWERS has a bit for this band. */
enum { PORT_BAND_EMPTY, PORT_BAND_OPEN, PORT_BAND_HELD, PORT_BAND_WAITS };
struct port_pipe_band
{
	unsigned long ring[PORT_PIPE_DRAWS];
	unsigned long head, tail;
	int state;
	unsigned long until;
	unsigned long long followers __attribute__((aligned(8)));
} __attribute__((aligned(64)));

/* a band's own copy of the state of the draw it draws, on cache lines of its own */
struct port_raster_state
{
	struct port_pixel_state s;
} __attribute__((aligned(64)));

unsigned port_pipe_band_count;
int port_pipe_check;
/* the open bands, a bit each */
static unsigned long long port_pipe_open __attribute__((aligned(64)));
static struct port_pipe_draw port_pipe_draws[PORT_PIPE_DRAWS];
static struct port_pipe_band port_pipe_bands[PORT_RASTER_BANDS];
static struct port_raster_state port_pipe_states[PORT_RASTER_BANDS];
static unsigned long port_pipe_dispatched;    /* the draws handed to the bands (the next draw's number) */
static int port_pipe_handing;                 /* a thread hands draws over */

/* The queue lock protects these counts from handover through retirement. */
struct port_pipe_counts
{
	unsigned long handed, empty, shared;  /* draws handed over, empty or spanning several bands */
	unsigned long whole_waits, row_waits; /* blocked draws, draws with row dependencies */
	unsigned long compared, skipped;      /* stages in the drawing check */
	unsigned long check_failures;         /* changed bytes or draws wrongly seen as apart */
	unsigned long met[3];                 /* nonzero results of port_pipe_meets by kind */
};
static struct port_pipe_counts port_pipe_totals;
#define PORT_PIPE_CHECK_LINES 20

/* Workers update these counts independently of the queue lock. */
static unsigned long port_pipe_band_draws, port_pipe_left_waiting, port_pipe_opened;

static int port_pipe_hand_waits(void);
static unsigned port_pipe_hand_some(unsigned limit);

void port_raster_thread_counts(unsigned long *shared, unsigned *threads)
{
	*shared = port_pipe_totals.shared;
	*threads = port_pipe_threads;
}

/* Restores the x87 environment of the thread that queued the draw.
   On 32-bit x86 with glibc, skip the restore if the control words match.
   Only the control word affects the result. The other words describe past
   exceptions and an empty stack. Loading the whole environment for each
   band is slow, and the control words nearly always match. */
static void port_pipe_environment(fenv_t const *environment)
{
#if defined(__GLIBC__) && defined(__i386__)
	unsigned short control;
	__asm__ volatile("fnstcw %0" : "=m"(control));
	if (control == environment->__control_word)
		return;
#endif
	fesetenv(environment);
}

/* Sets this thread's rounding, fog color, texture mode 6 coefficients
   and stipple pattern to those of the queued draw. */
static void port_pipe_hold(struct port_raster_queued const *q)
{
	port_pipe_environment(&q->environment);
	_mm_setcsr(q->sse_control);
	port_pixel_fog_hold(1, q->fog_word);
	port_pixel_push_hold((DWORD const (*)[4])q->push);
	port_raster_holes_hold(&q->holes);
}

/* ---- queued draws set up ahead ----

   Setup builds the pixel plan, finds the triangles' corners and bounding
   box, and identifies the bands and memory ranges the draw uses.

   Any idle drawing thread can help, as can the device's thread while it
   waits. port_pipe_claimed names the next draw to claim. A thread can
   claim it once the previous draw in the same place has retired.

   Threads claim draws in order but can finish setup in any order. The
   thread handing draws to bands prepares an unclaimed draw itself. If
   another thread is preparing that draw, hand-over stops until it is ready.

   Setup uses the saved draw state. It can run while earlier draws still
   write the textures and target. Setup can check or decode texture levels
   for the cache and read cached texels to find textures of one color
   (port_kept_ahead and port_plan_alike_of). A level that a queued draw
   may write is left to memory.

   HALO2_PORT_RASTER_AHEAD=0 leaves setup to the thread handing draws to
   bands. Otherwise the queue's notes count draws set up ahead. */
static unsigned long port_pipe_claimed;       /* the next draw no thread has taken to set up */
static unsigned long port_pipe_ahead_draws;   /* draws set up by idle threads */
static int port_pipe_ahead_value = -1;

static int port_pipe_ahead(void)
{
	if (port_pipe_ahead_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_RASTER_AHEAD");
		port_pipe_ahead_value = !(asked && !strcmp(asked, "0"));
	}
	return port_pipe_ahead_value;
}

static void port_pipe_list_free(struct port_pipe_draw *d)
{
	free(d->memory);
	d->memory = d->list = NULL;
	d->room = 0;
}

void port_pipe_lists_empty(void)
{
	for (unsigned i = 0; i < port_pipe_flight; i++)
		port_pipe_list_free(&port_pipe_draws[i]);
}

/* Give each slot a share of the retention limit so workers need no
   shared counter. A larger draw can still get a list of its own. */
static struct port_raster_corners *port_pipe_list_of(struct port_pipe_draw *d, unsigned count)
{
	size_t const bytes = port_raster_list_bytes(count);
	size_t const keep = PORT_QUEUED_KEPT / port_pipe_flight;
	if (bytes > d->room)
	{
		size_t const room = d->room <= keep / 2 && d->room * 2 > bytes ? d->room * 2 : bytes;
		struct port_raster_corners *grown = realloc(d->memory, room);
		if (!grown)
			return NULL;
		d->memory = grown;
		d->room = room;
	}
	return bytes ? d->memory : NULL;
}

/* Prepares queued draw NUMBER for its bands. Finds its bands and the
   memory ranges the queue checks for conflicts. Builds a pixel plan and
   a list of corners when applicable and available.
   Any thread can do this. The slot must be free and the caller must be
   the only thread that has claimed the draw. */
static void port_pipe_prepare(unsigned long number)
{
	struct port_pipe_draw *d = &port_pipe_draws[number % port_pipe_flight];
	struct port_raster_queued *q = &port_raster_queue[number % PORT_RASTER_QUEUE_DRAWS];
	unsigned long long const from = port_census_on() ? port_thread_ns() : 0;
	d->number = number;
	d->q = q;
	d->plan = NULL;
	d->list = NULL;
	d->done = 0;
	/* A band that gave up this slot can still be rechecking BLOCKED. */
	__atomic_store_n(&d->blocked, 0, __ATOMIC_RELAXED);
	d->bands = 0;
	d->weighed = 0;
	memset(d->followers, 0, sizeof(d->followers));
	d->x1 = q->x1 < q->target.width ? q->x1 : q->target.width;
	d->y1 = q->y1 < q->target.height ? q->y1 : q->target.height;
	d->empty = q->x0 >= d->x1 || q->y0 >= d->y1;
	if (q->kind != PORT_QUEUED_DRAW)
		d->bands = port_raster_rows_bands((long)q->y0, (long)d->y1 - 1, port_pipe_band_count);
	else if (!d->empty)
	{
		port_pipe_hold(q);
		d->plan = q->pixel_on ? port_pixel_plan_begin_at(&q->pixel, (unsigned)(number % port_pipe_flight)) : NULL;
		port_pixel_plan_dark(d->plan, &q->pixel, q->mask);
		port_raster_plan_own(d->plan, &q->target, &q->pixel, &q->triangles.band_list);
		d->list = port_pipe_list_of(d, q->triangles.band_list.count);
		d->bands = port_raster_bands_of(&q->target, &q->triangles.band_list, q->x0, q->y0, d->x1, d->y1,
			q->pixel_on ? &q->pixel : NULL, d->plan, port_pipe_band_count, d->list, &d->weighed);
		__atomic_add_fetch(&port_pixel_counts.perspective, d->weighed, __ATOMIC_RELAXED);
	}
	d->remaining = __builtin_popcountll(d->bands);
	port_pipe_ranges_of(d);
	d->spent = from ? port_thread_ns() - from : 0;
	/* set up: it may be handed over */
	__atomic_store_n(&d->prepared, number + 1, __ATOMIC_SEQ_CST);
}

/* Sets up the next draw that no thread has taken, if there is one in the queue
   and its place is free. Returns 1 if it did, else 0.
   The claimed number has to be read before the queued one, hence the acquire.
   ARM may turn two plain reads around. If a draw is then queued and claimed
   between them, the claimed number is past the old queued one, and this thread
   would take a draw that is not in the queue yet. */
static int port_pipe_prepare_next(void)
{
	unsigned long n = __atomic_load_n(&port_pipe_claimed, __ATOMIC_ACQUIRE);
	for (;;)
	{
		if (n == __atomic_load_n(&port_raster_queued_count, __ATOMIC_ACQUIRE) ||
			(long)(n - __atomic_load_n(&port_raster_drawn_count, __ATOMIC_ACQUIRE)) >= (long)port_pipe_flight)
			return 0;
		if (__atomic_compare_exchange_n(&port_pipe_claimed, &n, n + 1, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
			break;
	}
	port_pipe_prepare(n);
	__atomic_add_fetch(&port_pipe_ahead_draws, 1, __ATOMIC_RELAXED);
	return 1;
}

/* 1 when a draw waits to be set up that a thread could take */
static int port_pipe_prepare_waits(void)
{
	unsigned long n = __atomic_load_n(&port_pipe_claimed, __ATOMIC_SEQ_CST);
	return n != __atomic_load_n(&port_raster_queued_count, __ATOMIC_SEQ_CST) &&
		(long)(n - __atomic_load_n(&port_raster_drawn_count, __ATOMIC_SEQ_CST)) < (long)port_pipe_flight;
}

/* Prepares up to LIMIT draws while this thread is idle and returns the number prepared.
   Stops early if a draw is ready to hand to the bands and no other thread
   is handing out draws. Returns 0 when setup ahead is off. */
static unsigned port_pipe_prepare_some(unsigned limit)
{
	unsigned did = 0;
	if (!port_pipe_ahead())
		return 0;
	/* Give priority to handing out ready draws. If another thread is
	   already doing that, this thread can keep preparing draws. */
	while (did < limit && port_pipe_prepare_next())
	{
		did++;
		if (port_pipe_hand_waits())
			break;
	}
	return did;
}

/* ---- a band's part of a draw ---- */

/* Delays each band of a queued draw to expose tests that read a frame
   or result before its draws finish. HALO2_PORT_RASTER_DELAY=N sets
   the delay in microseconds, up to one second. An unset or nonpositive
   value gives no delay. Pixels should stay the same, but wait counts can vary. */
static void port_pipe_delay(void)
{
	static long delay = -1;
	long asked = __atomic_load_n(&delay, __ATOMIC_RELAXED);
	if (asked < 0)
	{
		char const *text = getenv("HALO2_PORT_RASTER_DELAY");
		asked = text ? atoi(text) : 0;
		asked = asked < 0 ? 0 : asked > 1000000 ? 1000000 : asked;
		__atomic_store_n(&delay, asked, __ATOMIC_RELAXED);
	}
	if (__builtin_expect(asked != 0, 0))
	{
		unsigned long long from = port_steady_ns();
		while (from && port_steady_ns() - from < (unsigned long long)asked * 1000u)
			_mm_pause();
	}
}

/* Clears, copies, swizzles or unswizzles the rows assigned to BAND.
   A clear sets each pixel as the device's own clear does (graphics_target.c).
   A copy takes each row as the band finds it. */
static void port_pipe_rows_done(struct port_raster_queued const *q, unsigned band)
{
	struct port_target const *t = &q->target;
	DWORD row, column, width = q->x1 - q->x0, mask = q->mask, color = q->clear_color;
	for (row = q->y0; row < q->y1; row++)
	{
		DWORD *pixels = (DWORD *)(t->bits + (size_t)row * t->pitch) + q->x0;
		if (!port_raster_owns_row(row, band, port_pipe_band_count))
			continue;
		switch (q->kind)
		{
		case PORT_QUEUED_DRAW:
			break;
		case PORT_QUEUED_CLEAR:
			for (column = 0; column < width; column++)
				pixels[column] = (pixels[column] & ~mask) | (color & mask);
			break;
		case PORT_QUEUED_COPY:
			memcpy(q->rows + (size_t)(row - q->y0) * width * 4, pixels, (size_t)width * 4);
			break;
		case PORT_QUEUED_UNSWIZZLE:
		case PORT_QUEUED_SWIZZLE:
			port_swizzled_row((DWORD *)t->bits, row, t->width, t->height, (DWORD *)(q->rows + (size_t)row * t->pitch),
				q->kind == PORT_QUEUED_SWIZZLE);
			break;
		}
	}
}

static void port_pipe_draw_band(struct port_pipe_draw *d, unsigned band)
{
	struct port_raster_queued *q = d->q;
	struct port_pixel_state *pixel = NULL;
	unsigned long long const from = port_census_on() ? port_thread_ns() : 0;
	port_pipe_delay();
	memset(&d->counts[band].c, 0, sizeof(d->counts[band].c));
	d->written[band] = 0;
	if (q->kind != PORT_QUEUED_DRAW)
	{
		port_pipe_rows_done(q, band);
		return;
	}
	port_pipe_hold(q);
	if (q->pixel_on)
	{
		pixel = &port_pipe_states[band].s;
		port_raster_state_take(pixel, &q->pixel);
		pixel->counts = &d->counts[band].c;
	}
	d->written[band] = port_raster_band(&q->target, &q->triangles.band_list, q->x0, q->y0, d->x1, d->y1, q->mask, pixel,
		d->plan, band, port_pipe_band_count, d->list);
	if (from)
		__atomic_add_fetch(&d->spent, port_thread_ns() - from, __ATOMIC_RELAXED);
}

/* ---- draws counted done ---- */

/* a draw that is done: its bands' pixels and counts added up, its plan ended */
static void port_pipe_count_done(struct port_pipe_draw *d)
{
	struct port_raster_queued *q = d->q;
	struct port_pixel_counts all;
	unsigned long written = 0,
		*into = q->pixel_on ? (unsigned long *)q->pixel.counts : NULL,
		*sums = (unsigned long *)&all;
	unsigned long long bands = d->bands;
	unsigned i;
	memset(&all, 0, sizeof(all));
	port_pipe_totals.shared += (bands & (bands - 1)) && q->kind == PORT_QUEUED_DRAW;
	for (; bands; bands &= bands - 1)
	{
		unsigned const band = (unsigned)__builtin_ctzll(bands);
		unsigned long const *from = (unsigned long const *)&d->counts[band].c;
		written += d->written[band];
		for (i = 0; i < sizeof(all) / sizeof(*sums); i++)
			sums[i] += from[i];
	}
	/* (only the counts that the bands made: the device's own has others,
	   which other threads add to) */
	for (i = 0; into && i < sizeof(all) / sizeof(*sums); i++)
		if (sums[i])
			into[i] += sums[i];
	if (q->answered)
		q->pixels = written;
	else
		port_raster_queue_written += written;
	if (q->visibility)
		port_raster_visibility_done(written);
	if (port_census_on() && q->kind == PORT_QUEUED_DRAW)
		port_census_draw(d, written, &all);
	port_pixel_plan_end(d->plan);
	d->plan = NULL;
	if (d->room > PORT_QUEUED_KEPT / port_pipe_flight)
		port_pipe_list_free(d);
}

/* Count completed draws and free their slots in queue order. Start with
   the first draw not yet counted and stop at the first unfinished draw.
   The caller holds the queue lock. */
static void port_pipe_retire_locked(void)
{
	int any = 0;
	while (port_raster_drawn_count != __atomic_load_n(&port_pipe_dispatched, __ATOMIC_ACQUIRE))
	{
		struct port_pipe_draw *d = &port_pipe_draws[port_raster_drawn_count % port_pipe_flight];
		if (!d->done)
			break;
		port_pipe_count_done(d);
		/* (read without the lock by a thread that looks for a draw to
		   set up or to hand over: the place is free once this is
		   stored) */
		__atomic_store_n(&port_raster_drawn_count, port_raster_drawn_count + 1, __ATOMIC_SEQ_CST);
		any = 1;
	}
	if (any)
	{
		port_pipe_device_told();
		port_raster_drawn_told();
	}
}

/* ---- bands that wait ----

   A thread takes an open band by clearing its bit in port_pipe_open.
   If the next draw has to wait, the thread leaves the band for whoever
   finishes the work it needs. There are two kinds of wait.

   - Whole draws. BLOCKED counts the earlier draws this draw still needs.
     Each earlier draw has a bit for this draw in its FOLLOWERS. Its last
     band decrements BLOCKED. At zero, port_pipe_done reopens the bands
     waiting at this draw.

   - Rows. A band registers in the FOLLOWERS of the first band that still
     owes it rows (port_pipe_behind). As that band advances, port_pipe_told
     reopens the waiting band when it reaches UNTIL. The waiting band then
     checks whether it needs rows from any other band.

   Later draws still go to their bands. All waits point to earlier draws,
   so the earliest unfinished draw can always proceed.

   To avoid missing a wake-up, the waiting thread records the wait before
   checking again whether the work is done. The other thread records
   completion before looking for waiters. Sequential consistency ensures
   that at least one sees the other's update. Only one can claim the
   change of state.

   A thread that opens bands calls for help as needed, allowing for threads
   already looking for work (graphics_threads.c). */

/* whether a band is past the draws before UNTIL. Its ring holds its draws
   in order from its tail, and the draw that asks was put in the rings after
   them all, so a ring that is empty or whose next draw is not before UNTIL
   has done them */
static int port_pipe_past(struct port_pipe_band const *b, unsigned long until)
{
	for (;;)
	{
		unsigned long tail = __atomic_load_n(&b->tail, __ATOMIC_SEQ_CST), next;
		if (tail == __atomic_load_n(&b->head, __ATOMIC_ACQUIRE))
			return 1;
		next = __atomic_load_n(&b->ring[tail % PORT_PIPE_DRAWS], __ATOMIC_ACQUIRE);
		if (__atomic_load_n(&b->tail, __ATOMIC_SEQ_CST) == tail)
			return (long)(next - until) >= 0;
	}
}

/* Returns the number of the first other band that still owes rows to
   BAND for draw D. That band must finish its draws numbered below D's
   UNTIL. Returns -1 if all the required bands have finished those draws. */
static int port_pipe_behind(struct port_pipe_draw const *d, unsigned band)
{
	unsigned long long needs = d->waits ? d->needs[band] & ~(1ull << band) : 0;
	for (; needs; needs &= needs - 1)
		if (!port_pipe_past(&port_pipe_bands[__builtin_ctzll(needs)], d->until))
			return __builtin_ctzll(needs);
	return -1;
}

/* Makes BAND available for any thread to take. The caller has already
   set the band's state to OPEN. */
static void port_pipe_offer(unsigned band)
{
	__atomic_fetch_or(&port_pipe_open, 1ull << band, __ATOMIC_SEQ_CST);
}

/* Release a held band with work ready for another thread. */
static inline __attribute__((always_inline)) void port_pipe_release_band(unsigned band)
{
	__atomic_store_n(&port_pipe_bands[band].state, PORT_BAND_OPEN, __ATOMIC_SEQ_CST);
	port_pipe_offer(band);
}

/* Tries to reopen a waiting band. Returns 1 if this thread changes the
   band from waiting to open, or 0 if the band is no longer waiting. */
static unsigned port_pipe_reopen(unsigned band)
{
	int waits = PORT_BAND_WAITS;
	if (!__atomic_compare_exchange_n(&port_pipe_bands[band].state, &waits, PORT_BAND_OPEN, 0, __ATOMIC_SEQ_CST,
			__ATOMIC_SEQ_CST))
		return 0;
	port_pipe_offer(band);
	__atomic_add_fetch(&port_pipe_opened, 1, __ATOMIC_RELAXED);
	return 1;
}

/* Returns the band's next draw if ready. The caller must hold the band, and still holds it then.
   Otherwise releases the band as empty or waiting.
   Another draw may then reuse the same place, so the final check only decides
   whether to try to reclaim the band and start over. Returns NULL if the band stays released. */
static struct port_pipe_draw *port_pipe_next(unsigned band)
{
	struct port_pipe_band *b = &port_pipe_bands[band];
	for (;;)
	{
		unsigned long tail = b->tail;
		int left, again;
		if (tail == __atomic_load_n(&b->head, __ATOMIC_ACQUIRE))
		{
			left = PORT_BAND_EMPTY;
			__atomic_store_n(&b->state, left, __ATOMIC_SEQ_CST);
			again = tail != __atomic_load_n(&b->head, __ATOMIC_SEQ_CST);
		}
		else
		{
			unsigned long number = b->ring[tail % PORT_PIPE_DRAWS];
			struct port_pipe_draw *d = &port_pipe_draws[number % port_pipe_flight];
			int behind = -1;
			left = PORT_BAND_WAITS;
			if (__atomic_load_n(&d->blocked, __ATOMIC_SEQ_CST))
			{
				__atomic_store_n(&b->state, left, __ATOMIC_SEQ_CST);
				again = !__atomic_load_n(&d->blocked, __ATOMIC_SEQ_CST);
			}
			else if ((behind = port_pipe_behind(d, band)) >= 0)
			{
				struct port_pipe_band *o = &port_pipe_bands[behind];
				unsigned long until = d->until;
				__atomic_store_n(&b->until, until, __ATOMIC_SEQ_CST);
				__atomic_store_n(&b->state, left, __ATOMIC_SEQ_CST);
				__atomic_fetch_or(&o->followers, 1ull << band, __ATOMIC_SEQ_CST);
				again = port_pipe_past(o, until);
			}
			else
				return d;
			__atomic_add_fetch(&port_pipe_left_waiting, 1, __ATOMIC_RELAXED);
		}
		if (!again || !__atomic_compare_exchange_n(&b->state, &left, PORT_BAND_HELD, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
			return NULL;
	}
}

/* Reopens the bands whose required rows this band has now finished.
   Put the bands that still need rows back in FOLLOWERS. Only this thread
   can advance this band while it holds it. The thread that finishes the
   next draw checks FOLLOWERS again. */
static void port_pipe_told(struct port_pipe_band *b)
{
	unsigned long long told = __atomic_exchange_n(&b->followers, 0, __ATOMIC_SEQ_CST), still = 0;
	unsigned opened = 0;
	for (; told; told &= told - 1)
	{
		unsigned band = (unsigned)__builtin_ctzll(told);
		if (port_pipe_past(b, __atomic_load_n(&port_pipe_bands[band].until, __ATOMIC_SEQ_CST)))
			opened += port_pipe_reopen(band);
		else
			still |= 1ull << band;
	}
	if (still)
		__atomic_fetch_or(&b->followers, still, __ATOMIC_SEQ_CST);
	if (opened)
		port_pipe_call(opened);
}

/* Saves a hash of the data each stage reads for the drawing check.
   Earlier draws that write those bytes have finished. */
static void port_pipe_hashes(struct port_pipe_draw *d)
{
	unsigned t;
	for (t = 0; t < PORT_TEXTURE_STAGES; t++)
		d->hashes[t] = d->bands ? port_pipe_stage_hash(d->q, t) : 0;
}

/* Count each failure up to the largest total and report only the first few. */
static int port_pipe_report_failure(void)
{
	return port_pipe_totals.check_failures != ~0ul && ++port_pipe_totals.check_failures <= PORT_PIPE_CHECK_LINES;
}

/* Compares each stage's data with its saved hash and reports changes.
   Skips inactive stages and stages that overlap the draw's own target
   or depth buffer. The draw has finished and later draws cannot yet
   write these bytes. */
static void port_pipe_hashes_same(struct port_pipe_draw *d)
{
	unsigned i;
	for (i = 0; i < PORT_TEXTURE_STAGES; i++)
	{
		if (d->hashes[i] == 0)
			continue;
		if (d->hashes[i] == PORT_STAGE_HASH_SKIPPED)
		{
			port_pipe_totals.skipped++;
			continue;
		}
		port_pipe_totals.compared++;
		if (port_pipe_stage_hash(d->q, i) != d->hashes[i] && port_pipe_report_failure())
			fprintf(stderr, "raster pipe check: draw %lu, stage %u: the bytes it reads changed while it "
				"was drawn\n", d->number, i);
	}
}

/* Marks a draw complete when its last band finishes. Decrement BLOCKED
   for each later draw that waits for it. Retire completed draws in queue
   order. Then reopen bands waiting at draws whose BLOCKED count reaches
   zero. They may still have to wait for rows. */
static void port_pipe_done(struct port_pipe_draw *d)
{
	unsigned long numbers[PORT_PIPE_DRAWS];
	unsigned long long bands[PORT_PIPE_DRAWS];
	unsigned count = 0, i, opened = 0;
	pthread_mutex_lock(&port_raster_queue_lock);
	if (port_pipe_check)
		port_pipe_hashes_same(d);
	d->done = 1;
	for (i = 0; i < PORT_PIPE_DRAWS / 64; i++)
	{
		unsigned long long places = d->followers[i];
		d->followers[i] = 0;
		for (; places; places &= places - 1)
		{
			struct port_pipe_draw *later = &port_pipe_draws[64 * i + (unsigned)__builtin_ctzll(places)];
			if (later->blocked == 1)
			{
				if (port_pipe_check)
					port_pipe_hashes(later);
				/* (once this is stored another thread may draw it, and
				   its place may be another's soon) */
				numbers[count] = later->number;
				bands[count++] = later->bands;
			}
			__atomic_store_n(&later->blocked, later->blocked - 1, __ATOMIC_SEQ_CST);
		}
	}
	port_pipe_retire_locked();
	pthread_mutex_unlock(&port_raster_queue_lock);
	/* the bands that stand at them (one that comes to them later finds
	   no whole draw to wait for) */
	for (i = 0; i < count; i++)
		for (; bands[i]; bands[i] &= bands[i] - 1)
		{
			unsigned band = (unsigned)__builtin_ctzll(bands[i]);
			struct port_pipe_band *b = &port_pipe_bands[band];
			if (__atomic_load_n(&b->state, __ATOMIC_SEQ_CST) == PORT_BAND_WAITS &&
				__atomic_load_n(&b->ring[__atomic_load_n(&b->tail, __ATOMIC_SEQ_CST) % PORT_PIPE_DRAWS],
					__ATOMIC_ACQUIRE) == numbers[i])
				opened += port_pipe_reopen(band);
		}
	if (opened)
		port_pipe_call(opened);
}

/* Draws this band's ready work in order and returns the number drawn.
   Stops at LIMIT (0 means unlimited) or when all draws before *FIRST are done (NULL means no cutoff).
   Between draws it hands more work to the bands for idle threads. */
static unsigned port_pipe_draw_held(unsigned band, unsigned limit, unsigned long const *first)
{
	struct port_pipe_band *b = &port_pipe_bands[band];
	struct port_pipe_draw *d;
	unsigned taken = 0;
	while ((d = port_pipe_next(band)) != NULL)
	{
		if ((limit && taken == limit) || port_pipe_reached(first))
		{
			port_pipe_release_band(band);
			port_pipe_call(1);
			break;
		}
		port_pipe_draw_band(d, band);
		__atomic_store_n(&b->tail, b->tail + 1, __ATOMIC_SEQ_CST);
		if (__atomic_load_n(&b->followers, __ATOMIC_SEQ_CST))
			port_pipe_told(b);
		taken++;
		if (__atomic_sub_fetch(&d->remaining, 1, __ATOMIC_ACQ_REL) == 0)
			port_pipe_done(d);
		if (port_pipe_hand_waits())
			port_pipe_hand_some(4);
	}
	__atomic_add_fetch(&port_pipe_band_draws, taken, __ATOMIC_RELAXED);
	return taken;
}

/* ---- a draw handed to its bands ---- */

/* Finds the earlier draws this draw may need to wait for. Lists those that require a full wait
   if unfinished in MET and returns their count. For row waits it combines the required bands in NEEDS
   and sets UNTIL to one past the last such draw. */
static unsigned port_pipe_find_met(struct port_pipe_draw *d, unsigned long number, unsigned long met[PORT_PIPE_DRAWS])
{
	unsigned long m, first;
	unsigned long long needs[PORT_RASTER_BANDS];
	unsigned mets = 0, band;
	d->waits = 0;
	/* Retirement frees a slot for immediate reuse by setup on another thread.
	   Keep every earlier draw in place until we finish reading its ranges. */
	pthread_mutex_lock(&port_raster_queue_lock);
	port_pipe_totals.empty += d->empty != 0;
	port_pipe_totals.handed++;
	first = port_raster_drawn_count;
	port_pipe_same_writes(d, first != number ? &port_pipe_draws[(number - 1) % port_pipe_flight] : NULL);
	for (m = first; m != number; m++)
	{
		struct port_pipe_draw const *other = &port_pipe_draws[m % port_pipe_flight];
		int meets, apart, passes = 0;
		apart = port_pipe_apart(d, other);
		if (apart && !port_pipe_check)
			continue;
		meets = port_pipe_meets(d, other, port_pipe_passes() ? needs : NULL, &passes);
		/* the check: the long way says the same */
		if (apart && (meets || passes) && port_pipe_report_failure())
			fprintf(stderr, "raster pipe check: draw %lu meets draw %lu, seen as apart\n", number, m);
		if (meets)
		{
			met[mets++] = m;
			port_pipe_totals.met[meets - 1]++;
		}
		else if (passes)
		{
			if (!d->waits)
			{
				memset(d->needs, 0, sizeof(d->needs));
				port_pipe_totals.row_waits++;
			}
			for (band = 0; band < port_pipe_band_count; band++)
				d->needs[band] |= needs[band];
			d->waits = 1;
			d->until = m + 1;
		}
	}
	pthread_mutex_unlock(&port_raster_queue_lock);
	return mets;
}

/* Register draw NUMBER as a follower of each unfinished draw in MET.
   BLOCKED counts how many of those draws must finish before NUMBER
   can run. Each one decrements BLOCKED in port_pipe_done. */
static void port_pipe_wait_for(struct port_pipe_draw *d, unsigned long number, unsigned long const *met, unsigned mets)
{
	unsigned const place = (unsigned)(number % port_pipe_flight);
	unsigned i;
	/* (with the lock none is counted done meanwhile, so its place is its own) */
	pthread_mutex_lock(&port_raster_queue_lock);
	for (i = 0; i < mets; i++)
	{
		struct port_pipe_draw *earlier = &port_pipe_draws[met[i] % port_pipe_flight];
		if ((long)(port_raster_drawn_count - met[i]) > 0 || earlier->done)
			continue;
		earlier->followers[place / 64] |= 1ull << (place % 64);
		__atomic_store_n(&d->blocked, d->blocked + 1, __ATOMIC_SEQ_CST);
	}
	if (d->blocked)
		port_pipe_totals.whole_waits++;
	else if (port_pipe_check)
		port_pipe_hashes(d);
	pthread_mutex_unlock(&port_raster_queue_lock);
}

/* Hands prepared draw NUMBER to its bands and returns the number of
   bands it opens. A draw with no bands finishes here and returns zero.
   The caller holds port_pipe_handing so one thread hands out draws in
   queue order. Even a draw that must wait goes to its bands now.
   Each band checks the wait in port_pipe_next. */
static int port_pipe_hand_over(unsigned long number)
{
	struct port_pipe_draw *d = &port_pipe_draws[number % port_pipe_flight];
	unsigned long long left = d->bands;
	unsigned long met[PORT_PIPE_DRAWS];
	unsigned mets;
	int opened = 0;
	port_pipe_follow_look(number);
	mets = port_pipe_find_met(d, number, met);
	if (mets && left)
		port_pipe_wait_for(d, number, met, mets);
	else if (port_pipe_check)
		port_pipe_hashes(d);
	if (!left)
	{
		pthread_mutex_lock(&port_raster_queue_lock);
		d->done = 1;
		__atomic_store_n(&port_pipe_dispatched, number + 1, __ATOMIC_SEQ_CST);
		port_pipe_retire_locked();
		pthread_mutex_unlock(&port_raster_queue_lock);
		return 0;
	}
	/* counted handed over first, so the band that finishes it last finds
	   it there to count done */
	__atomic_store_n(&port_pipe_dispatched, number + 1, __ATOMIC_SEQ_CST);
	for (; left; left &= left - 1)
	{
		unsigned band = (unsigned)__builtin_ctzll(left);
		struct port_pipe_band *b = &port_pipe_bands[band];
		unsigned long head = __atomic_load_n(&b->head, __ATOMIC_RELAXED);
		int empty = PORT_BAND_EMPTY;
		__atomic_store_n(&b->ring[head % PORT_PIPE_DRAWS], number, __ATOMIC_RELAXED);
		__atomic_store_n(&b->head, head + 1, __ATOMIC_SEQ_CST);
		/* a band that had none: opened, or left waiting for what the draw
		   waits for */
		if (__atomic_compare_exchange_n(&b->state, &empty, PORT_BAND_HELD, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST) &&
			port_pipe_next(band))
		{
			port_pipe_release_band(band);
			opened++;
		}
	}
	return opened;
}

/* Returns 1 when the next draw can be handed over: its place is free, and
   it is set up or no thread has taken it to set it up. */
static int port_pipe_next_ready(void)
{
	unsigned long n = __atomic_load_n(&port_pipe_dispatched, __ATOMIC_SEQ_CST);
	unsigned long drawn = __atomic_load_n(&port_raster_drawn_count, __ATOMIC_SEQ_CST);
	if (n == __atomic_load_n(&port_raster_queued_count, __ATOMIC_SEQ_CST) || (long)(n - drawn) >= (long)port_pipe_flight)
		return 0;
	return __atomic_load_n(&port_pipe_draws[n % port_pipe_flight].prepared, __ATOMIC_SEQ_CST) == n + 1 ||
		__atomic_load_n(&port_pipe_claimed, __ATOMIC_SEQ_CST) == n;
}

/* Returns 1 when the next draw can be handed over and no thread is handing
   draws over. A thread that finds another handing over may go: that one
   looks once more after it has stopped (port_pipe_hand_some). */
static int port_pipe_hand_waits(void)
{
	return !__atomic_load_n(&port_pipe_handing, __ATOMIC_SEQ_CST) && port_pipe_next_ready();
}

/* Hands ready draws to their bands one thread at a time and returns the number handed over.
   A thread holding a band takes at most LIMIT draws. With LIMIT zero it can take any number
   and draw an open band itself, so the first hand-over requests one fewer worker if it opens any bands. */
static unsigned port_pipe_hand_some(unsigned limit)
{
	unsigned did = 0;
	while (port_pipe_hand_waits() && (!limit || did < limit))
	{
		int none = 0;
		if (!__atomic_compare_exchange_n(&port_pipe_handing, &none, 1, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
			break;
		while ((!limit || did < limit) && port_pipe_next_ready())
		{
			unsigned long number = port_pipe_dispatched, claimed = number;
			int opened;
			if (__atomic_load_n(&port_pipe_draws[number % port_pipe_flight].prepared, __ATOMIC_ACQUIRE) != number + 1)
			{
				if (!__atomic_compare_exchange_n(&port_pipe_claimed, &claimed, number + 1, 0, __ATOMIC_SEQ_CST,
						__ATOMIC_SEQ_CST))
					continue;
				port_pipe_prepare(number);
			}
			port_raster_queue_checks(&port_raster_queue[number % PORT_RASTER_QUEUE_DRAWS], number);
			opened = port_pipe_hand_over(number);
			did++;
			opened -= !limit && did == 1;
			if (opened > 0)
				port_pipe_call((unsigned)opened);
		}
		__atomic_store_n(&port_pipe_handing, 0, __ATOMIC_SEQ_CST);
	}
	return did;
}

/* ---- a thread's work ---- */

int port_pipe_work_waits(void)
{
	return __atomic_load_n(&port_pipe_open, __ATOMIC_SEQ_CST) != 0 || port_pipe_hand_waits() ||
		(port_pipe_ahead() && port_pipe_prepare_waits());
}

/* an open band for this thread, from band FROM on first; -1 when there is none */
static int port_pipe_take_band(unsigned from)
{
	for (;;)
	{
		unsigned long long open = __atomic_load_n(&port_pipe_open, __ATOMIC_SEQ_CST), bit;
		unsigned first = from % port_pipe_band_count, band;
		if (!open)
			return -1;
		bit = open >> first << first;
		band = (unsigned)__builtin_ctzll(bit ? bit : open);
		bit = 1ull << band;
		if (!(__atomic_fetch_and(&port_pipe_open, ~bit, __ATOMIC_SEQ_CST) & bit))
			continue;
		__atomic_store_n(&port_pipe_bands[band].state, PORT_BAND_HELD, __ATOMIC_SEQ_CST);
		return (int)band;
	}
}

/* Hands ready draws to their bands, then looks for an open band starting
   at FROM. Draws up to LIMIT draws there (zero means unlimited), stopping
   when all draws before *FIRST finish. NULL means no cutoff.
   Returns the number handed out before looking for a band plus the number
   drawn. Draws handed out between draws do not count.
   If it hands out nothing and finds no open band, it tries to prepare
   draws and returns the number prepared. Zero means this thread did no work.
   May leave the draw's state on this thread (port_pipe_wait). */
unsigned port_pipe_work(unsigned from, unsigned limit, unsigned long const *first)
{
	unsigned did = port_pipe_hand_some(0);
	int band = port_pipe_take_band(from);
	if (band >= 0)
	{
		port_pipe_call_on();
		return did + port_pipe_draw_held((unsigned)band, limit, first);
	}
	return did ? did : port_pipe_prepare_some(4);
}

void port_pipe_bands_start(unsigned threads)
{
	char const *asked = getenv("HALO2_PORT_RASTER_FLIGHT"), *pipe = getenv("HALO2_PORT_RASTER_PIPE");
	unsigned const bands = 4 * threads;
	port_pipe_band_count = bands < PORT_PIPE_BANDS_LEAST ? PORT_PIPE_BANDS_LEAST : bands > PORT_RASTER_BANDS ?
		PORT_RASTER_BANDS : bands;
	if (asked && *asked)
	{
		long flight = strtol(asked, NULL, 10);
		port_pipe_flight = flight < 8 ? 8 : flight > PORT_PIPE_DRAWS ? PORT_PIPE_DRAWS : (unsigned)flight;
		/* a power of two, so a place's number stays its own past 2^32 */
		while (port_pipe_flight & (port_pipe_flight - 1))
			port_pipe_flight &= port_pipe_flight - 1;
	}
	/* the settings that the threads read, read once here */
	port_pipe_check = pipe && !strcmp(pipe, "check");
	port_pipe_ahead();
	port_pipe_passes();
}

void port_pipe_number_from(unsigned long number)
{
	port_pipe_dispatched = port_pipe_claimed = number;
}

void port_pipe_note(void)
{
	struct port_pipe_counts counts;
	/* Workers may still be drawing. Take one snapshot and release the lock before printing. */
	pthread_mutex_lock(&port_raster_queue_lock);
	counts = port_pipe_totals;
	pthread_mutex_unlock(&port_raster_queue_lock);
	fprintf(stderr,
		"raster notes, bands: bands %u, draws in flight at most %u, draws handed over %lu, of them with nothing to "
		"draw %lu, set up before their turn %lu, that waited for an earlier draw %lu, whose bands wait for rows alone %lu, "
		"bands' draws %lu, times a band was left waiting %lu, opened again %lu\n", port_pipe_band_count, port_pipe_flight,
		counts.handed, counts.empty, __atomic_load_n(&port_pipe_ahead_draws, __ATOMIC_RELAXED), counts.whole_waits, counts.row_waits,
		__atomic_load_n(&port_pipe_band_draws, __ATOMIC_RELAXED), __atomic_load_n(&port_pipe_left_waiting, __ATOMIC_RELAXED),
		__atomic_load_n(&port_pipe_opened, __ATOMIC_RELAXED));
	if (port_pipe_check)
		fprintf(stderr,
			"raster notes, bands' check: stages compared %lu, changed while drawn or wrongly seen as apart %lu, "
			"passed over as they overlap the draw's target or depth buffer %lu, waits for a write laid out another way "
			"%lu, for a read of what the draw writes %lu, for a write of what the draw reads %lu\n",
			counts.compared, counts.check_failures, counts.skipped, counts.met[0], counts.met[1], counts.met[2]);
}
