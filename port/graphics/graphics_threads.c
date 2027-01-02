/* port/graphics/graphics_threads.c: the threads that draw what is queued: how
   many there are, how many of them are at work, and how they fall asleep and
   are called.

   Workers ask port_pipe_work (graphics_bands.c) for work. When none is ready,
   at most one worker keeps polling. The others prepare to sleep.
   port_pipe_call wakes at most one worker per task, allowing for workers
   already looking. It selects the most recent addition to the idle list first.

   Each worker registers as idle before its final check for work. A worker
   that takes a band of pixel rows wakes another if work remains and no
   worker is looking.
   Together these rules keep work from waiting while every worker sleeps.

   The device's thread, when it has to wait for the queue, is one of the
   drawing threads until what it waits for is done (port_pipe_wait).

   Start at port_pipe_start and port_pipe_thread, near the end.
   port_pipe_rest shows how a worker falls asleep, and port_pipe_follow_look
   how the number of threads at work changes. */

#define _GNU_SOURCE

#include <fenv.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "graphics_queue.h"
#include "graphics_cores.h"
#include "graphics_plan.h"
#include "../runtime/host_faults.h" /* port_host_fault_stack */
#include "../runtime/monotonic.h"

unsigned long long port_steady_ns(void)
{
	return port_monotonic_ns();
}

unsigned long long port_thread_ns(void)
{
	struct timespec now;
	clock_gettime(CLOCK_THREAD_CPUTIME_ID, &now);
	return (unsigned long long)now.tv_sec * 1000000000ull + (unsigned long long)now.tv_nsec;
}

/* ---- how many ---- */

#ifdef __linux__
__thread const cpu_set_t *port_worker_cores;

static int port_worker_allowance(cpu_set_t *allowed)
{
	if (!port_worker_cores)
		return sched_getaffinity(0, sizeof(*allowed), allowed) == 0;
	*allowed = *port_worker_cores;
	return 1;
}
#endif

/* The processors available to new workers, or 0 where the host does not say. */
static long port_allowed_processors(void)
{
#ifdef __linux__
	cpu_set_t allowed;
	if (port_worker_allowance(&allowed))
		return CPU_COUNT(&allowed);
#endif
	return 0;
}

/* the processors the workers may run on (a run held to 8 of 32 has 8),
   or the host's online processors where its allowance is unknown */
long port_raster_processors(void)
{
	long const allowed = port_allowed_processors();
	return allowed > 0 ? allowed : sysconf(_SC_NPROCESSORS_ONLN);
}

/* Round half up. A core just below half the fastest pace is slow. */
long port_fast_cutoff(long const *pace, long count)
{
	long most = 0;
	for (long i = 0; i < count; i++)
		if (pace[i] > most)
			most = pace[i];
	return most / 2 + most % 2;
}

long port_raster_fast_ones(long const *pace, long count)
{
	long const cutoff = port_fast_cutoff(pace, count);
	long fast = 0;
	for (long i = 0; i < count; i++)
		fast += pace[i] >= cutoff;
	return fast;
}

#ifdef __linux__
/* Keep the CPU numbers even when the allowed list has holes. Do not
   compare capacities with frequencies or count missing readings as slow. */
int port_read_paces(const char *folder, const cpu_set_t *allowed, const char *what, long *pace)
{
	for (int i = 0; i < CPU_SETSIZE; i++)
	{
		if (!CPU_ISSET(i, allowed))
			continue;
		char name[512];
		int length = snprintf(name, sizeof(name), "%s/cpu%d/%s", folder, i, what);
		if (length < 0 || (size_t)length >= sizeof(name))
			return 0;
		FILE *file = fopen(name, "r");
		if (!file)
			return 0;
		int read = fscanf(file, "%ld", &pace[i]);
		fclose(file);
		if (read != 1 || pace[i] <= 0)
			return 0;
	}
	return 1;
}

/* Count software workers by capacity alone. Leave holes at zero so
   they fall below the cutoff for any positive pace. */
static long port_raster_capacity_count(const char *folder, const cpu_set_t *allowed)
{
	long pace[CPU_SETSIZE] = {0};
	if (!port_read_paces(folder, allowed, "cpu_capacity", pace) || !CPU_COUNT(allowed))
		return 0;
	return port_raster_fast_ones(pace, CPU_SETSIZE);
}
#endif

