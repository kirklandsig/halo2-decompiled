/* port/graphics/graphics_second.c queues device calls from the game's thread
   for a second thread to run (graphics_second.h).

   Start with port_second_call, which reserves space for a call.
   port_second_show makes completed entries visible to port_second_main,
   which runs them. Follow port_second_run_to to see how the game's thread
   waits for the reader to reach a given byte position.

   One thread writes and one reads. The queue is a ring of bytes: each call is the function that runs
   it, the bytes up to the next one, and its own words. Both ends count bytes without end; the calls up
   to `written` may run, those up to `read` have. The writer shows its calls to the reader in bunches
   (port_second_go, at each draw), as most calls only set a state.
   In late mode the writer shows them only when it waits for room or for calls to finish.

   A thread that finds nothing to do looks a while and then sleeps. No wakeup can get lost. Each side sets
   a flag before it sleeps (port_second_sleeps, port_second_writer_waiting) and then looks at the other's
   count once more. The other side moves its count first and looks at the flag after that. So the reader
   does not sleep while calls wait, and the game's thread does not sleep once its calls have run. */

#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <xmmintrin.h>

#include "graphics_cores.h"
#include "graphics_target.h"
#include "graphics_raster.h"
#include "graphics_second.h"
#include "graphics_thread_id.h"
#include "graphics_time.h"
#include "../runtime/host_faults.h" /* port_host_fault_stack */
#include "../runtime/monotonic.h"

/* the ring: the heaviest pictures seen need about one megabyte */
#define PORT_SECOND_ROOM (2u << 20)
/* the most one call may take of it */
#define PORT_SECOND_LARGEST (PORT_SECOND_ROOM / 4)
/* how often a thread looks again before it sleeps */
#define PORT_SECOND_LOOKS 1000
/* the writer checks window events when this many milliseconds expire */
#define PORT_SECOND_ANSWER_MS 20

struct port_second_head
{
	void (*run)(void const *call); /* NULL: the rest of the ring is left empty */
	unsigned bytes;                /* from this head to the next */
};
static unsigned char port_second_ring[PORT_SECOND_ROOM] __attribute__((aligned(64)));
static unsigned port_second_filled;                                  /* the writer's: calls put in up to here */
static unsigned port_second_written __attribute__((aligned(64)));    /* and shown to the reader */
static unsigned port_second_read __attribute__((aligned(64)));       /* run up to here */

static pthread_mutex_t port_second_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t port_second_more = PTHREAD_COND_INITIALIZER;   /* for the reader: calls, or the end */
static pthread_cond_t port_second_progress = PTHREAD_COND_INITIALIZER; /* for the writer: calls have run */
static int port_second_sleeps;                                       /* the reader sleeps */
static int port_second_writer_waiting;                               /* the writer sleeps until */
static unsigned port_second_until;                                   /* the calls up to here have run */

static pthread_t port_second_thread;
static port_thread_id port_second_self;
static int port_second_runs, port_second_ending, port_second_failed;
static struct port_second_counts port_second_counted;

int port_second_mode(void)
{
	static int mode = -1;
	if (mode < 0)
	{
		char const *v = getenv("HALO2_PORT_SECOND_THREAD");
		mode = !v || !*v || !strcmp(v, "0") ? PORT_SECOND_OFF : !strcmp(v, "late") ? PORT_SECOND_LATE :
			!strcmp(v, "check") ? PORT_SECOND_CHECK : PORT_SECOND_ON;
	}
	return mode;
}

void port_second_counts_get(struct port_second_counts *out)
{
	/* The reader can write frame notes while the game starts its wait. */
	out->calls = port_second_counted.calls;
	out->full = port_second_counted.full;
	out->most = port_second_counted.most;
	out->waits = __atomic_load_n(&port_second_counted.waits, __ATOMIC_RELAXED);
	out->slept = __atomic_load_n(&port_second_counted.slept, __ATOMIC_RELAXED);
}

int port_second_here(void)
{
	return __atomic_load_n(&port_second_runs, __ATOMIC_ACQUIRE) && port_same_thread(port_second_self, port_this_thread());
}

/* ---- the second thread ---- */

static void port_second_sleep(unsigned at)
{
	int look;
	for (look = 0; look < PORT_SECOND_LOOKS; look++)
	{
		if (__atomic_load_n(&port_second_written, __ATOMIC_ACQUIRE) != at)
			return;
		_mm_pause();
	}
	pthread_mutex_lock(&port_second_lock);
	__atomic_store_n(&port_second_sleeps, 1, __ATOMIC_SEQ_CST);
	__atomic_add_fetch(&port_second_counted.slept, 1, __ATOMIC_RELAXED);
	while (__atomic_load_n(&port_second_written, __ATOMIC_SEQ_CST) == at && !port_second_ending)
		pthread_cond_wait(&port_second_more, &port_second_lock);
	__atomic_store_n(&port_second_sleeps, 0, __ATOMIC_SEQ_CST);
	pthread_mutex_unlock(&port_second_lock);
}

