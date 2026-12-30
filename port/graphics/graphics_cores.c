/* Optionally restrict the game and drawing threads to fast cores (HALO2_PORT_FAST_CORES).
   Each thread samples its core when it finishes its part of a picture.
   On Android, sample even when the restriction is off.
   Only the game thread reads the processor files, once before the
   drawing thread starts. Workers started later by either thread keep
   the original set of cores the host allows. */
#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include "graphics_core.h"
#include "graphics_cores.h"
#include "../runtime/host_settings.h"

struct port_core_report port_core_report;

#ifdef __linux__
static cpu_set_t original, fast;
static int active, sample, starts_covered;
static int check_second;

/* Write the fast CPU numbers as ranges to keep the list short on
   machines with many cores. End the list with ",..." if space runs low. */
static void list_cores(char *text, size_t room)
{
	enum { RANGE_ROOM = 16 }; /* for one more range, or for the mark of a cut list */
	size_t used = 0;
	for (int i = 0; i < CPU_SETSIZE; i++)
	{
		if (!CPU_ISSET(i, &fast))
			continue;
		int first = i;
		while (i + 1 < CPU_SETSIZE && CPU_ISSET(i + 1, &fast))
			i++;
		if (room - used < RANGE_ROOM)
		{
			strcpy(text + used, ",...");
			break;
		}
		used += snprintf(text + used, room - used, "%s%d", used ? "," : "", first);
		if (i != first)
			used += snprintf(text + used, room - used, "-%d", i);
	}
}

/* End the restriction: for this thread now, for the other one at its next check. */
static void give_up(void)
{
	if (__atomic_exchange_n(&active, 0, __ATOMIC_RELAXED))
		port_graphics_note("graphics: fast cores refused or taken away. The system will choose the cores.");
	if (port_worker_cores)
	{
		sched_setaffinity(0, sizeof(original), &original);
		port_worker_cores = NULL;
	}
}

/* Give up if the host has changed this thread's cores or the other thread has given up. */
static void port_cores_check(void)
{
	cpu_set_t actual;
	if (port_worker_cores && (!__atomic_load_n(&active, __ATOMIC_RELAXED) ||
		sched_getaffinity(0, sizeof(actual), &actual) || !CPU_EQUAL(&actual, &fast)))
		give_up();
}

/* Keep this thread to the fast cores while the switch is in force. */
static void restrict_thread(void)
{
	if (!__atomic_load_n(&active, __ATOMIC_RELAXED))
		return;
	/* The host can silently take away part of the requested set. */
	port_worker_cores = sched_setaffinity(0, sizeof(fast), &fast) == 0 ? &original : NULL;
	if (port_worker_cores)
		port_cores_check();
	else
		give_up();
}

/* Temporarily give the parent its original set of cores before it
   starts a thread. Return true if the parent needs its restriction
   restored afterward. Linux gives the child the parent's set of cores,
   even when the drawing thread is the parent.
   Device creation starts the vertical blank thread through here first.
   Standalone builds without this hook must leave the parent alone. */
int port_cores_before_create(void)
{
	__atomic_store_n(&starts_covered, 1, __ATOMIC_RELAXED);
	port_cores_check();
	if (!port_worker_cores)
		return 0;
	if (sched_setaffinity(0, sizeof(original), &original))
	{
		give_up();
		return 0;
	}
	port_worker_cores = NULL;
	return 1;
}

void port_cores_after_create(int restore)
{
	if (restore)
		restrict_thread();
}

static void choose_cores(const char *folder, int requested)
{
	int alike = 0;
	int count = sched_getaffinity(0, sizeof(original), &original) ? 0 :
		port_fast_cores(folder, &original, &fast, &alike);
	char *names = port_core_report.names;
	sample = 0;
	if (!count)
	{
		strcpy(names, "pace unknown");
		if (requested)
			port_graphics_note("graphics: fast cores unknown. The system will choose the cores.");
		return;
	}
	if (alike)
	{
		strcpy(names, "all alike");
		return;
	}
	sample = 1;
	list_cores(names, sizeof(port_core_report.names));
	if (requested && count >= 2 && count < CPU_COUNT(&original))
	{
		if (!__atomic_load_n(&starts_covered, __ATOMIC_RELAXED))
		{
			port_graphics_note("graphics: fast cores unavailable. Other threads would inherit the restriction.");
			return;
		}
		__atomic_store_n(&active, 1, __ATOMIC_RELAXED);
		restrict_thread();
	}
}

void port_cores_second(void)
{
	restrict_thread();
}

/* Check the game thread's allowed cores now and ask the drawing thread
   to check at its next picture. Android can remove some cores during a
   pause even if the next picture ends on a fast core. */
void port_cores_resumed(void)
{
	port_cores_check();
	__atomic_store_n(&check_second, 1, __ATOMIC_RELAXED);
}

void port_cores_picture(int second)
{
	if (!sample)
		return;
	if (second && __atomic_load_n(&check_second, __ATOMIC_RELAXED))
	{
		__atomic_store_n(&check_second, 0, __ATOMIC_RELAXED);
		port_cores_check();
	}
	int cpu = sched_getcpu();
	int on_fast = cpu >= 0 && cpu < CPU_SETSIZE && CPU_ISSET(cpu, &fast);
	if (port_worker_cores && (!on_fast || !__atomic_load_n(&active, __ATOMIC_RELAXED)))
		give_up();
	if (cpu >= 0 && cpu < CPU_SETSIZE)
	{
		struct port_core_count *count = second ? &port_core_report.second : &port_core_report.game;
		count->total++;
		count->fast += on_fast;
	}
}
#else
void port_cores_second(void) {}
void port_cores_picture(int second) { (void)second; }
int port_cores_before_create(void) { return 0; }
void port_cores_after_create(int restore) { (void)restore; }
#endif

void port_cores_game(void)
{
	static int started;
	if (started)
		return;
	started = 1;
	int requested = port_setting_on("HALO2_PORT_FAST_CORES");
#ifdef __linux__
#ifndef PORT_ANDROID_APP
	if (!requested)
		return;
#endif
	choose_cores("/sys/devices/system/cpu", requested);
#else
	if (requested)
		port_graphics_note("graphics: fast cores cannot be selected on this system.");
#endif
}