/* A frame waits for its slowest band. Keep the worker count based on
   capacity where available, otherwise use the number of processors. */
static long port_raster_threads_worth(void)
{
#ifdef __linux__
	cpu_set_t allowed;
	if (port_worker_allowance(&allowed))
	{
		long count = port_raster_capacity_count("/sys/devices/system/cpu", &allowed);
		if (count)
			return count;
	}
#endif
	return port_raster_processors();
}

unsigned port_pipe_threads;
static pthread_mutex_t port_pipe_lock = PTHREAD_MUTEX_INITIALIZER;
/* port_pipe_looking counts workers polling or preparing to sleep and workers
   already called that have not yet finished waking up.
   port_pipe_idle counts entries on the idle list. A worker joins the list
   before its last check for work. Hold port_pipe_lock to change this count. */
static unsigned port_pipe_looking __attribute__((aligned(64))), port_pipe_idle;
/* for the notes: times a thread sleeps on the idle list, wake-ups through
   port_pipe_call, and the threads that have stack space for fault reports */
static unsigned long port_pipe_slept, port_pipe_called;
static unsigned port_pipe_stacks;

/* ---- the drawing threads at work follow the free processors ----

   With the PC to itself the game gains from more than sixteen drawing
   threads. On a busy PC it loses by them: a thread that loses its processor
   while it holds a band holds up that band's later draws. So in automatic
   mode without a count set, the port asks for a thread for each processor
   counted worth using (at most PORT_PIPE_THREADS_AT_MOST). Up to
   PORT_PIPE_THREADS_FLOOR start at work. The others are parked
   (asleep, holding no band) until those at work get a processor nearly
   whenever they are ready to run.

   At least PORT_PIPE_FOLLOW_NS apart, as draws are handed over, two times are taken:
   how long the threads at work were awake, and how long they ran by their own
   clocks. The difference estimates the time they waited for a processor.
   Without a worker clock, all its awake time counts as waiting. Under
   PORT_PIPE_FOLLOW_GROW parts in 1000 of the time awake, up to two more threads
   are put to work. Over PORT_PIPE_FOLLOW_SHRINK parts, as many fewer as waited
   on average, two at least where the floor allows. Nothing changes where they
   slept nearly all the time.

   In automatic mode with PORT_PIPE_THREADS_FLOOR workers or fewer,
   all start active. A worker on every processor can make the device
   thread wait for a turn to issue draws. The workers soon run out of
   work. So in this range, if at least two workers start,
   port_raster_device_sleeps lets the last worker run during the game's
   own blank wait or a direct swap's blank wait and parks it when that
   wait ends. A queued swap leaves it alone. A lone worker stays active.
   The device thread helps draw while it waits for the queue.

   No pixel hangs on which threads draw: the bands are the same whatever the
   count at work.

   HALO2_PORT_RASTER_FOLLOW: unset or 1, both of these; 0, a fixed number of threads, at
   most PORT_PIPE_THREADS_FLOOR, all at work; shake (a test), the count goes
   through a fixed cycle from two threads to all, capped at the number
   started, one step a draw, so that frames can be compared while threads park and come back.
   HALO2_PORT_RASTER_THREADS asks for a count, up to PORT_PIPE_THREADS_AT_MOST,
   all at work unless the test cycles them. The queue's notes have the counts. */
#define PORT_PIPE_THREADS_FLOOR 16
#define PORT_PIPE_FOLLOW_NS 250000000ull
#define PORT_PIPE_FOLLOW_GROW 30
#define PORT_PIPE_FOLLOW_SHRINK 80

struct port_pipe_worker
{
	/* the clock of its processor time, where the host has one */
	clockid_t clock;
	int has_clock;
	/* asleep until it is called (port_pipe_lock held) */
	pthread_cond_t more;
	int called;
	/* when it fell asleep (0 awake) and its time asleep so far, in ns
	   (port_pipe_lock held), and both clocks at the last look */
	unsigned long long asleep_since, asleep_ns, seen_asleep_ns, seen_cpu_ns;
} __attribute__((aligned(64)));

/* (the last place is the device's thread's, which works while it waits) */
#define PORT_PIPE_DEVICE PORT_PIPE_THREADS_AT_MOST
static struct port_pipe_worker port_pipe_workers[PORT_PIPE_THREADS_AT_MOST + 1];
static unsigned char port_pipe_sleeping[PORT_PIPE_THREADS_AT_MOST + 1];   /* worker numbers in the idle list, most recent last */
/* the threads at work: those with a number below this (every thread
   started when the count does not follow) */
