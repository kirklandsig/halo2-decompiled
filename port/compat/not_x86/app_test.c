/* Tests the game library from a host that loads it as an app does.
   Start at main for the order of the pause, restart and shutdown checks.
   The host also checks that the game leaves its memory and other state intact.
   check_java_range tests how the game borrows and returns Java heap pages. */
#define _GNU_SOURCE
#include "app_test_library.h"
#include "app_space.h"
#include <dirent.h>
#include <pthread.h>
#include <limits.h>
#include <malloc.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

/* Settings from the command line. With TEST_FRAMES zero or absent,
   wait for both frame 150 and a mention of mainmenu.map in the log.
   With TEST_PICTURE=N the driver also waits, before it pauses the game, until the picture
   file shows frame N or a later one. This needs HALO2_PORT_FRAME_FILE.
   TEST_PAUSE_FRAME names a separate file for periodic pictures on the second start. */
static struct
{
	struct port_setting_pair *settings;
	size_t count;
	const char *frame, *sound, *pause_frame; /* the files that the settings name */
	unsigned frames, picture_frame;
	int force_image_below_2gb;
} wanted;

static const int signals[] = {SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT, SIGTERM, SIGINT, SIGHUP, SIGPIPE};
#define SIGNALS (sizeof(signals) / sizeof(*signals))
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

/* Counts mappings that start below 4 GB. Rejects any mapping that is
   both writable and executable. Read the actual mappings because the
   game's counter could miss one that never made its list. */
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

/* Simulate Android's Java heap with a named memory file. Map it on
   both sides of the 16 KB page the host holds at PORT_GAME_PLACE_END. */
#define TEST_PAGE_BYTES 16384
#define RANGE_TAIL (PORT_GAME_PLACE_END + TEST_PAGE_BYTES)
#define JAVA_HEAP_NAME "dalvik-free list large object space"
static unsigned char *java_range(uintptr_t start, const char *name)
{
	int file = memfd_create(name, MFD_CLOEXEC);
	const int mode = PROT_READ | PROT_WRITE, flags = MAP_PRIVATE | MAP_FIXED_NOREPLACE;
	CHECK(file >= 0 && !ftruncate(file, PORT_GAME_PLACE_END - start));
	unsigned char *range = mmap((void *)start, PORT_GAME_PLACE_END - start, mode, flags, file, 0);
	CHECK(range == (void *)start);
	CHECK(mmap((void *)RANGE_TAIL, TEST_PAGE_BYTES, mode, flags, file, 0) == (void *)RANGE_TAIL);
	close(file);
	*range = 42;
	return range;
}

/* Releases both parts of the test heap, leaving the host page between them alone. */
static void release_java_range(unsigned char *range)
{
	CHECK(!munmap(range, PORT_GAME_PLACE_END - (uintptr_t)range));
	CHECK(!munmap((void *)RANGE_TAIL, TEST_PAGE_BYTES));
}

/* Checks which pages of a simulated Java heap the game can borrow and how it returns them.
   Zero runs means startup must fail. The first case has a page in use.
   The second puts the game's address inside the first 64 MB that Java keeps.
   The third has the wrong heap name. The fourth allows two successful starts.
   Each stop must preserve the host's values and leave the borrowed pages
   zeroed and writable. */
