/* Tests the memory, threads, clocks, pause and log of the app's library without the game.
   The app's own objects (app_image.c, app_threads.c, low_memory.c) are linked with this file in the game's place.
   main stands for the app. port_low_main stands for the game and calls one check after another: begin there.
   family_test.py --app runs the program with and without the argument "primary". Each run ends as an address above
   4 GB is refused: in a worker thread after all checks, or with "primary" in the game's own thread before them.
   A plain pthread_create in this file is libc's own, so the thread in foreign has a stack of the host's. */
#define _GNU_SOURCE
#define PORT_APP 1
#include "app_internal.h"
#include "app_calls.h"
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <fenv.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define CHECK(test) do { if (!(test)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); exit(1); } } while (0)
/* An empty entry in the list of the game's constructors. It makes the linker define the start and the end of the list,
   which app_image.c walks. */
static const unsigned none __attribute__((used, section("game_starts")));
static char sample[] = "test";
extern char *port_app_text;
extern FILE *port_app_stderr;
uint32_t record[2] __asm__("?g_46fbf0~~3PADA") = {0, 0x12345678};
void port_app_files_close(void) {}
void port_app_drives_close(void) {}
static unsigned drawing_us;
void port_app_drain(void) { usleep(drawing_us); }
static int saving, fail_primary;
int port_host_saves_rest(void) { return __atomic_load_n(&saving, __ATOMIC_ACQUIRE) ? 0 : -1; }

static void *resume(void *unused)
{
	pthread_mutex_lock(&session->lock);
	while (session->progress.state != PORT_PAUSED)
		pthread_cond_wait(&session->changed, &session->lock);
	session->pause = 0;
	pthread_cond_broadcast(&session->changed);
	pthread_mutex_unlock(&session->lock);
	return unused;
}

static void *save(void *unused)
{
	usleep(80000);
	__atomic_store_n(&saving, 0, __ATOMIC_RELEASE);
	return unused;
}
static int closes;
void port_window_on_close(void) { closes++; }
void sound_lock_and_mix(void) {}
void sound_unlock(void) {}
FILE *port_fopen(const char *name, const char *mode) { return fopen(name, mode); }

int port_image_start(struct port_session *, port_init *, size_t);
int port_app_clock_gettime(clockid_t, struct timespec *);
int port_app_pthread_join(pthread_t, void **);
int port_app_pthread_detach(pthread_t);
int port_app_pthread_cond_wait(pthread_cond_t *, pthread_mutex_t *);
char *port_app_getenv(const char *);
struct stream;
struct stream *port_stream_open(const char *, const char *);
char *port_stream_fgets(char *, int, struct stream *);
int port_stream_fclose(struct stream *);
static pthread_t host;

static void check_low(void *data)
{
	char local;
	CHECK(pthread_equal(host, pthread_self()));
	CHECK((uintptr_t)&local < UINT32_MAX && (uintptr_t)data > UINT32_MAX);
	*(int *)data = 1;
}

static void *foreign(void *unused)
{
	int called = 0;
	host = pthread_self();
	CHECK((uintptr_t)&called > UINT32_MAX);
	port_app_callback(check_low, &called);
	CHECK(called && (uintptr_t)&called > UINT32_MAX);
	return unused;
}

static void *worker(void *data)
{
	CHECK((uintptr_t)&data < UINT32_MAX);
	return data;
}

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake = PTHREAD_COND_INITIALIZER;
static int ready;

static void *producer(void *unused)
{
	pthread_mutex_lock(&lock);
	/* Let the waiter's first timeout expire with the mutex still held.
	   There will be no second signal. */
	usleep(180000);
	ready = 1;
	pthread_cond_signal(&wake);
	pthread_mutex_unlock(&lock);
	return unused;
}

