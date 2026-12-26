/* port/runtime/game_waits.c: the time the game's thread spends in its waiting
   loops, by what the thread that does the file work had in hand.

   Every such loop gives up the processor once a turn (SwitchToThread). A wait
   is a row of these calls from one place, each soon after the one before. It
   counts from its first call to its last: what lies outside is the look at a
   flag. A turn costs four looks at a clock, and only a thread that has nothing
   to do pays them. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <sched.h>
#include <time.h>
#endif

#include "game_waits.h"
#include "monotonic.h"

/* Two calls from one place further apart than this are two waits: what lies
   between them is work, such as an update of the sounds, or a pause. */
#define PORT_WAIT_GAP_NS 1000000u
/* The file thread has nothing in hand for a moment between two pieces of one
   file. For so long the wait keeps the name it has. */
#define PORT_WORK_GAP_NS 5000000u
/* A wait of two turns that has lasted so long is one that a player may see. The
   loading screen gives up the processor once and then sleeps or draws: that is
   a wait of one turn, for the copy of its map. */
#define PORT_WAIT_LONG_US 2000u

static __thread int port_waits_mine; /* set on the game's thread */
static struct port_game_waits port_waits;
static volatile int port_work_now;   /* an enum port_file_work; the file thread writes it */

/* the wait that goes on. The game's thread alone uses it */
static struct
{
	const void *place;
	uint64_t last, last_own;
	int work;          /* what the file thread had in hand, */
	uint64_t work_seen; /* and when it was last seen with it */
	uint64_t unnamed;   /* the wait's time before the file thread came to anything */
} port_wait;

/* the same for the file thread to look at (port_game_waits_long). The stamps
   are microseconds of which only the difference counts */
static struct
{
	uint32_t begun, last;
	int turns;
	int in_turn; /* the thread has given up the processor just now */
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
	if (port_wait_shown.turns < 2)
		__atomic_store_n(&port_wait_shown.turns, port_wait_shown.turns + 1, __ATOMIC_RELAXED);
	__atomic_store_n(&port_wait_shown.in_turn, 1, __ATOMIC_RELEASE);
	sched_yield();
	work = __atomic_load_n(&port_work_now, __ATOMIC_RELAXED);
	/* (first, as Windows may take long to say it, and the next turn is near) */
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
	/* A wait for a file begins before the file thread does. That time is the
	   file's too */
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
	const uint32_t begun = __atomic_load_n(&port_wait_shown.begun, __ATOMIC_RELAXED), now = (uint32_t)(port_monotonic_ns() / 1000u);
	if (__atomic_load_n(&port_wait_shown.turns, __ATOMIC_RELAXED) < 2 || now - begun < PORT_WAIT_LONG_US)
		return 0;
	/* (between two turns it looks at its flag, for a moment) */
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
	port_wait.unnamed = 0; /* what was told does not change its name */
	*out = port_waits;
}