static void check_java_range(void)
{
	unsigned *const borrowed_write_probe = (unsigned *)0x83000000;
	static const struct { uintptr_t start, used; int runs; const char *name; } cases[] = {
		{0x78000000, 0x81000000, 0, JAVA_HEAP_NAME},
		{0x7e000000, 0, 0, JAVA_HEAP_NAME},
		{0x78000000, 0, 0, JAVA_HEAP_NAME " backup"},
		{0x78000000, 0, 2, JAVA_HEAP_NAME}
	};
	for (unsigned i = 0; i < sizeof(cases) / sizeof(*cases); i++)
	{
		unsigned char *range = java_range(cases[i].start, cases[i].name);
		unsigned char *used = (unsigned char *)cases[i].used;
		if (used)
			*used = 43;
		for (int run = 0; run < (cases[i].runs ? cases[i].runs : 1); run++)
		{
			/* Recreate the named test mappings for the second run.
			   Returning borrowed pages replaces them with anonymous memory. */
			if (run)
			{
				release_java_range(range);
				range = java_range(cases[i].start, cases[i].name);
			}
			CHECK(!game.start(wanted.settings, wanted.count));
			while (game.status().state != PORT_ENDED && game.status().frames < 2)
				usleep(20000);
			CHECK((game.status().state != PORT_ENDED) == (cases[i].runs > 0));
			CHECK(!game.stop());
			CHECK(game.status().result == (cases[i].runs ? 0 : 2) && !game.status().mappings);
			CHECK(*range == 42 && (!used || *used == 43));
			for (uintptr_t at = PORT_GAME_PLACE; at < PORT_GAME_PLACE_END; at += TEST_PAGE_BYTES)
				CHECK(at == cases[i].used || !*(unsigned *)at);
			/* A returned page must be writable again. */
			*borrowed_write_probe = 1;
		}
		release_java_range(range);
	}
	puts("PASS the game's place borrowed from a Java range and given back, twice");
}

/* ---- the host's side: what it holds before the library comes, and must find unchanged ---- */

static struct
{
	void *allocation, *release, *creation; /* the C library's calls */
	char *block;
	int high;                              /* its blocks lie above 4 GB */
	unsigned *low, *beside;                /* two pages of its own, with a number in each */
	uintptr_t heap;
	unsigned maps;                         /* mappings below 4 GB */
	int files;
} host;

enum { HOST_LOW_WORD = 0x12345678, HOST_ADJACENT_WORD = 17 };
#define HEAP_BYTES 0x40000000
#define CODE_START 0x6f000000
#define CODE_BYTES 0x6000000
#define SCATTERED 0x8c000000
#define FIRST_GAP 0x88000000
#define LAST_GAP 0xfc000000ul
#define GAP_STEP 0x4000000

