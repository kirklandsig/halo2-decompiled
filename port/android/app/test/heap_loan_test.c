/* Tests the loan of the game's addresses from the Java heap (heap_loan.c) and the report's words on low memory
   (low_map.c) with stand-ins for the parts of the Java runtime, which this program maps and names as Android does.
   Each case runs in a process of its own, so that each begins with an empty first 4 GB. Start at main for the cases. */
#define _GNU_SOURCE
#include "../heap_loan.h"
#include "app_space.h"
#include "reported_phone.h"
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

#define CHECK(test) do { if (!(test)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); exit(1); } } while (0)
#define MB (1ul << 20)
/* This PC's pages. An unsigned in each of them stands for its contents. */
#define PAGE_BYTES 4096ul
#define PAGE_WORDS (PAGE_BYTES / sizeof(unsigned))
/* The phone's main space, which has 134 MB before the game's memory */
#define MAIN_SPACE PHONE_HEAP_NAME
#define HEAP_START PHONE_HEAP_START
#define HEAP_BYTES PHONE_HEAP_BYTES
/* The part of the heap before the game's memory that has to stay empty while the place is on loan */
#define WATCHED_START (PORT_GAME_PLACE - HEAP_GUARD_BYTES - HEAP_WATCHED_BYTES)

/* Maps empty pages for the runtime under one of its names. */
static void *java_space(uintptr_t start, size_t size, const char *name)
{
	void *space = mmap((void *)start, size, PROT_READ | PROT_WRITE,
		MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED_NOREPLACE, -1, 0);
	CHECK(space == (void *)start);
	CHECK(!prctl(PR_SET_VMA, PR_SET_VMA_ANON_NAME, space, size, name));
	return space;
}

/* Maps a file in memory, as the runtime has its compiled code. */
static void memory_file(uintptr_t start, size_t size, const char *name)
{
	int file = memfd_create(name, MFD_CLOEXEC);
	CHECK(file >= 0 && !ftruncate(file, (off_t)size));
	CHECK(mmap((void *)start, size, PROT_READ, MAP_SHARED | MAP_FIXED_NOREPLACE, file, 0) == (void *)start);
	close(file);
}

/* Asks for the loan and returns the report's lines on the game's places. */
static char *take(void)
{
	char *text = NULL;
	size_t size;
	struct low_map map = low_map_read();
	FILE *report = open_memstream(&text, &size);
	CHECK(map.count && report);
	heap_loan_take(&map, report);
	CHECK(!fclose(report));
	low_map_free(&map);
	return text;
}

/* Whether the range is free: takes it as the game's library does and lets it go again. */
static int is_free(uintptr_t start, uintptr_t end)
{
	return port_reserve_exact(start, end - start) && !munmap((void *)start, end - start);
}

static int place_is_free(void) { return is_free(PORT_GAME_PLACE, PORT_GAME_PLACE_END); }

/* Maps the ranges of the reported phone, those of its compiled code as files in memory. */
static void map_reported_phone(void)
{
	for (size_t i = 0; i < sizeof(reported_phone) / sizeof(*reported_phone); i++)
	{
		const struct phone_range *range = &reported_phone[i];
		if (strncmp(range->name, "dalvik-", 7))
			memory_file(range->start, range->size, range->name);
		else
			java_space(range->start, range->size, range->name);
	}
}

static void lends_on_reported_phone(void)
{
	map_reported_phone();
	unsigned *object = (unsigned *)HEAP_START;
	CHECK(!*object);
	struct low_map map = low_map_read();
	char *ranges = low_map_line(&map);
	CHECK(!strcmp(ranges, "port app: memory below 4 GB: 10000+30000000(free list large object space) 30010000+8000000 "
		"70d76000+799000 73a00000+4000000(zygote space) 77a00000+20000000(main space (region space))\n"));
	/* Take the loan and give it back twice, as when the game starts twice in one process. */
	for (int run = 0; run < 2; run++)
	{
		char *text = take();
		CHECK(!strcmp(text, "port app: fixed place 0x80060000+3fa0000: main space (region space) 77a00000+20000000 rw-p, "
			"lent to the game\nport app: fixed place 0xf3144000+ebc000: free\n"));
		CHECK(place_is_free() && !heap_loan_too_near());
		free(text);
		heap_loan_return();
		for (uintptr_t at = PORT_GAME_PLACE - HEAP_GUARD_BYTES; at < PORT_GAME_PLACE_END; at += MB)
		{
			CHECK(!*(unsigned *)at);
			*(unsigned *)at = 7;
		}
		/* A collection leaves the pages unused again. */
		CHECK(!madvise((void *)HEAP_START, HEAP_BYTES, MADV_DONTNEED));
	}
	free(ranges);
	low_map_free(&map);
}

/* Map the phone's main heap space and borrow the game's addresses from it. */
static void borrow_from_main_space(void)
{
	java_space(HEAP_START, HEAP_BYTES, MAIN_SPACE);
	free(take());
}

