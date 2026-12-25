/* An ordinary PIE, deliberately linked without the game. */
#define _GNU_SOURCE
#include "app.h"
#include <dirent.h>
#include <dlfcn.h>
#include <pthread.h>
#include <malloc.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#define CHECK(test) do { if (!(test)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); exit(1); } } while (0)
#define GET(name) __typeof__(&name) name = dlsym(lib, #name); CHECK(name)

static volatile sig_atomic_t calls;
static void host_signal(int number, siginfo_t *info, void *context)
{
	(void)context;
	/* A real fault must not start a loop on the same instruction. */
	if (info->si_code > 0)
		_Exit(128 + number);
	calls += number != 0;
}

static void *host_thread(void *block)
{
	char own;
	CHECK((uintptr_t)&own > UINT32_MAX);
	CHECK(!strcmp(block, "host"));
	free(block);
	return NULL;
}

/* Inspect the actual mappings too: a counter alone could miss one
   that never made the list in the first place. */
static unsigned low_maps(void)
{
	FILE *maps = fopen("/proc/self/maps", "r");
	char line[1024], mode[8];
	unsigned long lo, hi;
	unsigned count = 0;
	CHECK(maps);
	while (fgets(line, sizeof(line), maps))
	{
		CHECK(sscanf(line, "%lx-%lx %7s", &lo, &hi, mode) == 3);
		CHECK(!strstr(mode, "wx"));
		if (lo <= UINT32_MAX)
			count++;
	}
	fclose(maps);
	return count;
}

static int descriptors(void)
{
	DIR *dir = opendir("/proc/self/fd");
	int n = 0;
	CHECK(dir);
	while (readdir(dir))
		n++;
	closedir(dir);
	return n;
}

/* A range like the one that Android's Java runtime keeps for its large
   objects, from start to the end of the game's place and beyond it, around
   the page that this test holds there. A file's name stands in for the
   name that Android gives the memory. */
#define PLACE_END 0x84000000ul
#define RANGE_TAIL (PLACE_END + 16384)
static unsigned char *java_range(uintptr_t start)
{
	int file = memfd_create("dalvik-free list large object space", MFD_CLOEXEC);
	const int mode = PROT_READ | PROT_WRITE, flags = MAP_PRIVATE | MAP_FIXED_NOREPLACE;
	CHECK(file >= 0 && !ftruncate(file, PLACE_END - start));
	unsigned char *range = mmap((void *)start, PLACE_END - start, mode, flags, file, 0);
	CHECK(range == (void *)start);
	CHECK(mmap((void *)RANGE_TAIL, 16384, mode, flags, file, 0) == (void *)RANGE_TAIL);
	close(file);
	*range = 42;
	return range;
}

/* The game starts inside such a range, twice, and leaves it whole and
   empty. It keeps away from pages in use and from the range's beginning. */
static void check_java_range(void *lib, const struct port_setting_pair *settings, size_t count)
{
	static const struct { uintptr_t start, used; int runs; } cases[] = {
		{0x78000000, 0x81000000, 0}, {0x7e000000, 0, 0}, {0x78000000, 0, 2}
	};
	GET(port_start);
	GET(port_status);
	GET(port_stop);
	for (unsigned i = 0; i < sizeof(cases) / sizeof(*cases); i++)
	{
		unsigned char *range = java_range(cases[i].start), *used = (unsigned char *)cases[i].used;
		if (used)
			*used = 43;
		for (int run = 0; run < (cases[i].runs ? cases[i].runs : 1); run++)
		{
			/* QEMU cannot restore anonymous mapping names with prctl. */
			if (run)
			{
				CHECK(!munmap(range, PLACE_END - cases[i].start) && !munmap((void *)RANGE_TAIL, 16384));
				range = java_range(cases[i].start);
			}
			CHECK(!port_start(settings, count));
			while (port_status().state != PORT_ENDED && port_status().frames < 2)
				usleep(20000);
			CHECK((port_status().state != PORT_ENDED) == (cases[i].runs > 0));
			CHECK(!port_stop());
			CHECK(port_status().result == (cases[i].runs ? 0 : 2) && !port_status().mappings);
			CHECK(*range == 42 && (!used || *used == 43));
			for (uintptr_t at = 0x80060000; at < PLACE_END; at += 16384)
				CHECK(at == cases[i].used || !*(unsigned *)at);
			*(unsigned *)0x83000000 = 1;
		}
		CHECK(!munmap(range, PLACE_END - cases[i].start) && !munmap((void *)RANGE_TAIL, 16384));
	}
	puts("PASS the game's place borrowed from a Java range and given back, twice");
}