static void *hold(uintptr_t at, size_t bytes, int rights)
{
	void *place = mmap((void *)at, bytes, rights, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	CHECK(place == (void *)at);
	return place;
}

static void take_signals(void)
{
	struct sigaction action = {.sa_sigaction = host_signal, .sa_flags = SA_SIGINFO};
	sigemptyset(&action.sa_mask);
	for (unsigned i = 0; i < SIGNALS; i++)
		CHECK(!sigaction(signals[i], &action, NULL));
}

static void check_signals(void)
{
	struct sigaction now;
	for (unsigned i = 0; i < SIGNALS; i++)
	{
		CHECK(!sigaction(signals[i], NULL, &now));
		CHECK(now.sa_sigaction == host_signal && (now.sa_flags & SA_SIGINFO));
		CHECK(!raise(signals[i]));
	}
}

static void remember_calls(void)
{
	host.allocation = dlsym(RTLD_DEFAULT, "malloc");
	host.release = dlsym(RTLD_DEFAULT, "free");
	host.creation = dlsym(RTLD_DEFAULT, "pthread_create");
	CHECK(host.allocation && host.release && host.creation);
	CHECK(!setenv("HALO2_PORT_ROOT", "host only", 1));
	/* The host's break can itself be low on 16 KB qemu. */
	host.block = strdup("host");
	CHECK(host.block);
	host.high = (uintptr_t)host.block > UINT32_MAX;
	/* A trim of the host heap can remove a mapping of its own
	   between the counts below. Keep those pages for this test. */
	if (!host.high)
		CHECK(mallopt(M_TRIM_THRESHOLD, -1));
}

/* Visit the extra pages that make every upper gap too narrow for the image.
   The caller handles SCATTERED separately in both layouts. */
static void visit_gap_pages(void (*visit)(uintptr_t))
{
	if (wanted.force_image_below_2gb)
		for (uintptr_t at = FIRST_GAP; at <= LAST_GAP; at += GAP_STEP)
			if (at != SCATTERED)
				visit(at);
}

/* Reserve one inaccessible page in a gap. */
static void hold_gap_page(uintptr_t at)
{
	hold(at, TEST_PAGE_BYTES, PROT_NONE);
}

/* Give back one page reserved by hold_gap_page. */
static void release_gap_page(uintptr_t at)
{
	munmap((void *)at, TEST_PAGE_BYTES);
}

/* Reserve the host's memory before loading the game and save the counts
   of low mappings and open descriptors for the shutdown checks.
   Use one of two starting addresses seen for a 1 GB Java heap.
   Reserve space for code and scattered pages, including the image's
   first choice. One layout leaves no room for the image above 2 GB. */
static void hold_memory(void)
{
	host.low = hold(0x200000, TEST_PAGE_BYTES, PROT_READ | PROT_WRITE);
	*host.low = HOST_LOW_WORD;
	host.heap = wanted.force_image_below_2gb ? 0x02000000 : 0x12c00000;
	hold(host.heap, HEAP_BYTES, PROT_NONE);
	hold(CODE_START, CODE_BYTES, PROT_NONE);
	host.beside = hold(PORT_GAME_PLACE_END, TEST_PAGE_BYTES, PROT_READ | PROT_WRITE);
	hold_gap_page(SCATTERED);
	visit_gap_pages(hold_gap_page);
	printf("PASS reserved Java heap at %#lx, code and scattered pages before dlopen\n", host.heap);
	*host.beside = HOST_ADJACENT_WORD;
	host.maps = low_maps();
	host.files = descriptors();
}

/* Check that the host kept its low word and recovered its mapping and descriptor counts. */
static void check_host_resources(void)
{
	CHECK(low_maps() == host.maps && *host.low == HOST_LOW_WORD);
	CHECK(descriptors() == host.files);
}

static void check_host(void)
{
	CHECK(calls == 2 * SIGNALS);
	CHECK(!strcmp(host.block, "host"));
	free(host.block);
	CHECK(!strcmp(getenv("HALO2_PORT_ROOT"), "host only"));
	check_host_resources();
	CHECK(*host.beside == HOST_ADJACENT_WORD);
}

static void let_memory_go(void)
{
	visit_gap_pages(release_gap_page);
	munmap((void *)host.heap, HEAP_BYTES);
	munmap((void *)CODE_START, CODE_BYTES);
	release_gap_page(SCATTERED);
	munmap(host.beside, TEST_PAGE_BYTES);
	munmap(host.low, TEST_PAGE_BYTES);
}

/* ---- the game's side ---- */

/* Returns the number of frames that a test option names. */
static unsigned frames_of(const char *value)
{
	char *end;
	unsigned long frames = strtoul(value, &end, 10);
	CHECK(*value >= '0' && *value <= '9' && !*end && frames <= UINT_MAX);
	return frames;
}

/* Reads the game settings and test options by splitting each NAME=value argument in place.
   It reserves one extra setting for check_end_by_itself. */
static void read_words(int count, char **words)
{
	wanted.settings = calloc(count + 1, sizeof(*wanted.settings));
	CHECK(wanted.settings);
	wanted.count = count;
	for (int i = 0; i < count; i++)
	{
		wanted.settings[i] = split_setting(words[i]);
		const char *value = wanted.settings[i].value;
		if (!strcmp(words[i], "HALO2_PORT_FRAME_FILE"))
			wanted.frame = value;
		if (!strcmp(words[i], "HALO2_PORT_SOUND_WAV"))
			wanted.sound = value;
		if (!strcmp(words[i], "TEST_PAUSE_FRAME"))
			wanted.pause_frame = value;
		if (!strcmp(words[i], "TEST_FRAMES"))
			wanted.frames = frames_of(value);
		if (!strcmp(words[i], "TEST_PICTURE"))
			wanted.picture_frame = frames_of(value);
		if (!strcmp(words[i], "HALO2_PORT_TEST_OCCUPY"))
			wanted.force_image_below_2gb = !strcmp(value, "1");
	}
}

static void wait_for_end(void)
{
	while (game.status().state != PORT_ENDED)
		usleep(20000);
}

/* The frame that the picture file shows, by the notes beside it. 0 while there is none. */
static unsigned frame_of_picture(void)
{
	char name[PATH_MAX], line[256];
	unsigned frame = 0;
	snprintf(name, sizeof(name), "%s.txt", wanted.frame ? wanted.frame : "");
	FILE *notes = fopen(name, "r");
	while (notes && fgets(line, sizeof(line), notes) && sscanf(line, "frame\t%u", &frame) != 1)
		;
	if (notes)
		fclose(notes);
	return frame;
}

static void first_start(void)
{
	char log[4096];
	struct port_progress p;
	int asked_for_map = 0; /* The log is short and may drop the map's line again. */
	CHECK(!game.start(wanted.settings, wanted.count));
	do
	{
		usleep(50000);
		p = game.status();
		game.last(log, sizeof(log));
		CHECK(p.state != PORT_ENDED);
		asked_for_map |= strstr(log, "mainmenu.map") != NULL;
	} while ((wanted.frames ? p.frames < wanted.frames : p.frames < 150 || !asked_for_map) ||
		frame_of_picture() < wanted.picture_frame);
	CHECK(low_maps() > host.maps && p.stacks > 1 && p.mappings > 1);
	CHECK(host.allocation == dlsym(RTLD_DEFAULT, "malloc") && host.release == dlsym(RTLD_DEFAULT, "free"));
	CHECK(host.creation == dlsym(RTLD_DEFAULT, "pthread_create"));
	CHECK(!strcmp(getenv("HALO2_PORT_ROOT"), "host only"));
}

/* a paused game writes no picture and no sound, and its clock stands */
static void check_pause(void)
{
	enum { BMP_HEADER_BYTES = 54, WAV_HEADER_BYTES = 44 };
	struct stat picture, audio, after;
	CHECK(!game.pause());
	const struct port_progress p = game.status();
	CHECK(p.state == PORT_PAUSED);
	if (wanted.frame)
		CHECK(!stat(wanted.frame, &picture) && picture.st_size > BMP_HEADER_BYTES);
	if (wanted.sound)
		CHECK(!stat(wanted.sound, &audio) && audio.st_size > WAV_HEADER_BYTES);
	usleep(400000); /* No output or clock change across two picture intervals. */
	if (wanted.frame)
		CHECK(!stat(wanted.frame, &after) && !memcmp(&picture.st_mtim, &after.st_mtim, sizeof(after.st_mtim)));
	if (wanted.sound)
	{
		CHECK(!stat(wanted.sound, &after) && audio.st_size == after.st_size);
		puts("PASS sound output stands still");
	}
	CHECK(p.frames == game.status().frames && p.nanoseconds == game.status().nanoseconds);
	printf("PASS pause at frame %lu, %lu ns, %u stacks, %u mappings\n",
		p.frames, p.nanoseconds, p.stacks, p.mappings);
}

static void check_resume(void)
{
	const struct port_progress p = game.status();
	CHECK(!game.resume());
	while (game.status().frames < p.frames + 3)
	{
		CHECK(game.status().state != PORT_ENDED);
		usleep(10000);
	}
	CHECK(game.status().nanoseconds > p.nanoseconds);
	puts("PASS resume");
}

static void check_host_thread(void)
{
	pthread_t thread;
	CHECK(!pthread_create(&thread, NULL, host_thread, host.block));
	CHECK(!pthread_join(thread, NULL));
	host.block = strdup("host");
	CHECK(host.block && ((uintptr_t)host.block > UINT32_MAX) == host.high);
}

static void check_stop(void)
{
	char log[4096];
	CHECK(!game.stop());
	const struct port_progress p = game.status();
	game.last(log, sizeof(log));
	printf("end %d, stacks %u, mappings %u, low maps %u/%u, descriptors %d/%d\n",
		p.result, p.stacks, p.mappings, low_maps(), host.maps, descriptors(), host.files);
	CHECK(p.state == PORT_ENDED && !p.result && !p.stacks && !p.mappings);
	CHECK(strstr(log, "ended with status 0"));
	check_host_resources();
	puts("PASS ended, low mappings, stacks and files released");
}

static void configure_second_start(void)
{
	/* Keep the numbered picture and sound intact. The pause check on
	   the second start needs a picture the running game would replace. */
	for (size_t i = 0; i < wanted.count; i++)
	{
		struct port_setting_pair *setting = &wanted.settings[i];
		if (setting->value == wanted.sound)
			setting->value = "";
		if (setting->value == wanted.frame)
			setting->value = wanted.pause_frame ? wanted.pause_frame : "";
		if (wanted.pause_frame && !strcmp(setting->name, "HALO2_PORT_FRAME_NUMBER"))
			setting->value = "";
	}
	wanted.frame = wanted.pause_frame;
	wanted.sound = NULL;
}

static void check_stop_while_paused(void)
{
	CHECK(!game.start(wanted.settings, wanted.count));
	while (game.status().frames < 2 || (wanted.pause_frame && frame_of_picture() < 2))
	{
		CHECK(game.status().state != PORT_ENDED);
		usleep(20000);
	}
	if (wanted.pause_frame)
		check_pause();
	else
		CHECK(!game.pause());
	CHECK(!game.stop());
	if (wanted.pause_frame)
	{
		for (size_t i = 0; i < wanted.count; i++)
			if (wanted.settings[i].value == wanted.pause_frame)
				wanted.settings[i].value = "";
	}
	CHECK(game.status().state == PORT_ENDED && !game.status().result);
	puts("PASS second start, stop while paused");
}

static void check_end_by_itself(void)
{
	wanted.settings[wanted.count] = (struct port_setting_pair){"HALO2_PORT_DATA_CHECK", "1"};
	CHECK(!game.start(wanted.settings, wanted.count + 1));
	wait_for_end();
	CHECK(!game.stop());
	CHECK(!game.status().stacks && !game.status().mappings);
	if (!wanted.frames)
		CHECK(game.status().result == 1);
	puts("PASS game ended itself, host alive");
}

/* Checks that startup fails without changing a host page at the game's fixed graphics address.
   The diagnostic must name the file, while the low map must omit its name and permissions. */
static void check_taken_page(void)
{
	const uintptr_t graphics_page = 0x83144000;
	char log[4096], expected[sizeof("ffffffff+")];
	int file = memfd_create("occupied-by-host", MFD_CLOEXEC);
	CHECK(file >= 0 && !ftruncate(file, TEST_PAGE_BYTES));
	unsigned *fixed = mmap((void *)graphics_page, TEST_PAGE_BYTES, PROT_READ | PROT_WRITE, MAP_PRIVATE, file, 0);
	close(file);
	CHECK(fixed == (void *)graphics_page);
	*fixed = 42;
	CHECK(!game.start(wanted.settings, wanted.count));
	wait_for_end();
	CHECK(!game.stop());
	game.last(log, sizeof(log));
	CHECK(game.status().result == 2 && strstr(log, "fixed place") && *fixed == 42);
	char *map = strstr(log, "low map");
	snprintf(expected, sizeof(expected), "%lx+", (unsigned long)graphics_page);
	CHECK(strstr(log, "occupied-by-host") && map && strstr(map, expected));
	CHECK(!strstr(map, "occupied-by-host") && !strstr(map, "rw-"));
	munmap(fixed, TEST_PAGE_BYTES);
	puts("PASS occupied graphics page preserved, no exec");
}

int main(int argc, char **argv)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	CHECK(argc >= 3);
	take_signals();
	read_words(argc - 2, argv + 2);
	remember_calls();
	hold_memory();
	open_library(argv[1]);
	first_start();
	check_pause();
	check_resume();
	check_host_thread();
	check_signals();
	check_stop();
	configure_second_start();
	check_stop_while_paused();
	check_end_by_itself();
	check_taken_page();
	check_java_range();
	CHECK(!dlclose(game.handle));
	check_signals();
	check_host();
	let_memory_go();
	free(wanted.settings);
	puts("PASS host alive, signals, allocator, host thread, environment and adjacent mapping intact");
	return 0;
}