/* Has the reader reached TARGET? The positions are at most one ring apart,
   so the signed difference keeps their order even when the byte count wraps. */
static inline __attribute__((always_inline)) int port_second_reached(unsigned position, unsigned target)
{
	return (int)(position - target) >= 0;
}

static void *port_second_main(void *unused)
{
	unsigned at = __atomic_load_n(&port_second_read, __ATOMIC_ACQUIRE), to;
	(void)unused;
	port_host_fault_stack();
	port_cores_second();
	port_time_second_thread();
	for (;;)
	{
		while ((to = __atomic_load_n(&port_second_written, __ATOMIC_ACQUIRE)) == at)
		{
			if (__atomic_load_n(&port_second_ending, __ATOMIC_ACQUIRE))
				return NULL;
			port_second_sleep(at);
		}
		while (at != to)
		{
			struct port_second_head const *head =
				(struct port_second_head const *)(port_second_ring + at % PORT_SECOND_ROOM);
			if (head->run)
				head->run(head + 1);
			at += head->bytes;
			__atomic_store_n(&port_second_read, at, __ATOMIC_SEQ_CST);
			if (__atomic_load_n(&port_second_writer_waiting, __ATOMIC_SEQ_CST) &&
				port_second_reached(at, __atomic_load_n(&port_second_until, __ATOMIC_RELAXED)))
			{
				pthread_mutex_lock(&port_second_lock);
				pthread_cond_signal(&port_second_progress);
				pthread_mutex_unlock(&port_second_lock);
			}
		}
	}
}

static void *port_second_begin(void *unused)
{
	/* Set the ID here, so that port_second_here works from the thread's first call on, however late
	   pthread_create returns to the game's thread. */
	port_second_self = port_this_thread();
	__atomic_store_n(&port_second_runs, 1, __ATOMIC_RELEASE);
	return port_second_main(unused);
}

int port_second_ready(void)
{
	if (port_second_mode() == PORT_SECOND_OFF || port_second_failed)
		return 0;
	if (__atomic_load_n(&port_second_runs, __ATOMIC_ACQUIRE))
		return 1;
	port_second_ending = 0;
	if (port_raster_processors() < 2 || pthread_create(&port_second_thread, NULL, port_second_begin, NULL) != 0)
	{
		port_second_failed = 1;
		port_graphics_note("graphics: no second thread for the drawing (one processor, or the host gave none): the game's "
			"thread draws");
		return 0;
	}
	while (!__atomic_load_n(&port_second_runs, __ATOMIC_ACQUIRE))
		sched_yield();
	return 1;
}

void port_second_end(void)
{
	if (!__atomic_load_n(&port_second_runs, __ATOMIC_ACQUIRE) || port_second_here())
		return;
	port_second_wait();
	pthread_mutex_lock(&port_second_lock);
	__atomic_store_n(&port_second_ending, 1, __ATOMIC_RELEASE);
	pthread_cond_signal(&port_second_more);
	pthread_mutex_unlock(&port_second_lock);
	pthread_join(port_second_thread, NULL);
	__atomic_store_n(&port_second_runs, 0, __ATOMIC_RELEASE);
}

/* The window takes events when it shows a picture. Lend the game's
   thread the pixels or target until SHOW returns. Wake either wait
   it can be in. Never take the blank lock under the queue lock. */
static void (*port_second_window)(void *);
static void *port_second_picture;
/* During SHOW this thread stands in for the reader if the display is
   lost and the window ends the program here (port_vulkan_stop). */
__thread int port_second_showing;

int port_second_window_waiting(void)
{
	return __atomic_load_n(&port_second_window, __ATOMIC_ACQUIRE) != NULL;
}

void port_second_show_window(void (*show)(void *), void *picture)
{
	port_second_picture = picture;
	__atomic_store_n(&port_second_window, show, __ATOMIC_RELEASE);
	port_pace_wake();
	pthread_mutex_lock(&port_second_lock);
	pthread_cond_signal(&port_second_progress);
	while (port_second_window_waiting())
		pthread_cond_wait(&port_second_more, &port_second_lock);
	pthread_mutex_unlock(&port_second_lock);
}

void port_second_take_window(void)
{
	void (*show)(void *) = __atomic_load_n(&port_second_window, __ATOMIC_ACQUIRE);
	if (!show)
		return;
	/* A slow display is a stop even during pacing. When waiting for
	   the queue, both the blank count and sound allow nested stops. */
	port_stop_begin();
	port_time_enter(PORT_TIME_FILE);
	port_second_showing = 1;
	show(port_second_picture);
	port_second_showing = 0;
	port_time_leave();
	port_stop_end();
	pthread_mutex_lock(&port_second_lock);
	__atomic_store_n(&port_second_window, NULL, __ATOMIC_RELEASE);
	pthread_cond_signal(&port_second_more);
	pthread_mutex_unlock(&port_second_lock);
}

