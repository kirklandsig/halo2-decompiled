/* Test fast-core selection in graphics_threads.c and core restriction and
   counting in graphics_cores.c. port/graphics/alone_tests.py builds this on
   Linux. Read made-up sysfs trees, then use the real allowed CPU numbers for
   two picture threads. No machine needs to have cores of different speeds. */
#include "../graphics_threads.c"
/* Refuse a request without depending on the host's permissions. */
static int refuse;
static int set_cores(pid_t id, size_t size, const cpu_set_t *set)
{
	return refuse ? -1 : sched_setaffinity(id, size, set);
}

#define sched_setaffinity set_cores
#include "../graphics_cores.c"
#undef sched_setaffinity
#include <assert.h>
#include <errno.h>
#include <sys/stat.h>
#define TEST_NAME "cores"
#include "host_test.h"

int port_host_fault_stack(void) { return 0; }

static int notes;
void port_graphics_note(const char *message)
{
	puts(message);
	notes++;
}

static char folder[] = "build/cores-XXXXXX";

enum pace_file { CPU_CAPACITY, CPUINFO_MAX_FREQ };

/* Build the path, creating its parent folders only for a write. */
static void pace_path(char *name, size_t size, int cpu, enum pace_file which, int create)
{
	snprintf(name, size, "%s/cpu%d", folder, cpu);
	if (create)
		assert(!mkdir(name, 0700) || errno == EEXIST);
	if (which == CPUINFO_MAX_FREQ)
	{
		strcat(name, "/cpufreq");
		if (create)
			assert(!mkdir(name, 0700) || errno == EEXIST);
		strcat(name, "/cpuinfo_max_freq");
	}
	else
		strcat(name, "/cpu_capacity");
}

static void write_pace(int cpu, enum pace_file which, long value)
{
	char name[128];
	pace_path(name, sizeof(name), cpu, which, 1);
	FILE *file = fopen(name, "w");
	assert(file);
	fprintf(file, "%ld\n", value);
	assert(!fclose(file));
}

static void remove_pace(int cpu, enum pace_file which)
{
	char name[128];
	pace_path(name, sizeof(name), cpu, which, 0);
	assert(!unlink(name));
	*strrchr(name, '/') = 0;
	if (which == CPUINFO_MAX_FREQ)
	{
		assert(!rmdir(name));
		*strrchr(name, '/') = 0;
	}
	rmdir(name); /* The other file may still be there. */
}

static void layouts(void)
{
	cpu_set_t allowed, found;
	int alike;
	CPU_ZERO(&allowed);
	for (int i = 0; i < 8; i++)
		CPU_SET(i, &allowed);
	test_check("no files give no estimate", !port_fast_cores(folder, &allowed, &found, &alike));
	for (int i = 0; i < 8; i++)
		write_pace(i, CPUINFO_MAX_FREQ, i < 4 ? 499999 : i == 7 ? 1000000 : 500000);
	write_pace(0, CPU_CAPACITY, 1024);
	test_check("four and four by frequency including exactly half, despite one capacity",
		port_fast_cores(folder, &allowed, &found, &alike) == 4 && CPU_ISSET(4, &found) && !CPU_ISSET(0, &found));
	for (int i = 0; i < 8; i++)
		write_pace(i, CPU_CAPACITY, i < 6 ? 512 : 1025);
	test_check("six slow and two fast by capacity, rounding half up",
		port_fast_cores(folder, &allowed, &found, &alike) == 2 && !alike && CPU_ISSET(6, &found) && CPU_ISSET(7, &found));
	CPU_CLR(6, &allowed);
	CPU_CLR(2, &allowed);
	test_check("holes leave the last CPU numbered seven",
		port_fast_cores(folder, &allowed, &found, &alike) == 1 && CPU_ISSET(7, &found));
	write_pace(7, CPU_CAPACITY, 512);
	test_check("all alike", port_fast_cores(folder, &allowed, &found, &alike) == 6 && alike && CPU_EQUAL(&found, &allowed));
	for (int i = 0; i < 8; i++)
	{
		remove_pace(i, CPU_CAPACITY);
		remove_pace(i, CPUINFO_MAX_FREQ);
	}
}

static int allowed_now(const cpu_set_t *expected)
{
	cpu_set_t now;
	return !sched_getaffinity(0, sizeof(now), &now) && CPU_EQUAL(&now, expected);
}

static void *check_worker(void *argument)
{
	return allowed_now(&original) ? argument : NULL;
}

/* Start a thread and return the result of pthread_create.
   Call port_cores_before_create and port_cores_after_create around
   pthread_create so the child inherits the original set of cores.
   With TEST_LINK_START, the linked thread starter makes those calls. */
static int start(pthread_t *thread, void *(*run)(void *), void *arg)
{
#ifndef TEST_LINK_START
	int restore = port_cores_before_create();
#endif
	int error = pthread_create(thread, NULL, run, arg);
#ifndef TEST_LINK_START
	port_cores_after_create(restore);
#endif
	return error;
}