static unsigned port_pipe_active = PORT_PIPE_THREADS_AT_MOST;
static unsigned port_pipe_floor;
/* The device thread activates the last worker when it sleeps and asks it to park when it wakes. */
static int port_pipe_spare;
static pthread_cond_t port_pipe_unpark = PTHREAD_COND_INITIALIZER;
enum port_pipe_policy
{
	PORT_PIPE_UNSET = -1, PORT_PIPE_FIXED, PORT_PIPE_AUTOMATIC, PORT_PIPE_SHAKE
};
static enum port_pipe_policy port_pipe_follow_value = PORT_PIPE_UNSET;
static unsigned long long port_pipe_follow_at;
/* for the notes. A look is one check of the count by port_pipe_follow_look,
   not a worker's search for work (port_pipe_looking). Kept here: the looks,
   those that put more threads to work, fewer, and those that changed nothing,
   with those of them that found the threads mostly asleep; the least and the
   most threads at work; the count at work times the
   time it held, that time, the threads' time awake and their time without a
   processor (ns) */
static unsigned long port_pipe_follow_looks, port_pipe_follow_grew, port_pipe_follow_shrank, port_pipe_follow_kept,
	port_pipe_follow_asleep;
static unsigned port_pipe_follow_least, port_pipe_follow_most;
static unsigned long long port_pipe_follow_count_ns, port_pipe_follow_span_ns, port_pipe_follow_awake_ns,
	port_pipe_follow_waited_ns;

/* a drawing thread's processor time so far, in ns (0 when the host has no
   such clock for it, or the thread has ended). It goes by the clock's number and not by the
   thread's handle: as an app stops the game its threads end one after the
   other, and a handle reads memory that went with its thread */
static unsigned long long port_pipe_worker_cpu_ns(struct port_pipe_worker const *w)
{
	struct timespec now;
	if (!w->has_clock || clock_gettime(w->clock, &now) != 0)
		return 0;
	return (unsigned long long)now.tv_sec * 1000000000ull + (unsigned long long)now.tv_nsec;
}

static enum port_pipe_policy port_pipe_follow(void)
{
	if (port_pipe_follow_value == PORT_PIPE_UNSET)
	{
		char const *asked = getenv("HALO2_PORT_RASTER_FOLLOW");
		port_pipe_follow_value = asked && !strcmp(asked, "0") ? PORT_PIPE_FIXED :
			asked && !strcmp(asked, "shake") ? PORT_PIPE_SHAKE : PORT_PIPE_AUTOMATIC;
	}
	return port_pipe_follow_value;
}

/* a drawing thread falls asleep and wakes (port_pipe_lock held): its time
   asleep kept for the looks */
static void port_pipe_sleeps(unsigned self)
{
	if (port_pipe_follow_value == PORT_PIPE_AUTOMATIC)
		port_pipe_workers[self].asleep_since = port_steady_ns();
}

static void port_pipe_wakes(unsigned self)
{
	struct port_pipe_worker *w = &port_pipe_workers[self];
	if (w->asleep_since)
	{
		w->asleep_ns += port_steady_ns() - w->asleep_since;
		w->asleep_since = 0;
	}
}

/* the count at work set (port_pipe_lock held): threads parked are woken
   when it grows. A worker checks whether to park at the top of its loop. */
static void port_pipe_set_active(unsigned next)
{
	unsigned now = port_pipe_active;
	if (next == now)
		return;
	__atomic_store_n(&port_pipe_active, next, __ATOMIC_RELEASE);
	if (next > now)
		pthread_cond_broadcast(&port_pipe_unpark);
	if (next < port_pipe_follow_least)
		port_pipe_follow_least = next;
	if (next > port_pipe_follow_most)
		port_pipe_follow_most = next;
}

/* Adjusts the number of active drawing threads as the queue hands over a draw.
   In automatic mode, check every sixteenth draw if at least PORT_PIPE_FOLLOW_NS
   has passed and more workers exist than the minimum. Use the time the workers
   spend waiting for a processor to choose the count. The shake test steps
   through its cycle on every draw. A fixed count stays unchanged. */
