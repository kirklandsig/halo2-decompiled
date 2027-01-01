/* Test worker counts in graphics_threads.c and fast-core selection,
   restriction and reporting in graphics_cores.c. Read made-up cpuinfo
   and sysfs files, then test two picture threads if at least three CPUs are allowed.
   port/graphics/alone_tests.py builds this on Linux. */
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

static char cpuinfo[128];

/* Each digit names one CPU of the made-up phone. */
static cpu_set_t cpu_list(const char *digits)
{
	cpu_set_t set;
	CPU_ZERO(&set);
	for (; *digits; digits++)
		CPU_SET(*digits - '0', &set);
	return set;
}

static void check_layout(const char *what, const char *allowed, const char *expected, const char *method, int alike)
{
	cpu_set_t all = cpu_list(allowed), want = cpu_list(expected), found;
	int equal;
	const char *by = port_fast_cores(folder, cpuinfo, &all, &found, &equal);
	int same_method = method ? by && !strcmp(by, method) : !by;
	test_check(what, CPU_EQUAL(&found, &want) && equal == alike && same_method);
}

/* The list of features is longer than the reader's line and has a colon late in it, which starts no field. */
static void write_cpuinfo(int count, int small, unsigned little, unsigned big)
{
	FILE *file = fopen(cpuinfo, "w");
	assert(file);
	for (int i = 0; i < count; i++)
		fprintf(file, "processor\t: %d\nFeatures\t: %0300d fp:asimd\nCPU implementer\t: 0x41\n"
			"CPU architecture: 8\nCPU part  : 0x%03x\nCPU revision\t: 1\n\n", i, 0, i < small ? little : big);
	assert(!fclose(file));
}

static void write_paces(enum pace_file which, int small, long lower, long upper)
{
	for (int i = 0; i < 8; i++)
		write_pace(i, which, i < small ? lower : upper);
}

static void remove_paces(enum pace_file which)
{
	for (int i = 0; i < 8; i++)
		remove_pace(i, which);
}

static void helio_g85(void)
{
	cpu_set_t all = cpu_list("01234567");
	write_cpuinfo(8, 6, 0xd05, 0xd0a);
	check_layout("G85 without either pace file", "01234567", "67", "kind", 0);
	write_paces(CPUINFO_MAX_FREQ, 6, 1800000, 2000000);
	check_layout("G85 at 1.8 and 2.0 GHz", "01234567", "67", "kind", 0);
	test_check("without capacities workers use the processor count", !port_raster_capacity_count(folder, &all));
	for (int percent = 45; percent <= 55; percent += 5)
	{
		char title[96];
		write_paces(CPU_CAPACITY, 6, percent * 10, 1000);
		snprintf(title, sizeof(title), "G85 at %d%% capacity keeps both A75s", percent);
		check_layout(title, "01234567", "67", "kind", 0);
		snprintf(title, sizeof(title), "G85 at %d%% capacity still counts workers by capacity", percent);
		test_check(title, port_raster_capacity_count(folder, &all) == (percent < 50 ? 2 : 8));
	}
	check_layout("holes leave the last A75 numbered seven", "013457", "7", "kind", 0);
	check_layout("only A55s allowed", "02345", "02345", "capacity", 1);
	remove_paces(CPU_CAPACITY);
	remove_paces(CPUINFO_MAX_FREQ);
	assert(!unlink(cpuinfo));
}

