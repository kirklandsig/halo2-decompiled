/* port/graphics/graphics_bands.c: the queued draws drawn band by band.

   Each draw is handed to the bands it has rows in, in the draws' order, by
   whichever thread is free, one thread at a time (port_pipe_hand_some). A
   row's band is the same for every draw: its block of PORT_RASTER_BAND_ROWS
   rows, round the bands. Each band keeps its draws in the order they came and
   draws them in that order, one thread a band at a time, so a band can be a
   few draws ahead of another. A pixel is drawn by its row's band alone. It
   sees the draws in their order, each drawn on copies of the values it was
   queued with, so every pixel is what one thread would have made of it.

   What a band cannot count on is that every earlier draw is done everywhere.
   So a draw that meets an earlier one in memory (graphics_meets.c) waits for
   it. A draw is done when its last band is. Draws are counted done in their
   order: their pixels and counts added up, their plans ended, their places
   free for later ones.

   HALO2_PORT_RASTER_PIPE=check: the bytes that a draw's stages read (every
   level, the palette) are hashed when the draw waits for nothing more and
   again when it is done. A difference is memory another draw changed
   meanwhile, which the waits are to keep from happening; it is told on the
   error output, with the waits counted by what the draw met. */

#define _GNU_SOURCE

#include <fenv.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_queue.h"

/* the draws in flight at once, a power of two (HALO2_PORT_RASTER_FLIGHT, 8 to
   PORT_PIPE_DRAWS, to measure with: more showed no gain). Draw N has the place
   and the plan N modulo this. What each band draws, and what each draw waits
   for, is the same whatever the number */
static unsigned port_pipe_flight = 64;

/* the bands of a few drawing threads. When a draw's bands wait for the whole
   of an earlier one, the frame goes on when that one's last band is done, so
   the bands must be small beside a thread's share: with 16 for four threads
   half of a screen 480 rows high was two threads' last bands. With 32, each
   block of 16 rows of such a screen is a band of its own */
#define PORT_PIPE_BANDS_LEAST 32

/* a band: the numbers of the draws with rows in it, in order, from tail
   (the next to draw) to head (put there at the hand-over), and what becomes
   of it (STATE): no draw left; open, its bit set in port_pipe_open, so that
   a free thread may take it; held by a thread; or left waiting, its next
   draw not to be drawn yet, until whoever ends what it waits for opens it
   ("bands that wait"). For one that waits for another band's rows:
   the draws before UNTIL are the ones it waits for; FOLLOWERS, in that other
   band, has a bit for it */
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

/* for the notes: draws handed over, those with nothing to draw, those that
   waited for an earlier one, those whose bands wait for rows alone; the
   bands' draws; the draws of more than one band; and how often a band was
   left waiting, and opened again by the end of what it waited for */
static unsigned long port_pipe_handed, port_pipe_empty, port_pipe_waited_meet, port_pipe_followed, port_pipe_band_draws,
	port_pipe_shared, port_pipe_left_waiting, port_pipe_opened;
/* the check's: stages compared, changed while drawn, passed over; and the
   waits for an earlier draw by what was met (port_pipe_meets' answers) */
static unsigned long port_pipe_checked, port_pipe_changed, port_pipe_passed, port_pipe_met[3];

static int port_pipe_hand_waits(void);
static unsigned port_pipe_hand_some(unsigned limit);

void port_raster_thread_counts(unsigned long *shared, unsigned *threads)
{
	*shared = port_pipe_shared;
	*threads = port_pipe_threads;
}

/* the x87 unit as the thread that made a draw had it. The host library
   saves and loads the whole environment, slow steps for each band of each
   draw; what a result can depend on is its control word (the other words
   are the flags of past exceptions and an empty stack), and the thread
   nearly always has the draw's already */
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

/* the calling thread's rounding, fog colour and stipple pattern: those of the draw */
static void port_pipe_hold(struct port_raster_queued const *q)
{
	port_pipe_environment(&q->environment);
	_mm_setcsr(q->sse_control);
	port_pixel_fog_hold(1, q->fog_word);
	port_pixel_push_hold((DWORD const (*)[4])q->push);
	port_raster_holes_hold(&q->holes);
}