/* A truncated map heading must leave all bytes beyond the requested size alone. */
static void check_short_map(void)
{
	char text[64];
	for (size_t size = 0; size <= sizeof(text); size++)
	{
		memset(text, '#', sizeof(text));
		port_low_map_text(text, size);
		CHECK(!size || memchr(text, 0, size));
		for (size_t i = size; i < sizeof(text); i++)
			CHECK(text[i] == '#');
	}
}

/* Checks what port_app_mmap borrows from the Java heap (app_mappings.h). A named memory file stands in for the heap.
   Two pieces with the same name do not own the gap between them. Two pieces side by side are borrowed as one.
   gap and last lie in the range that the game may borrow. first lies more than 64 MB below them, since the first
   64 MB of the heap are never lent. */
static void check_gap(void)
{
	int file = memfd_create("dalvik-free list large object space", MFD_CLOEXEC);
	int flags = MAP_PRIVATE | MAP_FIXED_NOREPLACE;
	int rw = PROT_READ | PROT_WRITE;
	void *first = (void *)0x78000000, *gap = (void *)0x81000000, *last = (void *)0x83000000;
	CHECK(file >= 0 && !ftruncate(file, 16384));
	CHECK(mmap(first, 16384, rw, flags, file, 0) == first);
	CHECK(mmap(last, 16384, rw, flags, file, 0) == last);
	CHECK(mmap(gap, 16384, rw, flags | MAP_ANONYMOUS, -1, 0) == gap);
	CHECK(port_app_mmap(gap, 16384, rw, flags | MAP_ANONYMOUS, -1, 0) == MAP_FAILED);
	CHECK(!munmap(last, 16384) && !munmap(gap, 16384));
	puts("PASS gap between Java mappings preserved");
	/* Two pieces side by side, as after an earlier run gave one back. */
	void *beside = (char *)gap + 16384;
	CHECK(mmap(gap, 16384, rw, flags, file, 0) == gap && mmap(beside, 16384, rw, flags, file, 0) == beside);
	CHECK(port_app_mmap(gap, 32768, rw, flags | MAP_ANONYMOUS, -1, 0) == gap);
	/* A partial release must leave the whole borrowed range on the list. */
	CHECK(port_app_munmap(gap, 16384) == -1);
	CHECK(!port_app_munmap(gap, 32768) && !munmap(gap, 32768) && !munmap(first, 16384));
	CHECK(port_app_munmap(gap, 32768) == -1);
	close(file);
	puts("PASS Java mappings side by side borrowed as one");
}

static void *failed_worker(void *unused)
{
	port_app_word((uintptr_t)session, "test high return");
	return unused;
}

static void check_start_and_handles(int argc, const uint32_t *argv)
{
	char line[32];
	CHECK(argc == 1 && !strcmp((char *)(uintptr_t)*argv, "game"));
	CHECK(record[0] == (uintptr_t)sample && record[1] == 0x12345678);
	puts("PASS native text stored in one game word");
	char *value = port_app_getenv("TEST");
	CHECK(value && (uintptr_t)value < UINT32_MAX && !strcmp(value, "copy"));
	struct stream *s = port_stream_open("/proc/self/maps", "r");
	CHECK(s && (uintptr_t)s < UINT32_MAX && port_stream_fgets(line, sizeof(line), s) == line);
	CHECK(!port_stream_fclose(s));
	puts("PASS low settings and stream handle");
}

static void check_no_writable_code(void)
{
	int both = PROT_READ | PROT_WRITE | PROT_EXEC;
	errno = 0;
	CHECK(port_app_mmap(NULL, 16384, both, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0) == MAP_FAILED);
	CHECK(errno == EACCES);
	errno = 0;
	CHECK(port_app_mprotect((void *)port_app_heap, 16384, both) == -1);
	CHECK(errno == EACCES);
	puts("PASS writable executable pages refused");
}