static void worker(const char *kind)
{
	pthread_t thread;
	void *result;
	assert(!start(&thread, check_worker, &thread));
	assert(!pthread_join(thread, &result));
	test_check(kind, result == &thread && allowed_now(&fast));
}

static void *draw(void *unused)
{
	assert(allowed_now(&original));
	port_cores_second();
	test_check("drawing thread on the two fast cores", allowed_now(&fast));
	worker("a drawing worker gets all the cores");
	port_cores_picture(1);
	return unused;
}

/* Give the first two allowed CPUs the higher capacity. Return the number of the second one. */
static int prepare_pair(const cpu_set_t *all, cpu_set_t *pair)
{
	choose_cores(folder, 0);
	test_check("missing readings are reported", !strcmp(port_core_report.names, "pace unknown"));
	int last = 0;
	CPU_ZERO(pair);
	for (int i = 0; i < CPU_SETSIZE; i++)
		if (CPU_ISSET(i, all))
		{
			if (CPU_COUNT(pair) < 2)
			{
				CPU_SET(i, pair);
				last = i;
			}
			write_pace(i, CPU_CAPACITY, CPU_ISSET(i, pair) ? 1024 : 256);
		}
	return last;
}

static void off_and_refused(const cpu_set_t *all)
{
	pthread_t thread;
	/* Start one thread before enabling the restriction, like the vertical blank thread at
	   device creation, so port_cores_before_create sets starts_covered. */
	assert(!start(&thread, check_worker, NULL));
	assert(!pthread_join(thread, NULL));
	choose_cores(folder, 0);
	test_check("off keeps all cores", allowed_now(all) && !active);
	refuse = 1;
	choose_cores(folder, 1);
	port_cores_second();
	test_check("refusal leaves both threads free and reports once", !active && notes == 1 && allowed_now(all));
	refuse = notes = 0;
}

static void workers_and_pictures(const cpu_set_t *all, const cpu_set_t *pair)
{
	pthread_t thread;
	choose_cores(folder, 1);
	test_check("the game's thread on the two fast cores",
		allowed_now(pair) && active && port_raster_processors() == CPU_COUNT(all));
	worker("a sound thread gets all the cores");
	worker("a file reader gets all the cores");
	worker("a network thread gets all the cores");
	assert(!start(&thread, draw, NULL));
	port_cores_picture(0);
	assert(!pthread_join(thread, NULL));
	port_cores_picture(0);
	test_check("the game ends two pictures, the drawing thread one",
		port_core_report.game.total == 2 && port_core_report.game.fast == 2 &&
		port_core_report.second.total == 1 && port_core_report.second.fast == 1);
}

static void loss_and_resume(const cpu_set_t *all, const cpu_set_t *pair, int last)
{
	/* Simulate a background restriction that leaves no fast core. */
	cpu_set_t slow;
	CPU_XOR(&slow, all, pair);
	assert(!sched_setaffinity(0, sizeof(slow), &slow));
	port_cores_picture(0);
	port_cores_picture(0);
	test_check("loss releases the game, with one warning", !active && notes == 1 && allowed_now(all));
	notes = 0;
	choose_cores(folder, 1);
	cpu_set_t one;
	CPU_ZERO(&one);
	CPU_SET(last, &one);
	assert(!sched_setaffinity(0, sizeof(one), &one));
	port_cores_resumed();
	test_check("resume detects a lost core even on a fast CPU", !active && notes == 1 && allowed_now(all));
}

static void one_fast_then_all_alike(const cpu_set_t *all, int last)
{
	write_pace(last, CPU_CAPACITY, 256);
	choose_cores(folder, 1);
	test_check("one fast core is too few", !active && allowed_now(all));
	for (int i = 0; i < CPU_SETSIZE; i++)
		if (CPU_ISSET(i, all))
			write_pace(i, CPU_CAPACITY, 256);
	choose_cores(folder, 1);
	test_check("all alike leaves the choice to the host", !active && allowed_now(all) &&
		!strcmp(port_core_report.names, "all alike"));
	for (int i = 0; i < CPU_SETSIZE; i++)
		if (CPU_ISSET(i, all))
			remove_pace(i, CPU_CAPACITY);
}

static void real_threads(void)
{
	cpu_set_t all, pair;
	assert(!sched_getaffinity(0, sizeof(all), &all));
	if (CPU_COUNT(&all) < 3)
	{
		puts("SKIP testing affinity needs three allowed CPUs");
		return;
	}
	int last = prepare_pair(&all, &pair);
	off_and_refused(&all);
	workers_and_pictures(&all, &pair);
	loss_and_resume(&all, &pair, last);
	one_fast_then_all_alike(&all, last);
}

int main(void)
{
	assert(mkdtemp(folder));
	layouts();
	real_threads();
	assert(!rmdir(folder));
	return test_done();
}