/* ---- queued draws set up ahead ----

   A draw is set up before the bands get it: its plan (graphics_plan.c:
   its stages' levels, its combiners' numbers and their machine code), its
   triangles' corners list and box, the bands it has rows in. Any thread with
   nothing to draw sets queued draws up, the device's thread at a wait among
   them. The draws are taken one after the other from one count
   (port_pipe_claimed: the next draw no thread has taken), each by one
   thread, once its place is free (the draw a flight before it done).
   The thread that hands the draws over sets one up itself when no thread has
   taken it, and stops at one that is being set up: the thread that does that
   hands it over when it is ready.

   A draw's set-up reads only what the queue kept of the draw (its
   triangles, rectangle, pixel state, environment and fog colour) and
   writes only the draw's own place, plan and list, so it is the same
   whichever thread does it and whenever. It reads no texture's bytes and
   no target's, which earlier draws may still write.

   HALO2_PORT_RASTER_AHEAD: unset or 1, this; 0, each draw is set up as it
   is handed over. The draws set up ahead are counted for the queue's
   notes. */
static unsigned long port_pipe_claimed;       /* the next draw no thread has taken to set up */
static unsigned long port_pipe_ahead_draws;   /* draws set up before their turn to be handed over */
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

/* the memory of a draw's list of its triangles' corners, grown as it needs;
   none where the walk goes without, or memory is short */
static struct port_raster_corners *port_pipe_list_of(struct port_pipe_draw *d, unsigned count)
{
	size_t const bytes = port_raster_list_bytes(count);
	if (bytes > d->room)
	{
		size_t const room = d->room * 2 > bytes ? d->room * 2 : bytes;
		struct port_raster_corners *grown = realloc(d->memory, room);
		if (!grown)
			return NULL;
		d->memory = grown;
		d->room = room;
	}
	return bytes ? d->memory : NULL;
}

/* the queued draw NUMBER set up in its place (on any thread; the place is
   free, and no other thread has the draw): its plan, its list of corners, its
   bands and the memory it reads and writes */
static void port_pipe_prepare(unsigned long number)
{
	struct port_pipe_draw *d = &port_pipe_draws[number % port_pipe_flight];
	struct port_raster_queued *q = &port_raster_queue[number % PORT_RASTER_QUEUE_DRAWS];
	unsigned long long const from = port_census_on() ? port_thread_ns() : 0;
	/* the place is this draw's from here (the test of the draws a draw
	   meets reads the number before and after the place's memory) */
	__atomic_store_n(&d->number, number, __ATOMIC_SEQ_CST);
	d->q = q;
	d->plan = NULL;
	d->list = NULL;
	d->done = 0;
	d->blocked = 0;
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
		port_raster_plan_own(d->plan, &q->target, &q->pixel, q->triangles, q->count);
		d->list = port_pipe_list_of(d, q->count);
		d->bands = port_raster_bands_of(&q->target, q->triangles, q->count, q->x0, q->y0, d->x1, d->y1,
			q->pixel_on ? &q->pixel : NULL, d->plan, port_pipe_band_count, d->list, &d->weighed);
		__atomic_add_fetch(&port_pixel_counts.perspective, d->weighed, __ATOMIC_RELAXED);
	}
	d->remaining = __builtin_popcountll(d->bands);
	port_pipe_ranges_of(d);
	d->spent = from ? port_thread_ns() - from : 0;
	/* set up: it may be handed over */
	__atomic_store_n(&d->prepared, number + 1, __ATOMIC_SEQ_CST);
}

/* the next draw no thread has taken, set up by this thread, when there is
   one in the queue whose place is free; 1 when one was */
