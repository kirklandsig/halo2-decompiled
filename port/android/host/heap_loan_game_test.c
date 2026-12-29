/* Plays the start of the game in addresses on loan from a stand-in for the Java heap, whose collector drops the pages
   of its free regions all the time, those on loan too, as Android's does. Run by port/android/test.py under the emulator with the Linux
   build of the game's library: LIBRARY ROOT DRIVE FRAME. test.py also defines PICTURE_FRAME when it compiles this file:
   the number, as a string, of the frame whose picture is written to the file FRAME. */
#define _GNU_SOURCE
#include "app.h"
#include "app_space.h"
#include "../app/heap_loan.h"
#include "../app/test/reported_phone.h"
#include <dlfcn.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CHECK(test) do { if (!(test)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); exit(1); } } while (0)

#define HEAP_START PHONE_HEAP_START
#define HEAP_END (PHONE_HEAP_START + PHONE_HEAP_BYTES)
#define REGION_BYTES (256ul << 10)
/* The runtime's few objects lie in the first regions. */
#define USED_BYTES (8ul << 20)
#define OBJECT 0x12345678u
/* The words of the paused game's memory that are not zero have to take more bytes than this, or its checksum says nothing. */
#define NONZERO_BYTES_TO_EXCEED 100000

enum { MICROSECONDS_BETWEEN_COLLECTIONS = 10000, MICROSECONDS_BETWEEN_LOOKS = 50000 };
/* How long the game plays: pictures before the pause and after it, and more collections of the heap than this in all */
enum { FRAMES_BEFORE_PAUSE = 150, FRAMES_AFTER_PAUSE = 20, COLLECTIONS_TO_EXCEED = 10 };

static __typeof__(&port_start) start;
static __typeof__(&port_status) status;
static __typeof__(&port_pause) pause_game;
static __typeof__(&port_resume) resume;
static __typeof__(&port_stop) stop;
static __typeof__(&port_last) last;

static void open_library(const char *path)
{
	void *library = dlopen(path, RTLD_NOW | RTLD_LOCAL);
	if (!library)
		fprintf(stderr, "%s\n", dlerror());
	CHECK(library);
	CHECK((start = dlsym(library, "port_start")) && (status = dlsym(library, "port_status")));
	CHECK((pause_game = dlsym(library, "port_pause")) && (resume = dlsym(library, "port_resume")));
	CHECK((stop = dlsym(library, "port_stop")) && (last = dlsym(library, "port_last")));
}

/* Maps the ranges of a reported phone, whose heap lies over the game's memory, and puts objects into the first regions.
   Named files in memory stand in for all of them, since the emulator cannot name other memory.
   With pages of 16 KB the emulator puts this program itself to the bottom in one start of about thirty. The phone's
   large objects are left out then. */
static void map_phone(void)
{
	uintptr_t mapped = 0;
	for (size_t i = 0; i < sizeof(reported_phone) / sizeof(*reported_phone); i++)
	{
		const struct phone_range *range = &reported_phone[i];
		/* Whole pages of 16 KB. A small range can lie in the last page of the one before it. */
		const uintptr_t in_page = (16ul << 10) - 1;
		uintptr_t start = range->start & ~in_page, end = (range->start + range->size + in_page) & ~in_page;
		if (start < mapped)
			start = mapped;
		if (start >= end || ((uintptr_t)map_phone >= start && (uintptr_t)map_phone < end))
			continue;
		mapped = end;
		int file = memfd_create(strrchr(range->name, '/') ? "dalvik-boot.art" : range->name, MFD_CLOEXEC);
		CHECK(file >= 0 && !ftruncate(file, (off_t)(end - start)));
		CHECK(mmap((void *)start, end - start, PROT_READ | PROT_WRITE,
			MAP_PRIVATE | MAP_NORESERVE | MAP_FIXED_NOREPLACE, file, 0) == (void *)start);
		close(file);
	}
	for (uintptr_t at = HEAP_START; at < HEAP_START + USED_BYTES; at += REGION_BYTES)
		*(unsigned *)at = OBJECT;
}

static void drop_free_regions(void)
{
	for (uintptr_t at = HEAP_START + USED_BYTES; at < HEAP_END; at += REGION_BYTES)
		CHECK(!madvise((void *)at, REGION_BYTES, MADV_DONTNEED));
}

static atomic_int collecting = 1;
static unsigned long collections;   /* read only once the collector has ended */

static void *collector(void *unused)
{
	(void)unused;
	for (; atomic_load(&collecting); collections++)
	{
		drop_free_regions();
		usleep(MICROSECONDS_BETWEEN_COLLECTIONS);
	}
	return NULL;
}