int main(int argc, char **argv)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	int signals[] = {SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT, SIGTERM, SIGINT, SIGHUP, SIGPIPE};
	struct sigaction host = {.sa_sigaction = host_signal, .sa_flags = SA_SIGINFO}, now;
	sigemptyset(&host.sa_mask);
	for (unsigned i = 0; i < sizeof(signals) / sizeof(*signals); i++)
		CHECK(!sigaction(signals[i], &host, NULL));
	CHECK(argc >= 3);
	void *allocation = dlsym(RTLD_DEFAULT, "malloc"), *release = dlsym(RTLD_DEFAULT, "free");
	void *creation = dlsym(RTLD_DEFAULT, "pthread_create");
	CHECK(allocation && release && creation);
	CHECK(!setenv("HALO2_PORT_ROOT", "host only", 1));
	char *before = strdup("host");
	/* The host's break can itself be low on 16 KB qemu. */
	CHECK(before);
	int high = (uintptr_t)before > UINT32_MAX;
	/* A trim of the host heap can remove a mapping of its own
	   between the counts below. Keep those pages for this test. */
	if (!high)
		CHECK(mallopt(M_TRIM_THRESHOLD, -1));
	unsigned *held = mmap((void *)0x200000, 16384, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	CHECK(held == (void *)0x200000);
	*held = 0x12345678;
	/* The two starting addresses seen for a 1 GB Java heap. Hold code
	   and scattered pages too, including the image's first choice. */
	int moved = 0;
	for (int i = 2; i < argc; i++)
		if (!strcmp(argv[i], "HALO2_PORT_TEST_OCCUPY=1"))
			moved = 1;
	uintptr_t heap = moved ? 0x02000000 : 0x12c00000;
	CHECK(mmap((void *)heap, 0x40000000, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0) == (void *)heap);
	CHECK(mmap((void *)0x6f000000, 0x6000000, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0) == (void *)0x6f000000);
	unsigned *other = mmap((void *)0x84000000, 16384, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	CHECK(other == (void *)0x84000000);
	CHECK(mmap((void *)0x8c000000, 16384, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0) == (void *)0x8c000000);
	/* In one layout no upper gap is wide enough for the image. */
	if (moved)
		for (uintptr_t at = 0x88000000; at <= 0xfc000000; at += 0x4000000)
			if (at != 0x8c000000)
				CHECK(mmap((void *)at, 16384, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0) == (void *)at);
	printf("PASS reserved Java heap at %#lx, code and scattered pages before dlopen\n", heap);
	*other = 17;
	unsigned initial = low_maps();
	int files = descriptors();
	void *lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
	if (!lib)
		fprintf(stderr, "%s\n", dlerror());
	CHECK(lib);
	GET(port_start);
	GET(port_status);
	GET(port_pause);
	GET(port_resume);
	GET(port_stop);
	GET(port_last);
	CHECK(port_status().state == PORT_IDLE);
	struct port_setting_pair settings[argc];
	const char *frame = NULL, *sound = NULL;
	int frames = 0;
	for (int i = 2; i < argc; i++)
	{
		char *eq = strchr(argv[i], '=');
		CHECK(eq);
		*eq = 0;
		settings[i - 2] = (struct port_setting_pair){argv[i], eq + 1};
		if (!strcmp(argv[i], "HALO2_PORT_FRAME_FILE"))
			frame = eq + 1;
		if (!strcmp(argv[i], "HALO2_PORT_SOUND_WAV"))
			sound = eq + 1;
		if (!strcmp(argv[i], "TEST_FRAMES"))
			frames = atoi(eq + 1);
	}
	CHECK(!port_start(settings, argc - 2));
	char log[4096];
	struct port_progress p;
	do
	{
		usleep(50000);
		p = port_status();
		port_last(log, sizeof(log));
		CHECK(p.state != PORT_ENDED);
	} while (frames ? p.frames < (unsigned)frames : p.frames < 150 || !strstr(log, "mainmenu.map"));
	CHECK(low_maps() > initial && p.stacks > 1 && p.mappings > 1);
	CHECK(allocation == dlsym(RTLD_DEFAULT, "malloc") && release == dlsym(RTLD_DEFAULT, "free"));
	CHECK(creation == dlsym(RTLD_DEFAULT, "pthread_create"));
	CHECK(!strcmp(getenv("HALO2_PORT_ROOT"), "host only"));
	CHECK(!port_pause());
	p = port_status();
	CHECK(p.state == PORT_PAUSED);
	struct stat picture, audio, after;
	if (frame)
		CHECK(!stat(frame, &picture) && picture.st_size > 54);
	if (sound)
		CHECK(!stat(sound, &audio) && audio.st_size > 44);
	usleep(400000);
	if (frame)
		CHECK(!stat(frame, &after) && !memcmp(&picture.st_mtim, &after.st_mtim, sizeof(after.st_mtim)));
	if (sound)
	{
		CHECK(!stat(sound, &after) && audio.st_size == after.st_size);
		puts("PASS sound output stands still");
	}
	CHECK(p.frames == port_status().frames && p.nanoseconds == port_status().nanoseconds);
	printf("PASS pause at frame %lu, %lu ns, %u stacks, %u mappings\n", p.frames, p.nanoseconds, p.stacks, p.mappings);
	CHECK(!port_resume());
	while (port_status().frames < p.frames + 3)
		usleep(10000);
	CHECK(port_status().nanoseconds > p.nanoseconds);
	puts("PASS resume");
	pthread_t thread;
	CHECK(!pthread_create(&thread, NULL, host_thread, before));
	CHECK(!pthread_join(thread, NULL));
	before = strdup("host");
	CHECK(before && ((uintptr_t)before > UINT32_MAX) == high);
	for (int pass = 0; pass < 2; pass++)
	{
		for (unsigned i = 0; i < sizeof(signals) / sizeof(*signals); i++)
		{
			CHECK(!sigaction(signals[i], NULL, &now));
			CHECK(now.sa_sigaction == host_signal && (now.sa_flags & SA_SIGINFO));
			CHECK(!raise(signals[i]));
		}
		if (!pass)
		{
			CHECK(!port_stop());
			p = port_status();
			port_last(log, sizeof(log));
			printf("end %d, stacks %u, mappings %u, low maps %u/%u, descriptors %d/%d\n",
				p.result, p.stacks, p.mappings, low_maps(), initial, descriptors(), files);
			CHECK(p.state == PORT_ENDED && !p.result && !p.stacks && !p.mappings);
			CHECK(strstr(log, "ended with status 0"));
			CHECK(low_maps() == initial && *held == 0x12345678);
			CHECK(descriptors() == files);
			puts("PASS ended, low mappings, stacks and files released");
			/* Keep the first run's picture and notes. */
			for (int i = 0; i < argc - 2; i++)
				if (settings[i].value == frame || settings[i].value == sound)
					settings[i].value = "";
			CHECK(!port_start(settings, argc - 2));
			while (port_status().frames < 2)
			{
				CHECK(port_status().state != PORT_ENDED);
				usleep(20000);
			}
			CHECK(!port_pause());
			CHECK(!port_stop());
			CHECK(port_status().state == PORT_ENDED && !port_status().result);
			puts("PASS second start, stop while paused");
			settings[argc - 2] = (struct port_setting_pair){"HALO2_PORT_DATA_CHECK", "1"};
			CHECK(!port_start(settings, argc - 1));
			while (port_status().state != PORT_ENDED)
				usleep(20000);
			CHECK(!port_stop());
			CHECK(!port_status().stacks && !port_status().mappings);
			if (!frames)
				CHECK(port_status().result == 1);
			puts("PASS game ended itself, host alive");
			int file = memfd_create("occupied-by-host", MFD_CLOEXEC);
			CHECK(file >= 0 && !ftruncate(file, 16384));
			unsigned *fixed = mmap((void *)0x83144000, 16384, PROT_READ | PROT_WRITE, MAP_PRIVATE, file, 0);
			close(file);
			CHECK(fixed == (void *)0x83144000);
			*fixed = 42;
			CHECK(!port_start(settings, argc - 2));
			while (port_status().state != PORT_ENDED)
				usleep(20000);
			CHECK(!port_stop());
			port_last(log, sizeof(log));
			CHECK(port_status().result == 2 && strstr(log, "fixed place") && *fixed == 42);
			char *map = strstr(log, "low map");
			CHECK(strstr(log, "occupied-by-host") && map && strstr(map, "83144000+"));
			CHECK(!strstr(map, "occupied-by-host") && !strstr(map, "rw-"));
			munmap(fixed, 16384);
			puts("PASS occupied graphics page preserved, no exec");
			check_java_range(lib, settings, argc - 2);
			CHECK(!dlclose(lib));
		}
	}
	CHECK(calls == 2 * sizeof(signals) / sizeof(*signals));
	CHECK(!strcmp(before, "host"));
	free(before);
	CHECK(!strcmp(getenv("HALO2_PORT_ROOT"), "host only"));
	CHECK(low_maps() == initial && *held == 0x12345678 && descriptors() == files);
	CHECK(*other == 17);
	if (moved)
		for (uintptr_t at = 0x88000000; at <= 0xfc000000; at += 0x4000000)
			if (at != 0x8c000000)
				munmap((void *)at, 16384);
	munmap((void *)heap, 0x40000000);
	munmap((void *)0x6f000000, 0x6000000);
	munmap((void *)0x8c000000, 16384);
	munmap(other, 16384);
	munmap(held, 16384);
	puts("PASS host alive, signals, allocator, host thread, environment and adjacent mapping intact");
	return 0;
}