static int port_pipe_prepare_next(void)
{
	unsigned long n = __atomic_load_n(&port_pipe_claimed, __ATOMIC_RELAXED);
	for (;;)
	{
		if (n == __atomic_load_n(&port_raster_queued_count, __ATOMIC_ACQUIRE) ||
			(long)(n - __atomic_load_n(&port_raster_drawn_count, __ATOMIC_ACQUIRE)) >= (long)port_pipe_flight)
			return 0;
		if (__atomic_compare_exchange_n(&port_pipe_claimed, &n, n + 1, 0, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED))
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

/* a thread with nothing to draw sets up to LIMIT draws up (then it looks at
   the bands again); the draws it set up. Off with
   HALO2_PORT_RASTER_AHEAD=0 */
static unsigned port_pipe_prepare_some(unsigned limit)
{
	unsigned did = 0;
	if (!port_pipe_ahead())
		return 0;
	/* (a draw set up is handed over before the next is) */
	while (did < limit && port_pipe_prepare_next())
	{
		did++;
		if (port_pipe_hand_waits())
			break;
	}
	return did;
}

/* ---- a band's part of a draw ---- */

/* for tests: HALO2_PORT_RASTER_DELAY=N keeps every band of a queued draw
   back N microseconds before it is drawn, so that whoever reads a frame or
   a result without waiting for its draws reads it before they are done,
   and a test sees it. Unset or 0, no delay. The bytes and the counts are
   the same with any N */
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

/* the rows of a queued clear or copy that are band BAND's: each pixel as the
   device's own clear sets it (graphics_target.c), each row copied as its band
   finds it */
static void port_pipe_rows_done(struct port_raster_queued const *q, unsigned band)
{
	struct port_target const *t = &q->target;
	DWORD row, column, width = q->x1 - q->x0, mask = q->mask, color = q->clear_color;
	for (row = q->y0; row < q->y1; row++)
	{
		DWORD *pixels = (DWORD *)(t->bits + (size_t)row * t->pitch) + q->x0;
		DWORD *copy;
		if (((unsigned long)row / PORT_RASTER_BAND_ROWS) % port_pipe_band_count != band)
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
			copy = (DWORD *)(q->rows + (size_t)row * t->pitch);
			for (column = 0; column < width; column++)
				copy[column] = ((DWORD *)t->bits)[port_swizzle(column, row, t->width, t->height)];
			break;
		case PORT_QUEUED_SWIZZLE:
			copy = (DWORD *)(q->rows + (size_t)row * t->pitch);
			for (column = 0; column < width; column++)
				((DWORD *)t->bits)[port_swizzle(column, row, t->width, t->height)] = copy[column];
			break;
		}
	}
}

/* band BAND's part of a draw, on this thread */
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
	d->written[band] = port_raster_band(&q->target, q->triangles, q->count, q->x0, q->y0, d->x1, d->y1, q->mask, pixel,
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
	unsigned long written = 0, *into = q->pixel_on ? (unsigned long *)q->pixel.counts : NULL, *sums = (unsigned long *)&all;
	unsigned long long bands = d->bands;
	unsigned i;
	memset(&all, 0, sizeof(all));
	port_pipe_shared += (bands & (bands - 1)) && q->kind == PORT_QUEUED_DRAW;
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
}

/* the draws that are done, in their order, from the first not counted yet
   (the queue's lock held) */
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

   A band whose next draw may be drawn, and that no thread holds, is *open*:
   its bit is set in port_pipe_open. A thread with nothing to do takes a bit
   out of it and holds the band until its draws are drawn or the next of them
   has to wait. Nobody looks at a band that waits. It comes back when what
   it waits for ends:

   - a draw that meets an earlier one (port_pipe_hand_over) waits for the
     whole of it. The later draw is counted in its BLOCKED and marked in the
     earlier one's FOLLOWERS; the thread that draws the earlier draw's last
     band counts it down, and at 0 opens the bands that stand at it
     (port_pipe_done);
   - a band of a pass that follows the bands of the draw before it
     (port_pipe_sources) waits for some bands' rows. It is marked in the
     FOLLOWERS of the first of them that is not past the earlier draw, and
     the thread that draws that band opens it (port_pipe_told).

   Meanwhile the later draws are handed over behind it, so the bands that do
   not wait have work. A draw waits for earlier draws alone, so the earliest
   one not done never waits, and the bands always come to an end.

   The two sides write in one order (all of it sequentially consistent):
   whoever leaves a band waiting stores that first and then looks once more
   at what it waits for; whoever ends that stores it first and then looks for
   bands that wait. One of the two sees the other, and only one of them can
   change the band's state.

   Whoever opens a band calls a thread for it, unless one looks for work
   already (graphics_threads.c). */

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

/* the first of the bands that BAND's draw D waits for that is not past the
   draws before D's UNTIL; -1 when they all are */
static int port_pipe_behind(struct port_pipe_draw const *d, unsigned band)
{
	unsigned long long needs = d->waits ? d->needs[band] & ~(1ull << band) : 0;
	for (; needs; needs &= needs - 1)
		if (!port_pipe_past(&port_pipe_bands[__builtin_ctzll(needs)], d->until))
			return __builtin_ctzll(needs);
	return -1;
}

/* a band this thread has given the state OPEN: for any thread now */
static void port_pipe_offer(unsigned band)
{
	__atomic_fetch_or(&port_pipe_open, 1ull << band, __ATOMIC_SEQ_CST);
}

/* a band left waiting opened, when it still is (1) */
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

/* the next draw of a band this thread holds, when it may be drawn now. NULL
   when none may: the band is then empty or left waiting, and no longer this
   thread's. (A draw's place may be another draw's once the band is let go:
   what is read there after that decides only whether the band is taken back
   to be looked at again, and that succeeds only while no other thread has
   it.) */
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

/* the bands that wait for this one's rows, which this thread has just moved
   on: those that need wait no longer opened (this thread alone moves it, so
   one marked again here is seen after its next draw) */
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

/* the check's: the bytes a draw's stages read, once nothing before it
   writes them any more */
static void port_pipe_hashes(struct port_pipe_draw *d)
{
	unsigned t;
	for (t = 0; t < PORT_TEXTURE_STAGES; t++)
		d->hashes[t] = d->bands ? port_pipe_stage_hash(d, t) : 0;
}

/* and hashed again when it is done, before a later draw may write them */
static void port_pipe_hashes_same(struct port_pipe_draw *d)
{
	unsigned i;
	for (i = 0; i < PORT_TEXTURE_STAGES; i++)
	{
		if (d->hashes[i] == 0)
			continue;
		if (d->hashes[i] == 1)
		{
			port_pipe_passed++;
			continue;
		}
		port_pipe_checked++;
		if (port_pipe_stage_hash(d, i) != d->hashes[i] && ++port_pipe_changed <= 20)
			fprintf(stderr, "raster pipe check: draw %lu, stage %u: the bytes it reads changed while it "
				"was drawn\n", d->number, i);
	}
}

/* the draw's last band is done: the later draws that waited for it counted
   down, those that wait for nothing more let go, and the draws done counted
   in their order */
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
	   nothing to wait for) */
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