/* ---- the game's thread ---- */

static void port_second_show(void)
{
	if (port_second_written == port_second_filled)
		return;
	__atomic_store_n(&port_second_written, port_second_filled, __ATOMIC_SEQ_CST);
	if (__atomic_load_n(&port_second_sleeps, __ATOMIC_SEQ_CST))
	{
		pthread_mutex_lock(&port_second_lock);
		pthread_cond_signal(&port_second_more);
		pthread_mutex_unlock(&port_second_lock);
	}
}

void port_second_go(void)
{
	if (port_second_mode() != PORT_SECOND_LATE)
		port_second_show();
}

static int port_second_has_run(unsigned to)
{
	return port_second_reached(__atomic_load_n(&port_second_read, __ATOMIC_SEQ_CST), to);
}

/* Make the queued calls visible and wait until the reader reaches byte position TO.
   The game's thread handles window events, so it checks for them each time
   a timed wait expires. If the reader still has work after the initial polling,
   the rest of the wait counts as a stop, like a long device call (port_stop_begin).
   Between presents, the game receives at most a quarter of a second's worth
   of vertical blanks during stops. This limit does not apply outside stops. */
static void port_second_run_to(unsigned to)
{
	int look;
	port_second_show();
	port_time_enter(PORT_TIME_SECOND);
	for (look = 0; look < PORT_SECOND_LOOKS && !port_second_has_run(to); look++)
		_mm_pause();
	if (!port_second_has_run(to))
	{
		port_stop_begin();
		pthread_mutex_lock(&port_second_lock);
		__atomic_store_n(&port_second_until, to, __ATOMIC_RELAXED);
		__atomic_store_n(&port_second_writer_waiting, 1, __ATOMIC_SEQ_CST);
		while (!port_second_has_run(to))
		{
			struct timespec const until = port_monotonic_deadline(PORT_SECOND_ANSWER_MS);
			if (port_second_window_waiting())
			{
				pthread_mutex_unlock(&port_second_lock);
				port_second_take_window();
				pthread_mutex_lock(&port_second_lock);
				continue;
			}
			if (pthread_cond_clockwait(&port_second_progress, &port_second_lock, CLOCK_MONOTONIC, &until) == ETIMEDOUT)
			{
				pthread_mutex_unlock(&port_second_lock);
				port_target_window_answer();
				pthread_mutex_lock(&port_second_lock);
			}
		}
		__atomic_store_n(&port_second_writer_waiting, 0, __ATOMIC_SEQ_CST);
		pthread_mutex_unlock(&port_second_lock);
		port_stop_end();
	}
	port_time_leave();
}

void port_second_wait(void)
{
	__atomic_add_fetch(&port_second_counted.waits, 1, __ATOMIC_RELAXED);
	port_second_run_to(port_second_filled);
}

static void port_second_room_for(unsigned bytes)
{
	unsigned held = port_second_filled + bytes - __atomic_load_n(&port_second_read, __ATOMIC_ACQUIRE);
	if (held > PORT_SECOND_ROOM)
	{
		/* Wait until at least a quarter of the ring is free, to spare the next calls a wait. */
		port_second_counted.full++;
		port_second_run_to(port_second_filled + PORT_SECOND_LARGEST - PORT_SECOND_ROOM);
		held = port_second_filled + bytes - __atomic_load_n(&port_second_read, __ATOMIC_ACQUIRE);
	}
	if (held > port_second_counted.most)
		port_second_counted.most = held;
}

/* Reserve one contiguous entry and return its payload. A NULL function
   tells the reader to skip the remaining bytes to the start of the ring. */
static inline __attribute__((always_inline)) void *port_second_append(void (*run)(void const *call), unsigned bytes)
{
	struct port_second_head *head;
	port_second_room_for(bytes);
	head = (struct port_second_head *)(port_second_ring + port_second_filled % PORT_SECOND_ROOM);
	head->run = run;
	head->bytes = bytes;
	port_second_filled += bytes;
	return head + 1;
}

void *port_second_call(void (*run)(void const *call), size_t bytes)
{
	unsigned const step = sizeof(struct port_second_head);
	unsigned const need = step + (((unsigned)bytes + step - 1) & ~(step - 1));
	void *call;
	unsigned left;
	if (bytes > PORT_SECOND_LARGEST - 2 * step)
		return NULL;
	left = PORT_SECOND_ROOM - port_second_filled % PORT_SECOND_ROOM;
	if (left < need)
		port_second_append(NULL, left);
	call = port_second_append(run, need);
	port_second_counted.calls++;
	return call;
}