/* The game's memory keeps its contents while the runtime drops the pages of each region of its heap, lent ones too.
   As in the app, that memory is a shared file mapped at the lent addresses: private pages would come back empty. */
static void outlives_dropped_pages(void)
{
	enum { REGION_BYTES = 256 << 10 };
	borrow_from_main_space();
	int file = memfd_create("game", MFD_CLOEXEC);
	size_t size = PORT_GAME_PLACE_END - PORT_GAME_PLACE;
	CHECK(file >= 0 && !ftruncate(file, (off_t)size));
	unsigned *game = mmap((void *)PORT_GAME_PLACE, size, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED_NOREPLACE, file, 0);
	CHECK(game == (void *)PORT_GAME_PLACE);
	for (size_t i = 0; i < size / sizeof(*game); i += PAGE_WORDS)
		game[i] = i + 1;
	for (uintptr_t at = HEAP_START; at < HEAP_START + HEAP_BYTES; at += REGION_BYTES)
		CHECK(!madvise((void *)at, REGION_BYTES, MADV_DONTNEED));
	for (size_t i = 0; i < size / sizeof(*game); i += PAGE_WORDS)
		CHECK(game[i] == i + 1);
	CHECK(!heap_loan_too_near());
}

static void lends_both_places_and_heap_end(void)
{
	const uintptr_t heap_start = 0x74000000, heap_end = PORT_GRAPHICS_SECOND_VIEW + 0x10000;
	java_space(heap_start, heap_end - heap_start, MAIN_SPACE);
	char *text = take();
	CHECK(place_is_free() && is_free(PORT_GRAPHICS_SECOND_VIEW, PORT_GRAPHICS_SECOND_VIEW_END));
	CHECK(!strstr(text, "not lent"));
	heap_loan_return();
	CHECK(!place_is_free() && is_free(heap_end, PORT_GRAPHICS_SECOND_VIEW_END));
	free(text);
}

/* ---- what may not be lent stays as it is, and the report says why ---- */

static void refused(const char *reason)
{
	struct low_map before = low_map_read();
	char *text = take(), *first = strtok(text, "\n");
	if (!first || !strstr(first, reason))
		fprintf(stderr, "%s\n", first ? first : "no line");
	CHECK(first && strstr(first, reason) && !place_is_free() && !heap_loan_too_near());
	struct low_map after = low_map_read();
	CHECK(before.count == after.count &&
		!memcmp(before.mappings, after.mappings, before.count * sizeof(*before.mappings)));
	free(text);
	low_map_free(&before);
	low_map_free(&after);
}

static void refuses_heap_start(void)
{
	java_space(PORT_GAME_PLACE - HEAP_KEPT_BYTES + 0x10000, HEAP_BYTES, MAIN_SPACE);
	refused("not lent, too near the start of the Java heap");
}

static void refuses_heap_that_begins_inside(void)
{
	java_space(PORT_GAME_PLACE + MB, HEAP_BYTES, MAIN_SPACE);
	refused("not lent, too near the start of the Java heap");
}

static void refuses_used_page_in_place(void)
{
	java_space(HEAP_START, HEAP_BYTES, MAIN_SPACE);
	unsigned *last_page = (unsigned *)(PORT_GAME_PLACE_END - PAGE_BYTES);
	*last_page = 1;
	refused("not lent, the Java heap uses it");
	CHECK(*last_page == 1);
}

static void refuses_used_page_before_place(void)
{
	java_space(HEAP_START, HEAP_BYTES, MAIN_SPACE);
	*(unsigned *)WATCHED_START = 1;
	refused("not lent, the Java heap uses it");
}

/* Checks that a runtime that blocks access to free regions cannot lend them.
   It does this to catch faults and hands out all the regions in turn. */
static void refuses_closed_regions(void)
{
	java_space(HEAP_START, HEAP_BYTES, MAIN_SPACE);
	CHECK(!mprotect((void *)(HEAP_START + 128 * MB), HEAP_BYTES - 128 * MB, PROT_NONE));
	refused("not lent, the Java heap closes its free parts");
}

static void refuses_other_collectors(void)
{
	java_space(HEAP_START, HEAP_BYTES, "dalvik-main space");
	refused("not lent, this part of the Java runtime cannot lend");
}

static void refuses_second_main_space(void)
{
	java_space(HEAP_START, HEAP_BYTES, "dalvik-main space 1");
	refused("not lent, this part of the Java runtime cannot lend");
}

static void refuses_zygote_space(void)
{
	java_space(0x7e000000, 64 * MB, "dalvik-zygote space");
	java_space(0x82000000, HEAP_BYTES, MAIN_SPACE);
	refused("not lent, this part of the Java runtime cannot lend");
}

static void refuses_other_memory(void)
{
	memory_file(0x82000000, 32 * MB, "jit-cache");
	refused("jit-cache 82000000+2000000 r--s, not lent, not a part of the Java heap");
}