static void clusters(void)
{
	static const unsigned parts[] = {0xc05, 0xc07, 0xd01, 0xd02, 0xd04, 0xd03, 0xd05, 0xd46, 0xd80, 0xd81};
	FILE *file = fopen(cpuinfo, "w");
	assert(file);
	for (unsigned i = 0; i < sizeof(parts) / sizeof(parts[0]); i++)
		fprintf(file, "processor : %u\nCPU implementer : 0x41\nCPU part : 0x%x\n", i, parts[i]);
	assert(!fclose(file));
	check_layout("nine kinds of small Cortex cores and an A720", "0123456789", "9", "kind", 0);

	file = fopen(cpuinfo, "w");
	assert(file);
	for (int i = 0; i < 6; i++)
		fprintf(file, "processor : %d\nCPU implementer : 0x51\nCPU part : 0x%x\n", i, 0x800u + i);
	assert(!fclose(file));
	check_layout("Kryo Gold and Silver with alternating CPU numbers", "012345", "024", "kind", 0);

	write_cpuinfo(7, 4, 0xd46, 0xd47);
	file = fopen(cpuinfo, "a");
	assert(file);
	fputs("processor : 7\nCPU part : 0xd48\nCPU implementer : 0x41\n", file);
	assert(!fclose(file));
	write_paces(CPU_CAPACITY, 4, 350, 495);
	write_pace(7, CPU_CAPACITY, 1024);
	check_layout("three A710s stay with the X2 even below half its pace", "01234567", "4567", "kind", 0);
	remove_paces(CPU_CAPACITY);
	write_cpuinfo(8, 4, 0xd03, 0xd08);
	check_layout("four A53s and four A72s", "01234567", "4567", "kind", 0);
	write_cpuinfo(8, 8, 0xd05, 0);
	write_paces(CPUINFO_MAX_FREQ, 4, 900000, 2000000);
	check_layout("eight A55s at two clocks", "01234567", "4567", "clock", 0);
	write_paces(CPUINFO_MAX_FREQ, 8, 1800000, 0);
	check_layout("eight A55s at one clock", "01234567", "01234567", "clock", 1);
	remove_paces(CPUINFO_MAX_FREQ);
	assert(!unlink(cpuinfo));
}

static void unfamiliar_parts(void)
{
	write_paces(CPUINFO_MAX_FREQ, 8, 1800000, 0);
	write_cpuinfo(8, 4, 0xd05, 0xeee);
	check_layout("new part matches the small cores", "01234567", "4567", "kind", 0);
	write_pace(6, CPUINFO_MAX_FREQ, 1799999);
	check_layout("one new part is slower, use the clock rule", "01234567", "01234567", "clock", 0);
	write_paces(CPU_CAPACITY, 4, 600, 900);
	check_layout("compare the new part by capacity first", "01234567", "4567", "kind", 0);
	remove_paces(CPU_CAPACITY);
	remove_paces(CPUINFO_MAX_FREQ);
	check_layout("new part without a pace", "01234567", "", NULL, 0);
	write_cpuinfo(1, 0, 0, 0xd0a);
	FILE *file = fopen(cpuinfo, "a");
	assert(file);
	fputs("processor : 1\nCPU implementer : 0x48\nCPU part : 0xd01\n", file);
	assert(!fclose(file));
	check_layout("another maker's part 0xd01 is not an A32", "01", "", NULL, 0);
	assert(!unlink(cpuinfo));
}

static void missing_kinds(void)
{
	/* Only the first seven are awake. CPU 7's register includes
	   variant and revision bits that must not change the part. */
	write_cpuinfo(7, 6, 0xd05, 0xd0a);
	write_paces(CPUINFO_MAX_FREQ, 6, 1800000, 2000000);
	check_layout("incomplete cpuinfo falls back to clocks", "01234567", "01234567", "clock", 0);
	check_layout("missing CPU outside the allowed set", "0123456", "6", "kind", 0);
	char name[128];
	snprintf(name, sizeof(name), "%s/cpu7/regs", folder);
	assert(!mkdir(name, 0700));
	strcat(name, "/identification");
	assert(!mkdir(name, 0700));
	strcat(name, "/midr_el1");
	FILE *file = fopen(name, "w");
	assert(file);
	fputs("0x00000000412fd0a3\n", file);
	assert(!fclose(file));
	check_layout("MIDR supplies the sleeping A75", "01234567", "67", "kind", 0);
	file = fopen(name, "w");
	assert(file);
	fputs("0x00000000412fd0a", file);
	assert(!fclose(file));
	check_layout("MIDR cut short", "01234567", "01234567", "clock", 0);
	assert(!unlink(name));
	*strrchr(name, '/') = 0;
	assert(!rmdir(name));
	*strrchr(name, '/') = 0;
	assert(!rmdir(name));

	file = fopen(cpuinfo, "a");
	assert(file);
	fputs("processor : 7\nCPU implementer : 0x41\nCPU part : 0xd0", file);
	assert(!fclose(file));
	check_layout("cpuinfo cut in the last part", "01234567", "01234567", "clock", 0);
	remove_paces(CPUINFO_MAX_FREQ);
	assert(!unlink(cpuinfo));
}