static void check_threads(uint32_t *argv)
{
	pthread_t thread;
	CHECK(!pthread_create(&thread, NULL, foreign, NULL));
	CHECK(!pthread_join(thread, NULL));
	puts("PASS foreign callback on its original thread with a low stack");
	for (int i = 0; i < 300; i++)
	{
		void *answer;
		CHECK(!port_app_pthread_create(&thread, NULL, worker, argv));
		if (i % 2)
			CHECK(!port_app_pthread_detach(thread));
		else
			CHECK(!port_app_pthread_join(thread, &answer) && answer == argv);
	}
	puts("PASS 300 low threads, joined and detached");
	pthread_mutex_lock(&lock);
	CHECK(!port_app_pthread_create(&thread, NULL, producer, NULL));
	while (!ready)
		CHECK(!port_app_pthread_cond_wait(&wake, &lock));
	pthread_mutex_unlock(&lock);
	CHECK(!port_app_pthread_join(thread, NULL));
	puts("PASS signal during timeout and mutex reacquisition");
}

/* The game's clock stands still while the app is paused. The clock of its
   files goes on. */
static void check_clocks(void)
{
	struct timespec first, second;
	session->pause_start = port_monotonic_ns();
	port_app_clock_gettime(CLOCK_MONOTONIC, &first);
	usleep(10000);
	port_app_clock_gettime(CLOCK_MONOTONIC, &second);
	CHECK(first.tv_sec == second.tv_sec && first.tv_nsec == second.tv_nsec);
	/* Subtracting the pause borrows a second from the wall clock. */
	session->paused_wall_time = 3000000010ull;
	session->paused_duration = 1000000020ull;
	CHECK(!port_app_clock_gettime(CLOCK_REALTIME, &second));
	CHECK(second.tv_sec == 1 && second.tv_nsec == 999999990);
	session->pause_start = 0;
	puts("PASS frozen game clock");
	session->paused_duration = 5000000000ull;
	clock_gettime(CLOCK_REALTIME, &first);
	port_app_clock_gettime(CLOCK_REALTIME, &second);
	CHECK(second.tv_sec <= first.tv_sec - 4);
	second = port_wall_time();
	CHECK(second.tv_sec >= first.tv_sec && second.tv_sec <= first.tv_sec + 1);
	session->paused_duration = 0;
	puts("PASS file clock after five seconds paused");
}

static void check_pause(void)
{
	pthread_t player, writer;
	session->pause = saving = 1;
	CHECK(!pthread_create(&player, NULL, resume, NULL));
	CHECK(!pthread_create(&writer, NULL, save, NULL));
	port_app_frame();
	CHECK(!__atomic_load_n(&saving, __ATOMIC_ACQUIRE));
	CHECK(!pthread_join(player, NULL) && !pthread_join(writer, NULL));
	puts("PASS pause waits for the save");

	/* A save that does not end, and a second for the drawing before it. */
	session->pause = saving = 1;
	drawing_us = 1000000;
	uint64_t start = port_monotonic_ns();
	CHECK(!pthread_create(&player, NULL, resume, NULL));
	port_app_frame();
	uint64_t waited = port_monotonic_ns() - start;
	CHECK(waited >= PORT_APP_PAUSE_MS * 1000000ull && waited < (PORT_APP_PAUSE_MS + 900) * 1000000ull);
	CHECK(!pthread_join(player, NULL));
	saving = drawing_us = 0;
	puts("PASS pause waits three seconds in all, for the drawing and the save together");
}

/* The app's close goes to the window's code at the next frame, once, and the sound is silent from the moment it was asked. */
static void check_close(void)
{
	port_app_frame();
	CHECK(!closes && !port_app_closing());
	session->close = 1;
	CHECK(port_app_closing() && !closes);
	port_app_frame();
	port_app_frame();
	CHECK(closes == 1 && port_app_closing() && !session->stop);
	puts("PASS the app's close reaches the window's code once, at a frame");
}