/* Returns a checksum of the game's memory in the place as far as it can be read, in which the order of the words counts.
   nonzero gets the bytes of the words that are not zero. The game has to be paused. */
static unsigned long checksum_of_place(size_t *nonzero)
{
	unsigned long sum = 0;
	struct low_map map = low_map_read();
	*nonzero = 0;
	for (size_t i = 0; i < map.count; i++)
	{
		const struct low_mapping *mapping = &map.mappings[i];
		if (mapping->start < PORT_GAME_PLACE || mapping->end > PORT_GAME_PLACE_END || mapping->rights[0] != 'r')
			continue;
		for (uintptr_t at = mapping->start; at < mapping->end; at += sizeof(unsigned))
		{
			sum = sum * 31 + *(const unsigned *)at;
			*nonzero += *(const unsigned *)at ? sizeof(unsigned) : 0;
		}
	}
	low_map_free(&map);
	return sum;
}

/* Waits until the game reaches the requested frame count and has asked for the main menu's map.
   The test ends if the game ends or the heap comes near. The log is short and may drop the map's line before the
   game reaches that count, so asked_for_map remembers it, also for the next call. */
static void wait_for_frames(uint64_t frames)
{
	static int asked_for_map;
	char log[PORT_LAST_BYTES];
	for (;;)
	{
		struct port_progress now = status();
		last(log, sizeof(log));
		if (now.state == PORT_ENDED)
			fprintf(stderr, "%s\n", log);
		CHECK(now.state != PORT_ENDED && !heap_loan_too_near());
		asked_for_map |= strstr(log, "mainmenu.map") != NULL;
		if (now.frames >= frames && asked_for_map)
			return;
		usleep(MICROSECONDS_BETWEEN_LOOKS);
	}
}

/* The memory of a paused game is the same before and after a collection of the heap that lends its place. */
static void check_paused_memory(void)
{
	size_t nonzero, nonzero_after;
	CHECK(!pause_game());
	unsigned long sum = checksum_of_place(&nonzero);
	CHECK(nonzero > NONZERO_BYTES_TO_EXCEED);
	drop_free_regions();
	CHECK(sum == checksum_of_place(&nonzero_after) && nonzero == nonzero_after);
	printf("PASS %zu bytes of the paused game outlive a collection\n", nonzero);
	CHECK(!resume());
}

int main(int argc, char **argv)
{
	CHECK(argc == 5);
	struct port_setting_pair settings[] = {
		{"HALO2_PORT_ROOT", argv[2]}, {"HALO2_PORT_DRIVE_D", argv[3]},
		{"HALO2_PORT_FRAME_FILE", argv[4]}, {"HALO2_PORT_FRAME_NUMBER", PICTURE_FRAME},
		{"HALO2_PORT_WINDOW", "0"}, {"HALO2_PORT_GRAPHICS", "software"},
		{"HALO2_PORT_RASTER_THREADS", "4"}, {"HALO2_PORT_SOUND_OUTPUT", ""},
		{"PORT_ONLINE_ADDRESS", "off"}
	};
	pthread_t thread;
	setvbuf(stdout, NULL, _IONBF, 0);
	open_library(argv[1]);
	map_phone();
	struct low_map map = low_map_read();
	heap_loan_take(&map, stdout);
	low_map_free(&map);
	CHECK(!start(settings, sizeof(settings) / sizeof(*settings)));
	CHECK(!pthread_create(&thread, NULL, collector, NULL));
	wait_for_frames(FRAMES_BEFORE_PAUSE);
	check_paused_memory();
	wait_for_frames(status().frames + FRAMES_AFTER_PAUSE);
	CHECK(!stop() && !status().result && !status().mappings);
	atomic_store(&collecting, 0);
	CHECK(!pthread_join(thread, NULL) && collections > COLLECTIONS_TO_EXCEED);
	printf("PASS the game played on through %lu collections of the Java heap that lends its place\n", collections);

	heap_loan_return();
	for (uintptr_t at = PORT_GAME_PLACE; at < PORT_GAME_PLACE_END; at += REGION_BYTES)
	{
		CHECK(!*(unsigned *)at);
		*(unsigned *)at = OBJECT;
	}
	for (uintptr_t at = HEAP_START; at < HEAP_START + USED_BYTES; at += REGION_BYTES)
		CHECK(*(unsigned *)at == OBJECT);
	puts("PASS the place is back in the heap, empty, and the heap's objects are whole");
	return 0;
}