static void refuses_memory_behind_heap_end(void)
{
	java_space(HEAP_START, 0x81000000 - HEAP_START, MAIN_SPACE);
	memory_file(0x83000000, 4 * MB, "jit-cache");
	refused("not lent, not a part of the Java heap");
}

/* The library borrows from the space for large objects by itself. */
static void leaves_large_objects(void)
{
	java_space(0x78000000, HEAP_BYTES, PHONE_LARGE_OBJECTS_NAME);
	refused("left to the game's library");
}

/* ---- a heap that grows ---- */

static void sees_heap_grow(void)
{
	borrow_from_main_space();
	for (uintptr_t at = HEAP_START; at < WATCHED_START; at += PAGE_BYTES)
		*(unsigned *)at = 1;
	CHECK(!heap_loan_too_near());
	*(unsigned *)WATCHED_START = 1;
	CHECK(heap_loan_too_near());
	heap_loan_return();
	CHECK(!heap_loan_too_near());
	refused("not lent, the Java heap uses it");
}

/* An object right before the game's memory ends the process. */
static void closes_heap_before_place(void)
{
	borrow_from_main_space();
	*(volatile unsigned *)(PORT_GAME_PLACE - PAGE_BYTES) = 1;
}

/* What another part of the process put into the place in the meantime stays there. */
static void keeps_what_came_between(void)
{
	borrow_from_main_space();
	unsigned *other = java_space(0x81000000, MB, "other");
	*other = 42;
	heap_loan_return();
	CHECK(*other == 42);
	char *text = take();
	CHECK(strstr(text, "still lent to the game"));
	free(text);
}

/* ---- the report's words ---- */

/* A list of 2,000 ranges and a mapped file is whole, and neither it nor the report has the file's path or name. */
static void lists_everything(void)
{
	enum { RANGES = 2000 };
	for (uintptr_t i = 0; i < RANGES; i++)
		CHECK(mmap((void *)(0x20000000 + i * 0x10000), PAGE_BYTES, i % 2 ? PROT_READ : PROT_NONE,
			MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) != MAP_FAILED);
	int file = open("/proc/self/exe", O_RDONLY | O_CLOEXEC);
	CHECK(file >= 0);
	CHECK(mmap((void *)0x82000000, PAGE_BYTES, PROT_READ, MAP_PRIVATE | MAP_FIXED_NOREPLACE, file, 0) != MAP_FAILED);
	struct low_map map = low_map_read();
	char *ranges = low_map_line(&map), *text = take();
	size_t count = 0;
	for (const char *at = ranges; (at = strstr(at, "0000+1000")); at++)
		count++;
	CHECK(count == RANGES + 1 && strstr(ranges, " 82000000+1000\n"));
	CHECK(strstr(text, ": a file 82000000+1000 r--p, not lent, not a part of the Java heap\n"));
	CHECK(!strstr(text, "heap_loan_test") && !strstr(ranges, "heap_loan_test"));
	free(ranges);
	free(text);
	low_map_free(&map);
}

/* Runs a case in a process of its own. Returns its exit status, or minus the signal that ended it. */
static int run_alone(void (*test)(void))
{
	int status;
	fflush(NULL);
	pid_t child = fork();
	CHECK(child >= 0);
	if (!child)
	{
		test();
		exit(0);
	}
	CHECK(waitpid(child, &status, 0) == child);
	return WIFSIGNALED(status) ? -WTERMSIG(status) : WEXITSTATUS(status);
}

#define CASE(function, expected) {#function, function, expected}
int main(void)
{
	static const struct { const char *name; void (*test)(void); int expected; } cases[] = {
		CASE(lends_on_reported_phone, 0), CASE(outlives_dropped_pages, 0), CASE(lends_both_places_and_heap_end, 0),
		CASE(refuses_heap_start, 0), CASE(refuses_heap_that_begins_inside, 0), CASE(refuses_used_page_in_place, 0),
		CASE(refuses_used_page_before_place, 0), CASE(refuses_closed_regions, 0), CASE(refuses_other_collectors, 0),
		CASE(refuses_second_main_space, 0), CASE(refuses_zygote_space, 0), CASE(refuses_other_memory, 0),
		CASE(refuses_memory_behind_heap_end, 0), CASE(leaves_large_objects, 0), CASE(sees_heap_grow, 0),
		CASE(closes_heap_before_place, -SIGSEGV), CASE(keeps_what_came_between, 0), CASE(lists_everything, 0)
	};
	int failures = 0;
	for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); i++)
	{
		int status = run_alone(cases[i].test);
		failures += status != cases[i].expected;
		printf("%s the Java heap's loan: %s", status == cases[i].expected ? "PASS" : "FAIL", cases[i].name);
		printf(status == cases[i].expected ? "\n" : " ended with %d\n", status);
	}
	return failures != 0;
}