/* a band this thread holds, its draws drawn in their order until none may
   be drawn, LIMIT are (0: no limit) or the draws before *FIRST are done; the
   draws drawn. Draws that can be handed over meanwhile are, a few at a time:
   every free thread may be waiting for them */
static unsigned port_pipe_draw_held(unsigned band, unsigned limit, unsigned long const *first)
{
	struct port_pipe_band *b = &port_pipe_bands[band];
	struct port_pipe_draw *d;
	unsigned taken = 0;
	while ((d = port_pipe_next(band)) != NULL)
	{
		if ((limit && taken == limit) || port_pipe_reached(first))
		{
			__atomic_store_n(&b->state, PORT_BAND_OPEN, __ATOMIC_SEQ_CST);
			port_pipe_offer(band);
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

/* the earlier draws in flight that draw NUMBER meets, into MET; how many.
   Where its bands wait for some bands' rows alone, its NEEDS say which */
static unsigned port_pipe_find_met(struct port_pipe_draw *d, unsigned long number, unsigned long met[PORT_PIPE_DRAWS])
{
	unsigned long m, first = __atomic_load_n(&port_raster_drawn_count, __ATOMIC_ACQUIRE);
	unsigned long long needs[PORT_RASTER_BANDS];
	unsigned mets = 0, band;
	d->waits = 0;
	/* (the draw before this one still has its place: it was handed over last,
	   and its place is another's only a flight's draws on) */
	port_pipe_same_writes(d, first != number ? &port_pipe_draws[(number - 1) % port_pipe_flight] : NULL);
	for (m = first; m != number; m++)
	{
		struct port_pipe_draw const *other = &port_pipe_draws[m % port_pipe_flight];
		int meets, apart, passes = 0;
		/* a draw done since FIRST was read may have had its place taken by a
		   later draw, set up ahead on another thread: its number is then no
		   longer M's (it is set before the place's memory is written), and a
		   draw that is done is not waited for */
		if (__atomic_load_n(&other->number, __ATOMIC_SEQ_CST) != m)
			continue;
		apart = port_pipe_apart(d, other);
		if (apart && !port_pipe_check)
			continue;
		meets = port_pipe_meets(d, other, port_pipe_passes() ? needs : NULL, &passes);
		/* (nor does an answer from a place just taken by a later draw count: the
		   place was read before its number is looked at again) */
		__atomic_thread_fence(__ATOMIC_ACQUIRE);
		if (__atomic_load_n(&other->number, __ATOMIC_SEQ_CST) != m)
			continue;
		/* the check: the long way says the same */
		if (apart && (meets || passes) && ++port_pipe_changed <= 20)
			fprintf(stderr, "raster pipe check: draw %lu meets draw %lu, seen as apart\n", number, m);
		if (meets)
		{
			met[mets++] = m;
			port_pipe_met[meets - 1]++;
		}
		else if (passes)
		{
			if (!d->waits)
			{
				memset(d->needs, 0, sizeof(d->needs));
				port_pipe_followed++;
			}
			for (band = 0; band < port_pipe_band_count; band++)
				d->needs[band] |= needs[band];
			d->waits = 1;
			d->until = m + 1;
		}
	}
	return mets;
}

/* draw NUMBER marked in the places of the draws it meets that are not done
   yet: they count it down (port_pipe_done) */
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
		port_pipe_waited_meet++;
	else if (port_pipe_check)
		port_pipe_hashes(d);
	pthread_mutex_unlock(&port_raster_queue_lock);
}

/* the queued draw NUMBER, set up, to its bands (with port_pipe_handing: one
   thread at a time, the draws in their order); the bands it opened. A draw
   that has to wait goes to its bands all the same, and waits there
   (port_pipe_next) */
static int port_pipe_hand_over(unsigned long number)
{
	struct port_pipe_draw *d = &port_pipe_draws[number % port_pipe_flight];
	unsigned long long left = d->bands;
	unsigned long met[PORT_PIPE_DRAWS];
	unsigned mets;
	int opened = 0;
	port_pipe_empty += d->empty != 0;
	port_pipe_handed++;
	port_pipe_follow_look(number);
	mets = port_pipe_find_met(d, number, met);
	if (mets && left)
		port_pipe_wait_for(d, number, met, mets);
	else if (port_pipe_check)
		port_pipe_hashes(d);
	/* a draw with nothing for any band is done */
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
			__atomic_store_n(&b->state, PORT_BAND_OPEN, __ATOMIC_SEQ_CST);
			port_pipe_offer(band);
			opened++;
		}
	}
	return opened;
}