static void pc(void)
{
	check_layout("no files give no estimate", "01234567", "", NULL, 0);
	FILE *file = fopen(cpuinfo, "w");
	assert(file);
	for (int i = 0; i < 8; i++)
		fprintf(file, "processor : %d\nvendor_id : GenuineIntel\ncpu family : 6\nmodel : 85\n\n", i);
	assert(!fclose(file));
	for (int i = 0; i < 8; i++)
		write_pace(i, CPUINFO_MAX_FREQ, i < 4 ? 499999 : i == 7 ? 1000000 : 500000);
	write_pace(0, CPU_CAPACITY, 1024);
	check_layout("x86 at exactly half the clock despite one capacity", "01234567", "4567", "clock", 0);
	write_paces(CPU_CAPACITY, 6, 512, 1025);
	check_layout("six slow and two fast by capacity, rounding half up", "01234567", "67", "capacity", 0);
	check_layout("holes in the allowed set by capacity", "013457", "7", "capacity", 0);
	write_pace(7, CPU_CAPACITY, 512);
	check_layout("all allowed cores alike", "013457", "013457", "capacity", 1);
	remove_paces(CPU_CAPACITY);
	remove_paces(CPUINFO_MAX_FREQ);
	assert(!unlink(cpuinfo));
}

static void report_lines(void)
{
	fast = cpu_list("67");
	describe_cores("kind", 0);
	test_check("the G85 report names both A75s and the method",
		!strcmp(port_core_report.names, "6-7\ngraphics: fast cores by kind"));
	fast = cpu_list("245");
	describe_cores("clock", 0);
	test_check("the report preserves holes and names the clock",
		!strcmp(port_core_report.names, "2,4-5\ngraphics: fast cores by clock"));
	CPU_ZERO(&fast);
	for (int i = 0; i < CPU_SETSIZE; i += 2)
		CPU_SET(i, &fast);
	describe_cores("capacity", 0);
	test_check("a long list still gives the method",
		strstr(port_core_report.names, ",...\ngraphics: fast cores by capacity") != NULL);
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
	choose_cores(folder, cpuinfo, 0);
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
	choose_cores(folder, cpuinfo, 0);
	test_check("off keeps all cores", allowed_now(all) && !active);
	refuse = 1;
	choose_cores(folder, cpuinfo, 1);
	port_cores_second();
	test_check("refusal leaves both threads free and reports once", !active && notes == 1 && allowed_now(all));
	refuse = notes = 0;
}

static void workers_and_pictures(const cpu_set_t *all, const cpu_set_t *pair)
{
	pthread_t thread;
	choose_cores(folder, cpuinfo, 1);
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
	choose_cores(folder, cpuinfo, 1);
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
	choose_cores(folder, cpuinfo, 1);
	test_check("one fast core is too few", !active && allowed_now(all));
	for (int i = 0; i < CPU_SETSIZE; i++)
		if (CPU_ISSET(i, all))
			write_pace(i, CPU_CAPACITY, 256);
	choose_cores(folder, cpuinfo, 1);
	test_check("all alike leaves the choice to the host", !active && allowed_now(all) &&
		!strcmp(port_core_report.names, "all alike\ngraphics: fast cores by capacity"));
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
	snprintf(cpuinfo, sizeof(cpuinfo), "%s/cpuinfo", folder);
	helio_g85();
	clusters();
	unfamiliar_parts();
	missing_kinds();
	pc();
	report_lines();
	real_threads();
	assert(!rmdir(folder));
	return test_done();
}