void port_pipe_follow_look(unsigned long number)
{
	unsigned long long now, span, awake = 0, waited = 0;
	unsigned i, active, next;
	if (port_pipe_follow_value == PORT_PIPE_SHAKE)
	{
		/* the test's cycle: 2, 3, 5, 9, ... up to all, then all, then again */
		unsigned step = (unsigned)(number % 7), count = 1 + (1u << step);
		pthread_mutex_lock(&port_pipe_lock);
		port_pipe_set_active(step == 6 || count > port_pipe_threads ? port_pipe_threads : count);
		port_pipe_follow_looks++;
		pthread_mutex_unlock(&port_pipe_lock);
		return;
	}
	if (port_pipe_follow_value != PORT_PIPE_AUTOMATIC || (number & 15) || port_pipe_threads <= port_pipe_floor)
		return;
	if (port_steady_ns() - port_pipe_follow_at < PORT_PIPE_FOLLOW_NS)
		return;
	pthread_mutex_lock(&port_pipe_lock);
	now = port_steady_ns();
	span = now - port_pipe_follow_at;
	port_pipe_follow_at = now;
	for (i = 0; i < port_pipe_threads; i++)
	{
		struct port_pipe_worker *w = &port_pipe_workers[i];
		unsigned long long asleep = w->asleep_ns + (w->asleep_since ? now - w->asleep_since : 0);
		unsigned long long used = port_pipe_worker_cpu_ns(w);
		unsigned long long slept = asleep - w->seen_asleep_ns, ran = used - w->seen_cpu_ns;
		w->seen_asleep_ns = asleep;
		w->seen_cpu_ns = used;
		if (slept < span)
		{
			awake += span - slept;
			if (span - slept > ran)
				waited += span - slept - ran;
		}
	}
	active = next = port_pipe_active;
	port_pipe_follow_looks++;
	port_pipe_follow_count_ns += (unsigned long long)active * span;
	port_pipe_follow_span_ns += span;
	port_pipe_follow_awake_ns += awake;
	port_pipe_follow_waited_ns += waited;
	if (awake < span / 8 * active)
		port_pipe_follow_asleep++;
	else if (waited * 1000 < awake * PORT_PIPE_FOLLOW_GROW)
		next = active + 2 < port_pipe_threads ? active + 2 : port_pipe_threads;
	else if (waited * 1000 > awake * PORT_PIPE_FOLLOW_SHRINK)
	{
		unsigned fewer = (unsigned)((waited + span / 2) / span);
		if (fewer < 2)
			fewer = 2;
		next = active > port_pipe_floor + fewer ? active - fewer : port_pipe_floor;
	}
	if (next > active)
		port_pipe_follow_grew++;
	else if (next < active)
		port_pipe_follow_shrank++;
	else
		port_pipe_follow_kept++;
	port_pipe_set_active(next);
	pthread_mutex_unlock(&port_pipe_lock);
}

void port_raster_device_sleeps(int asleep)
{
	if (!__atomic_load_n(&port_pipe_spare, __ATOMIC_ACQUIRE))
		return;
	pthread_mutex_lock(&port_pipe_lock);
	port_pipe_set_active(asleep ? port_pipe_threads : port_pipe_threads - 1);
	pthread_mutex_unlock(&port_pipe_lock);
}

/* ---- asleep and called ---- */

/* two numbers to measure with. HALO2_PORT_RASTER_PIPE_SPIN limits how many
   pauses one thread spends looking for work before it sleeps. The others
   skip the pauses. The next draw may then need no wake-up.
   HALO2_PORT_RASTER_PIPE_TAKE limits how many draws a thread draws from
   a band before it lets the band go (0: no count limit) */
static unsigned port_pipe_spin = 1000, port_pipe_take;

/* a setting that is a number, 0 or more; usual when it is not set */
static unsigned port_pipe_number(char const *name, unsigned usual)
{
	char const *asked = getenv(name);
	long const number = asked && *asked ? strtol(asked, NULL, 10) : (long)usual;
	return number < 0 ? 0 : (unsigned)number;
}

/* Mark worker SELF as called: one idle worker fewer, and one more that looks for work, from now on, even if the host takes a
   while to run it. The caller holds port_pipe_lock. This shortens the idle list by its last entry, so SELF has to be that one,
   or the caller has moved the later entries over it. */
