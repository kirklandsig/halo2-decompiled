/* port/runtime/game_waits.c: measure how long the game thread waits in
   polling loops. Group the elapsed time by the kind of work the file
   thread is doing. Also count the CPU time these loops consume.

   Once port_host_game_waits marks the game thread, a wait starts at its
   first SwitchToThread call. Further calls from the same site belong to
   that wait while the gaps stay short.

   The file has a second job. port_game_waits_long tells the file thread
   that such a wait has become long, so that it can stop waiting for a map
   flush. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <sched.h>
#include <time.h>
#endif

#include "game_waits.h"
#include "monotonic.h"

/* A longer gap between the end of one call and the start of the next
   begins a new wait. The gap itself may include work such as a sound update. */
#define PORT_WAIT_GAP_NS 1000000u
/* Keep the last kind of file work across short gaps between pieces of a file. */
#define PORT_WORK_GAP_NS 5000000u
/* A long wait needs at least two turns and this much elapsed time.
   The loading screen can yield once before sleeping or drawing a frame. */
#define PORT_WAIT_LONG_US 2000u

static __thread int port_waits_mine; /* set on the game's thread */
static struct port_game_waits port_waits;
static volatile int port_work_now;   /* an enum port_file_work; the file thread writes it */

/* the wait that goes on. The game's thread alone uses it */
static struct
{
	const void *place;
	uint64_t last, last_own; /* when its last turn ended (at first: when it began), and the thread's processor time then */
	int work;          /* what the file thread had in hand, */
	uint64_t work_seen; /* and when it was last seen with it */
	uint64_t unnamed;   /* the wait's time still to be assigned to file work */
} port_wait;

/* The file thread reads this summary in port_game_waits_long.
   Timestamps are in microseconds. Only differences between them matter. */
static struct
{
	uint32_t begun, last;
	int turns;
	int in_turn; /* a wait turn is in progress, including the timing work after the yield */
} port_wait_shown;

static void port_show(uint32_t *stamp, uint64_t ns)
{
	__atomic_store_n(stamp, (uint32_t)(ns / 1000u), __ATOMIC_RELAXED);
}

/* the thread's processor time, 0 where the host does not count it */
static uint64_t port_own_ns(void)
{
#ifdef CLOCK_THREAD_CPUTIME_ID
	struct timespec own;
	if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &own) == 0)
		return (uint64_t)own.tv_sec * 1000000000u + (uint64_t)own.tv_nsec;
#endif
	return 0;
}

void port_wait_turn(const void *place)
{
	uint64_t now, own;
	int work;
	if (!port_waits_mine)
	{
		sched_yield();
		return;
	}
	now = port_monotonic_ns();
	if (place != port_wait.place || now - port_wait.last > PORT_WAIT_GAP_NS)
	{
		port_wait.place = place;
		port_wait.work = PORT_WORK_NONE;
		port_wait.last = port_wait.work_seen = now;
		port_wait.unnamed = 0;
		port_wait.last_own = port_own_ns();
		__atomic_store_n(&port_wait_shown.turns, 0, __ATOMIC_RELAXED);
		port_show(&port_wait_shown.begun, now);
	}

	/* The file thread only needs to distinguish one turn from two or more. */
	if (port_wait_shown.turns < 2)
		__atomic_store_n(&port_wait_shown.turns, port_wait_shown.turns + 1, __ATOMIC_RELAXED);
	__atomic_store_n(&port_wait_shown.in_turn, 1, __ATOMIC_RELEASE);
	sched_yield();
	work = __atomic_load_n(&port_work_now, __ATOMIC_RELAXED);
	/* Read CPU time before the elapsed-time clock. A slow CPU-time query
	   on Windows would otherwise count toward the gap before the next turn. */
	own = port_own_ns();
	port_waits.own_ns += own - port_wait.last_own;
	port_wait.last_own = own;
	now = port_monotonic_ns();
	if (work != PORT_WORK_NONE || now - port_wait.work_seen > PORT_WORK_GAP_NS)
	{
		port_wait.work = work;
		port_wait.work_seen = now;
	}
	port_waits.ns[port_wait.work] += now - port_wait.last;

	/* The game may start waiting before the file thread starts work.
	   Once we see the work, move the unassigned time into its category. */
	if (port_wait.work == PORT_WORK_NONE)
		port_wait.unnamed += now - port_wait.last;
	else
	{
		port_waits.ns[PORT_WORK_NONE] -= port_wait.unnamed;
		port_waits.ns[port_wait.work] += port_wait.unnamed;
		port_wait.unnamed = 0;
	}
	port_wait.last = now;
	port_show(&port_wait_shown.last, now);
	__atomic_store_n(&port_wait_shown.in_turn, 0, __ATOMIC_RELEASE);
}

int port_game_waits_long(void)
{
	const int in_turn = __atomic_load_n(&port_wait_shown.in_turn, __ATOMIC_ACQUIRE);
	const uint32_t begun = __atomic_load_n(&port_wait_shown.begun, __ATOMIC_RELAXED),
		now = (uint32_t)(port_monotonic_ns() / 1000u);
	if (__atomic_load_n(&port_wait_shown.turns, __ATOMIC_RELAXED) < 2 || now - begun < PORT_WAIT_LONG_US)
		return 0;
	/* The game thread checks its flag between turns. Count that short
	   gap as part of the wait so the file thread still sees it. */
	return in_turn || now - __atomic_load_n(&port_wait_shown.last, __ATOMIC_RELAXED) < PORT_WAIT_GAP_NS / 1000;
}

void port_work_begin(int work)
{
	if (!port_waits_mine)
		__atomic_store_n(&port_work_now, work, __ATOMIC_RELAXED);
}

void port_work_end(void)
{
	if (!port_waits_mine)
		__atomic_store_n(&port_work_now, PORT_WORK_NONE, __ATOMIC_RELAXED);
}

void PORT_HOST_CALL port_host_game_waits(struct port_game_waits *out)
{
	port_waits_mine = 1;
	port_wait.unnamed = 0; /* Keep time already reported in its original category. */
	*out = port_waits;
}
