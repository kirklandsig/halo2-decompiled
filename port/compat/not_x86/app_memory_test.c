/* The app's own image objects with a small main in the game's place.
   In particular the thread in foreign comes straight from libc. */
#define _GNU_SOURCE
#include "app_internal.h"
#include "app_calls.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define CHECK(test) do { if (!(test)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); exit(1); } } while (0)
static const unsigned none __attribute__((used, section("game_starts")));
static char sample[] = "test";
extern char *port_app_text;
uint32_t record[2] __asm__("?g_46fbf0~~3PADA") = {0, 0x12345678};
void port_app_files_close(void) {}
void port_app_drives_close(void) {}
void port_app_drain(void) {}
void sound_lock(void) {}
void sound_unlock(void) {}
FILE *port_fopen(const char *name, const char *mode) { return fopen(name, mode); }

int port_image_start(struct port_session *, port_init *, size_t);
int port_app_pthread_join(pthread_t, void **);
int port_app_pthread_detach(pthread_t);
int port_app_pthread_cond_wait(pthread_cond_t *, pthread_mutex_t *);
char *port_app_getenv(const char *);
struct stream;
struct stream *port_stream_open(const char *, const char *);
char *port_stream_fgets(char *, int, struct stream *);
int port_stream_fclose(struct stream *);
int port_app_clock_gettime(clockid_t, struct timespec *);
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

int port_low_main(int argc, uint32_t *argv)
{
	pthread_t thread;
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
	int both = PROT_READ | PROT_WRITE | PROT_EXEC;
	CHECK(port_app_mmap(NULL, 16384, both, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0) == MAP_FAILED);
	CHECK(port_app_mprotect((void *)port_app_heap, 16384, both) == -1);
	puts("PASS writable executable pages refused");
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
	struct timespec first, second;
	session->pause_start = port_monotonic_ns();
	port_app_clock_gettime(CLOCK_MONOTONIC, &first);
	usleep(10000);
	port_app_clock_gettime(CLOCK_MONOTONIC, &second);
	CHECK(first.tv_sec == second.tv_sec && first.tv_nsec == second.tv_nsec);
	session->pause_start = 0;
	puts("PASS frozen game clock");
	port_app_word((uintptr_t)session, "test high return");
	return 1;
}

int main(void)
{
	char *pairs[] = {"TEST=copy", NULL};
	struct port_session app = {.lock = PTHREAD_MUTEX_INITIALIZER, .changed = PTHREAD_COND_INITIALIZER,
		.began = port_monotonic_ns(), .settings = pairs};
	port_app_text = sample;
	CHECK(port_image_start(&app, NULL, 0) == 125);
	CHECK(strstr(app.last, "test high return: address") && !app.progress.stacks && !app.progress.mappings);
	puts("PASS high pointer named and refused, host alive");
	return 0;
}