static inline __attribute__((always_inline)) void port_pipe_mark_called(unsigned self)
{
	__atomic_store_n(&port_pipe_idle, port_pipe_idle - 1, __ATOMIC_SEQ_CST);
	__atomic_add_fetch(&port_pipe_looking, 1, __ATOMIC_SEQ_CST);
	port_pipe_workers[self].called = 1;
}

void port_pipe_call(unsigned pieces)
{
	unsigned looking = __atomic_load_n(&port_pipe_looking, __ATOMIC_SEQ_CST), called = 0, i;
	unsigned char who[PORT_PIPE_THREADS_AT_MOST + 1];
	if (pieces <= looking || !__atomic_load_n(&port_pipe_idle, __ATOMIC_SEQ_CST))
		return;
	pieces -= looking;
	pthread_mutex_lock(&port_pipe_lock);
	while (pieces-- && port_pipe_idle)
	{
		unsigned self = port_pipe_sleeping[port_pipe_idle - 1];
		port_pipe_mark_called(self);
		who[called++] = (unsigned char)self;
	}
	port_pipe_called += called;
	pthread_mutex_unlock(&port_pipe_lock);
	for (i = 0; i < called; i++)
		pthread_cond_signal(&port_pipe_workers[who[i]].more);
}

/* Wakes one idle worker if work remains and nobody is looking for it. */
void port_pipe_call_on(void)
{
	if (__atomic_load_n(&port_pipe_idle, __ATOMIC_SEQ_CST) && !__atomic_load_n(&port_pipe_looking, __ATOMIC_SEQ_CST) &&
		port_pipe_work_waits())
		port_pipe_call(1);
}

/* a thread that found nothing to do: awake a while longer, then asleep until
   it is called. FIRST, for the device's thread alone: it goes back once the draws
   before *FIRST are done */
static void port_pipe_rest(unsigned self, unsigned long const *first)
{
	struct port_pipe_worker *w = &port_pipe_workers[self];
	unsigned spin = port_pipe_spin, k;
	/* (one looks at a time: every one of them takes a processor) */
	if (__atomic_add_fetch(&port_pipe_looking, 1, __ATOMIC_SEQ_CST) > 1)
		spin = 0;
	for (k = 0; k < spin; k++)
	{
		if (port_pipe_work_waits() || port_pipe_reached(first))
		{
			__atomic_sub_fetch(&port_pipe_looking, 1, __ATOMIC_SEQ_CST);
			return;
		}
		_mm_pause();
	}
	pthread_mutex_lock(&port_pipe_lock);
	/* Join the idle list before the final check. A producer must either see
	   us there or leave work that this check sees. */
	w->called = 0;
	port_pipe_sleeping[port_pipe_idle] = (unsigned char)self;
	__atomic_store_n(&port_pipe_idle, port_pipe_idle + 1, __ATOMIC_SEQ_CST);
	__atomic_sub_fetch(&port_pipe_looking, 1, __ATOMIC_SEQ_CST);
	if (port_pipe_work_waits() || port_pipe_reached(first))
	{
		/* (still the last of those asleep: the lock is held) */
		__atomic_store_n(&port_pipe_idle, port_pipe_idle - 1, __ATOMIC_SEQ_CST);
		pthread_mutex_unlock(&port_pipe_lock);
		return;
	}
	port_pipe_slept++;
	port_pipe_sleeps(self);
	while (!w->called)
		pthread_cond_wait(&w->more, &port_pipe_lock);
	port_pipe_wakes(self);
	pthread_mutex_unlock(&port_pipe_lock);
	/* (counted as looking by who called it) */
	__atomic_sub_fetch(&port_pipe_looking, 1, __ATOMIC_SEQ_CST);
}

/* what the device's thread waits for: it works meanwhile, and is called
   when the draws before port_pipe_device_first are done */
static unsigned long port_pipe_device_first;
static int port_pipe_device_waits;

/* a draw was counted done: the device's thread woken when it was the last
   it waits for (the queue's lock held) */