/* the next draw can be handed over: its place is free, and it is set up or
   no thread has it. (Whoever queues a draw, sets one up or counts one done
   looks here after; a thread that finds another handing over may go: that
   one looks once more after it has stopped.) */
static int port_pipe_next_ready(void)
{
	unsigned long n = __atomic_load_n(&port_pipe_dispatched, __ATOMIC_SEQ_CST);
	unsigned long drawn = __atomic_load_n(&port_raster_drawn_count, __ATOMIC_SEQ_CST);
	if (n == __atomic_load_n(&port_raster_queued_count, __ATOMIC_SEQ_CST) || (long)(n - drawn) >= (long)port_pipe_flight)
		return 0;
	return __atomic_load_n(&port_pipe_draws[n % port_pipe_flight].prepared, __ATOMIC_SEQ_CST) == n + 1 ||
		__atomic_load_n(&port_pipe_claimed, __ATOMIC_SEQ_CST) == n;
}

static int port_pipe_hand_waits(void)
{
	return !__atomic_load_n(&port_pipe_handing, __ATOMIC_SEQ_CST) && port_pipe_next_ready();
}

/* the queued draws that can be handed over, handed over by this thread
   unless another is at it: at most LIMIT of them for a thread that holds a
   band meanwhile, 0 for one that will take one of the bands opened; how
   many */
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
	fprintf(stderr, "raster notes, bands: bands %u, draws in flight at most %u, draws handed over %lu, of them with nothing to "
		"draw %lu, set up before their turn %lu, that waited for an earlier draw %lu, whose bands wait for rows alone %lu, "
		"bands' draws %lu, times a band was left waiting %lu, opened again %lu\n", port_pipe_band_count, port_pipe_flight,
		port_pipe_handed, port_pipe_empty, __atomic_load_n(&port_pipe_ahead_draws, __ATOMIC_RELAXED), port_pipe_waited_meet,
		port_pipe_followed, port_pipe_band_draws, __atomic_load_n(&port_pipe_left_waiting, __ATOMIC_RELAXED),
		__atomic_load_n(&port_pipe_opened, __ATOMIC_RELAXED));
	if (port_pipe_check)
		fprintf(stderr, "raster notes, bands' check: stages compared %lu, changed while drawn %lu, passed over as they are the "
			"draw's own target %lu, waits for a write laid out another way %lu, for a read of what the draw writes %lu, "
			"for a write of what the draw reads %lu\n", port_pipe_checked, port_pipe_changed, port_pipe_passed,
			port_pipe_met[0], port_pipe_met[1], port_pipe_met[2]);
}
