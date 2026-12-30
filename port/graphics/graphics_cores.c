/* Optionally restrict the game and drawing threads to fast cores (HALO2_PORT_FAST_CORES).
   Each thread samples its core when it finishes its part of a picture.
   On Android, sample even when the restriction is off.
   The game thread chooses the fast cores once before the drawing
   thread starts. Workers started later by either thread keep
   the original set of cores the host allows. */
#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include "graphics_core.h"
#include "graphics_cores.h"
#include "../runtime/host_settings.h"

struct port_core_report port_core_report;

#ifdef __linux__
#include <errno.h>
#include <limits.h>
#include <stdlib.h>

static cpu_set_t original, fast;
static int active, sample, starts_covered;
static int check_second;

/* The implementer and part fields of the ARM main ID register (MIDR).
   Keep unrecognized parts distinct from missing records. A new part
   can be compared with a small core if we know both their paces. */
enum core_kind { MISSING, SMALL, BIG, UNKNOWN };

static enum core_kind core_kind(unsigned implementer, unsigned part)
{
	if (!implementer || !part)
		return MISSING;
	if (implementer == 0x41) /* Arm */
	{
		switch (part)
		{
		case 0xc05: case 0xc07:             /* Cortex-A5, A7 */
		case 0xd01: case 0xd02:             /* A32, A34 */
		case 0xd03: case 0xd04: case 0xd05: /* A53, A35, A55 */
		case 0xd46: case 0xd80:             /* A510, A520 */
			return SMALL;
		case 0xc0d: case 0xc0f: case 0xc0e: /* A12, A15, A17 */
		case 0xd07: case 0xd08: case 0xd09: /* A57, A72, A73 */
		case 0xd0a: case 0xd0b: case 0xd0d: /* A75, A76, A77 */
		case 0xd41: case 0xd47: case 0xd4d: /* A78, A710, A715 */
		case 0xd81: case 0xd87:             /* A720, A725 */
		case 0xd44: case 0xd48: case 0xd4e: /* X1, X2, X3 */
		case 0xd82: case 0xd85:             /* X4, X925 */
			return BIG;
		}
	}
	if (implementer == 0x51) /* Qualcomm Kryo 2xx, 3xx and 4xx */
	{
		switch (part)
		{
		case 0x801: case 0x803: case 0x805: /* Silver */
			return SMALL;
		case 0x800: case 0x802: case 0x804: /* Gold */
			return BIG;
		}
	}
	return UNKNOWN;
}

/* Both kernel files end each field with a newline. Reject a partial
   number even if the digits that reached us name a real part. */
static unsigned core_number(const char *text, int base, unsigned limit)
{
	text += strspn(text, " \t");
	if (*text == '-' || *text == '+')
		return UINT_MAX;
	char *end;
	errno = 0;
	unsigned long value = strtoul(text, &end, base);
	if (errno || end == text || value > limit || strcmp(end + strspn(end, " \t"), "\n"))
		return UINT_MAX;
	return (unsigned)value;
}

static void read_cpuinfo(const char *name, enum core_kind *kinds)
{
	FILE *file = fopen(name, "r");
	if (!file)
		return;
	char line[256];
	unsigned cpu = CPU_SETSIZE, implementer = 0, part = 0;
	while (fgets(line, sizeof(line), file))
	{
		if (!strchr(line, '\n'))
		{
			/* A longer line, such as the list of features, names no core. Skip the rest of it. */
			for (int c = 0; c != '\n' && c != EOF; )
				c = fgetc(file);
			continue;
		}
		char *colon = strchr(line, ':');
		if (!colon)
		{
			cpu = CPU_SETSIZE;
			continue;
		}
		/* A tab or spaces may separate the field name from the colon. */
		char *end = colon;
		while (end > line && (end[-1] == ' ' || end[-1] == '\t'))
			end--;
		*end = 0;
		const char *value = colon + 1;
		if (!strcmp(line, "processor"))
		{
			cpu = core_number(value, 10, CPU_SETSIZE - 1);
			implementer = part = 0;
		}
		else if (cpu < CPU_SETSIZE)
		{
			if (!strcmp(line, "CPU implementer"))
				implementer = core_number(value, 16, 0xff);
			else if (!strcmp(line, "CPU part"))
				part = core_number(value, 16, 0xfff);
			else
				continue;
			if (implementer <= 0xff && part <= 0xfff)
				kinds[cpu] = core_kind(implementer, part);
		}
	}
	fclose(file);
}

static enum core_kind read_midr(const char *folder, int cpu)
{
	char name[512], line[64];
	int length = snprintf(name, sizeof(name), "%s/cpu%d/regs/identification/midr_el1", folder, cpu);
	if (length < 0 || (size_t)length >= sizeof(name))
		return MISSING;
	FILE *file = fopen(name, "r");
	if (!file)
		return MISSING;
	unsigned midr = fgets(line, sizeof(line), file) ? core_number(line, 16, UINT_MAX) : UINT_MAX;
	fclose(file);
	return midr == UINT_MAX ? MISSING : core_kind(midr >> 24, (midr >> 4) & 0xfff);
}