void port_pipe_device_told(void)
{
	unsigned i, found = 0;
	if (!__atomic_load_n(&port_pipe_device_waits, __ATOMIC_SEQ_CST))
		return;
	unsigned long first = __atomic_load_n(&port_pipe_device_first, __ATOMIC_RELAXED);
	if (!port_pipe_reached(&first))
		return;
	pthread_mutex_lock(&port_pipe_lock);
	/* Remove the device thread from anywhere in the idle list, preserving wake-up order. */
	for (i = 0; i < port_pipe_idle; i++)
		if (port_pipe_sleeping[i] == PORT_PIPE_DEVICE)
			found = 1;
		else
			port_pipe_sleeping[i - found] = port_pipe_sleeping[i];
	if (found)
		port_pipe_mark_called(PORT_PIPE_DEVICE);
	pthread_mutex_unlock(&port_pipe_lock);
	if (found)
		pthread_cond_signal(&port_pipe_workers[PORT_PIPE_DEVICE].more);
}

/* Draws on the device thread until all draws before FIRST are done.
   It sleeps when there is no work for it. If those draws are already
   done on entry, it returns without changing the thread's state.
   Otherwise, port_pipe_work may leave a draw's rounding, fog color,
   texture mode 6 values and stipple pattern on the thread. The wait
   saves and restores the thread's rounding, fog color and mode 6 values.
   It clears the stipple pattern before returning. */
void port_pipe_wait(unsigned long first)
{
	/* Start the search one band further on each time. The device thread draws
	   only while waiting, so it has no preferred band in its cache. */
	static unsigned from;
	fenv_t own;
	unsigned int own_sse;
	DWORD own_fog;
	DWORD const (*own_push)[4] = port_pixel_push_holding();
	int own_held;
	if (port_pipe_reached(&first))
		return;
	fegetenv(&own);
	own_sse = _mm_getcsr();
	own_held = port_pixel_fog_holding(&own_fog);
	__atomic_store_n(&port_pipe_device_first, first, __ATOMIC_RELAXED);
	__atomic_store_n(&port_pipe_device_waits, 1, __ATOMIC_SEQ_CST);
	while (!port_pipe_reached(&first))
		if (!port_pipe_work(from++, port_pipe_take, &first))
			port_pipe_rest(PORT_PIPE_DEVICE, &first);
	__atomic_store_n(&port_pipe_device_waits, 0, __ATOMIC_SEQ_CST);
	/* (it may have been called for something it leaves) */
	port_pipe_call_on();
	fesetenv(&own);
	_mm_setcsr(own_sse);
	port_pixel_fog_hold(own_held, own_fog);
	port_pixel_push_hold(own_push);
	port_raster_holes_hold(NULL);
}

/* ---- a thread ---- */

static void *port_pipe_thread(void *argument)
{
	unsigned const self = (unsigned)(size_t)argument;
	/* its own first bands, the first sixteen threads' spread over all of them
	   and the others' half a step on. They stay the same, so the thread comes
	   back to the rows whose pixels and depths its processor still holds */
	unsigned const from = self % PORT_PIPE_THREADS_FLOOR * port_pipe_band_count / PORT_PIPE_THREADS_FLOOR +
		(self >= PORT_PIPE_THREADS_FLOOR ? port_pipe_band_count / (2 * PORT_PIPE_THREADS_FLOOR) : 0);
	/* the runtime's check for stack space for fault reports first of all,
	   so that a stack overflow here is reported rather than ending the run
	   with no line (HALO2_PORT_FAULT_STACK=0 skips the Linux signal stack) */
	if (port_host_fault_stack())
		__atomic_add_fetch(&port_pipe_stacks, 1, __ATOMIC_RELAXED);
	for (;;)
	{
		/* not among the threads at work: parked until it is. It holds no
		   band here; what it may have been called for is another's */
		if (self >= __atomic_load_n(&port_pipe_active, __ATOMIC_ACQUIRE))
		{
			port_pipe_call_on();
			pthread_mutex_lock(&port_pipe_lock);
			if (self >= port_pipe_active)
			{
				port_pipe_sleeps(self);
				while (self >= port_pipe_active)
					pthread_cond_wait(&port_pipe_unpark, &port_pipe_lock);
				port_pipe_wakes(self);
			}
			pthread_mutex_unlock(&port_pipe_lock);
		}
		if (!port_pipe_work(from, port_pipe_take, NULL))
			port_pipe_rest(self, NULL);
	}
	return NULL;
}

/* Starts the drawing workers, using HALO2_PORT_RASTER_THREADS or a count based on the available processors.
   Sets a lower initial active limit before starting any worker if needed. Returns 0 if none starts. */