static void check_kept_lines(void)
{
	port_app_keep(PORT_KEPT_PACKS, "the lines of a first look\n");
	port_app_keep(PORT_KEPT_PACKS, "the lines of the last one\n");
	port_app_keep(PORT_KEPT_SOUND, "where the sound goes\n");
	port_app_keep(PORT_KEPT_FILMS, "a film\n");
	fputs("a line of the game's\n", port_app_stderr);
	CHECK(!strcmp(session->kept.packs, "the lines of the last one\n"));
	CHECK(!strcmp(session->kept.sound, "where the sound goes\n") && !strcmp(session->kept.films, "a film\n"));
	CHECK(strstr(session->last, "a line of the game's") && !strstr(session->last, "the lines of"));
	puts("PASS lines that are to stay have a place of their own");
}

int port_low_main(int argc, uint32_t *argv)
{
	pthread_t thread;
	CHECK(fegetround() == FE_TONEAREST);
	if (fail_primary)
		port_app_word((uintptr_t)session, "test high return");
	check_start_and_handles(argc, argv);
	check_no_writable_code();
	check_threads(argv);
	check_clocks();
	check_short_map();
	check_gap();
	check_pause();
	check_close();
	check_kept_lines();
	/* The run ends as a worker fails while the game's own thread waits. */
	CHECK(!port_app_pthread_create(&thread, NULL, failed_worker, NULL));
	pthread_mutex_lock(&lock);
	for (;;)
		CHECK(!port_app_pthread_cond_wait(&wake, &lock));
}

int port_app_nanosleep(const struct timespec *, struct timespec *);

static void interrupt_sleep(int signal_number)
{
	(void)signal_number;
}

/* Checks that an interrupted port_app_nanosleep gives back all the time that was not slept.
   Nothing of the whole wait may be lost: the rest and the time that the call took are together no shorter than it.
   The port's callers retry with the same timespec for request and rest.
   Run this before the workers start so the timer interrupts this thread.
   The timer goes on until the sleep has ended: on a busy PC the first signals can come before it begins. */
static void check_sleep(void)
{
	enum { SIGNAL_EVERY_US = 10000 };
	struct timespec wait = {1, 50000000};
	const uint64_t whole = 1050000000, start = port_monotonic_ns();
	CHECK(signal(SIGALRM, interrupt_sleep) != SIG_ERR);
	ualarm(SIGNAL_EVERY_US, SIGNAL_EVERY_US);
	CHECK(port_app_nanosleep(&wait, &wait) == -1 && errno == EINTR);
	const uint64_t took = port_monotonic_ns() - start, rest = wait.tv_sec * 1000000000ull + wait.tv_nsec;
	ualarm(0, 0);
	CHECK(rest <= whole && rest + took >= whole);
	CHECK(signal(SIGALRM, SIG_DFL) != SIG_ERR);
	puts("PASS interruption preserves the unslept part of the whole wait");
}

int main(int argc, char **argv)
{
	fail_primary = argc > 1 && !strcmp(argv[1], "primary");
	setvbuf(stdout, NULL, _IONBF, 0);	/* a crash leaves the lines before it */
	char *pairs[] = {"TEST=copy", NULL};
	struct port_session app = {.lock = PTHREAD_MUTEX_INITIALIZER, .changed = PTHREAD_COND_INITIALIZER,
		.began = port_monotonic_ns(), .settings = pairs};
	check_sleep();
	alarm(20);
	CHECK(!fesetround(FE_DOWNWARD));
	port_app_text = sample;
	CHECK(port_image_start(&app, NULL, 0) == PORT_APP_FAILURE);
	CHECK(app.worker_failed == !fail_primary);
	CHECK(fegetround() == FE_DOWNWARD);
	puts("PASS game starts in round to nearest and preserves host rounding");
	CHECK(strstr(app.last, "test high return: address") && !app.progress.stacks && !app.progress.mappings);
	puts(fail_primary ? "PASS high primary pointer refused" : "PASS high worker pointer refused and primary woken");
	return 0;
}