/* Older phones may list only awake CPUs in cpuinfo. Fill the gaps
   individually. Never count an absent CPU as a new, fast model. */
static int mixed_kinds(const char *folder, const char *cpuinfo, const cpu_set_t *allowed,
	cpu_set_t *small, cpu_set_t *unknown)
{
	enum core_kind kinds[CPU_SETSIZE] = {MISSING};
	read_cpuinfo(cpuinfo, kinds);
	CPU_ZERO(small);
	CPU_ZERO(unknown);
	for (int i = 0; i < CPU_SETSIZE; i++)
	{
		if (!CPU_ISSET(i, allowed))
			continue;
		enum core_kind kind = kinds[i];
		if (kind == MISSING)
			kind = read_midr(folder, i);
		if (kind == MISSING)
			return 0;
		if (kind == SMALL)
			CPU_SET(i, small);
		if (kind == UNKNOWN)
			CPU_SET(i, unknown);
	}
	return CPU_COUNT(small) && !CPU_EQUAL(small, allowed);
}

/* Treat an unfamiliar part as fast only if it matches or beats every
   small core on the same measure. */
static int unknown_keep_up(const cpu_set_t *small, const cpu_set_t *unknown, const long *pace)
{
	long fastest_small = 0, slowest_unknown = LONG_MAX;
	for (int i = 0; i < CPU_SETSIZE; i++)
	{
		if (CPU_ISSET(i, small) && pace[i] > fastest_small)
			fastest_small = pace[i];
		if (CPU_ISSET(i, unknown) && pace[i] < slowest_unknown)
			slowest_unknown = pace[i];
	}
	return slowest_unknown >= fastest_small;
}

/* Choose by kind without reading any paces when both groups are known.
   Otherwise use one complete set of readings for the comparison and
   the half-pace rule. Return NULL if neither gives an answer. */
static const char *port_fast_cores(const char *folder, const char *cpuinfo, const cpu_set_t *allowed,
	cpu_set_t *selected, int *alike)
{
	cpu_set_t small, unknown;
	int mixed = mixed_kinds(folder, cpuinfo, allowed, &small, &unknown);
	int compare = mixed && CPU_COUNT(&unknown);
	long pace[CPU_SETSIZE] = {0};
	const char *method = NULL;
	*alike = 0;
	CPU_ZERO(selected);
	if (!mixed || compare)
	{
		if (port_read_paces(folder, allowed, "cpu_capacity", pace))
			method = "capacity";
		else if (port_read_paces(folder, allowed, "cpufreq/cpuinfo_max_freq", pace))
			method = "clock";
		else
			return NULL;
	}
	if (mixed && (!compare || unknown_keep_up(&small, &unknown, pace)))
	{
		CPU_XOR(selected, allowed, &small);
		return "kind";
	}

	long cutoff = port_fast_cutoff(pace, CPU_SETSIZE);
	long first = 0;
	*alike = 1;
	for (int i = 0; i < CPU_SETSIZE; i++)
	{
		if (!CPU_ISSET(i, allowed))
			continue;
		if (!first)
			first = pace[i];
		if (pace[i] != first)
			*alike = 0;
		if (pace[i] >= cutoff)
			CPU_SET(i, selected);
	}
	return method;
}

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

/* Android accepts only CPU numbers or fixed phrases after "Fast cores".
   Give the method its own graphics line, followed by the picture counts
   that the bridge appends. Both lines survive saving and sharing. */
static void describe_cores(const char *method, int alike)
{
	char *names = port_core_report.names;
	if (!method)
	{
		strcpy(names, "pace unknown");
		return;
	}
	const char prefix[] = "\ngraphics: fast cores by ";
	if (alike)
		strcpy(names, "all alike");
	else
		list_cores(names, sizeof(port_core_report.names) - strlen(prefix) - strlen(method));
	strcat(names, prefix);
	strcat(names, method);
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

static void choose_cores(const char *folder, const char *cpuinfo, int requested)
{
	int alike = 0;
	const char *method = sched_getaffinity(0, sizeof(original), &original) ? NULL :
		port_fast_cores(folder, cpuinfo, &original, &fast, &alike);
	describe_cores(method, alike);
	sample = 0;
	if (!method)
	{
		if (requested)
			port_graphics_note("graphics: fast cores unknown. The system will choose the cores.");
		return;
	}
	if (alike)
		return;
	sample = 1;
	int count = CPU_COUNT(&fast);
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
	choose_cores("/sys/devices/system/cpu", "/proc/cpuinfo", requested);
#else
	if (requested)
		port_graphics_note("graphics: fast cores cannot be selected on this system.");
#endif
}