int port_pipe_start(void)
{
	char const *asked = getenv("HALO2_PORT_RASTER_THREADS");
	int const counted = asked && *asked;
	enum port_pipe_policy const follow = port_pipe_follow();
	long const most = counted || follow != PORT_PIPE_FIXED ? PORT_PIPE_THREADS_AT_MOST : PORT_PIPE_THREADS_FLOOR;
	long wanted = counted ? strtol(asked, NULL, 10) : port_raster_threads_worth();
	unsigned made;
	wanted = wanted < 1 ? 1 : wanted > most ? most : wanted;
	port_pipe_bands_start((unsigned)wanted);
	port_pipe_spin = port_pipe_number("HALO2_PORT_RASTER_PIPE_SPIN", port_pipe_spin);
	port_pipe_take = port_pipe_number("HALO2_PORT_RASTER_PIPE_TAKE", port_pipe_take);
	/* the count at work before any thread looks at it (the test's cycle goes
	   on with a count asked for, too) */
	if (counted && follow == PORT_PIPE_AUTOMATIC)
		port_pipe_follow_value = PORT_PIPE_FIXED;
	port_pipe_floor = follow == PORT_PIPE_SHAKE ? 2 : PORT_PIPE_THREADS_FLOOR;
	if (port_pipe_follow_value != PORT_PIPE_FIXED && wanted > (long)port_pipe_floor)
		port_pipe_active = port_pipe_floor;
	for (made = 0; made <= PORT_PIPE_THREADS_AT_MOST; made++)
		pthread_cond_init(&port_pipe_workers[made].more, NULL);
	port_pipe_follow_at = port_steady_ns();
	/* The workers make plans, and two of them must not be the first to ask for these. */
	port_pixel_plan_mode();
	port_pixel_span_mode();
	port_pixel_code_mode();
	port_pixel_alike();
	for (made = 0; (long)made < wanted; made++)
	{
		struct port_pipe_worker *w = &port_pipe_workers[made];
		pthread_t thread;
		if (pthread_create(&thread, NULL, port_pipe_thread, (void *)(size_t)made) != 0)
			break;
		w->has_clock = pthread_getcpuclockid(thread, &w->clock) == 0;
		pthread_detach(thread);
	}
	if (!made)
		port_graphics_note("graphics: the host gave no thread to draw with: the game's own thread draws, which is slower");
	else if ((long)made < wanted)
		port_graphics_note("graphics: the host gave fewer threads to draw with than were asked for: drawing is slower");
	port_pipe_follow_least = port_pipe_follow_most = port_pipe_active < made ? port_pipe_active : made;
	port_pipe_threads = made;
	/* The second thread can start these workers during a blank wait.
	   Publish their counts before the game can park the spare. */
	__atomic_store_n(&port_pipe_spare, !counted && follow == PORT_PIPE_AUTOMATIC && made > 1 && made <= port_pipe_floor,
		__ATOMIC_RELEASE);
	return made != 0;
}

void port_threads_note(void)
{
	unsigned long long span;
	unsigned at_work;
	pthread_mutex_lock(&port_pipe_lock);
	span = port_pipe_follow_span_ns;
	at_work = port_pipe_active < port_pipe_threads ? port_pipe_active : port_pipe_threads;
	fprintf(stderr,
		"raster notes, threads: started %u, with the runtime's stack for faults %u, at work %u, least %u, most %u, "
		"hundredths on average %lu, looks %lu, that put more to work %lu, fewer %lu, none %lu, that found them asleep %lu, "
		"ms awake %lu, ms awake without a processor %lu, times one slept %lu, times one was called %lu\n", port_pipe_threads,
		__atomic_load_n(&port_pipe_stacks, __ATOMIC_RELAXED), at_work, port_pipe_follow_least, port_pipe_follow_most,
		span ? (unsigned long)(port_pipe_follow_count_ns * 100 / span) : 100ul * at_work, port_pipe_follow_looks,
		port_pipe_follow_grew, port_pipe_follow_shrank, port_pipe_follow_kept, port_pipe_follow_asleep,
		(unsigned long)(port_pipe_follow_awake_ns / 1000000), (unsigned long)(port_pipe_follow_waited_ns / 1000000),
		port_pipe_slept, port_pipe_called);
	pthread_mutex_unlock(&port_pipe_lock);
}
