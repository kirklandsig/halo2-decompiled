/* Give room_test.cpp a clock it can advance, measure how long its threads
   wait for a processor, and run Vulkan shutdown on a separate thread as
   when the window closes. Build the backend with PORT_VK_CLOCK=port_test_clock
   to make it use the adjustable clock. */
#define _POSIX_C_SOURCE 200809L
#include <dirent.h>
#include <pthread.h>
#include <stddef.h>
#include <stdio.h>
#include <time.h>

static long later;                       /* the seconds the clock is ahead */

int port_test_clock(clockid_t which, struct timespec *out)
{
	int const r = clock_gettime(which, out);
	out->tv_sec += __atomic_load_n(&later, __ATOMIC_SEQ_CST);
	return r;
}

void test_later(long seconds)
{
	__atomic_add_fetch(&later, seconds, __ATOMIC_SEQ_CST);
}

/* How many milliseconds the program's threads were ready to run and had no processor, added up over all that are there
   now. */
long test_kept_waiting(void)
{
	unsigned long long all = 0;
	DIR *const threads = opendir("/proc/self/task");
	struct dirent *thread;
	while (threads && (thread = readdir(threads)))
	{
		char name[300];
		unsigned long long worked, waited;
		FILE *times;
		if (thread->d_name[0] == '.')   /* ../schedstat repeats the main thread. */
			continue;
		snprintf(name, sizeof(name), "/proc/self/task/%s/schedstat", thread->d_name);
		times = fopen(name, "r");
		if (times && fscanf(times, "%llu %llu", &worked, &waited) == 2)
			all += waited;
		if (times)
			fclose(times);
	}
	if (threads)
		closedir(threads);
	return (long)(all / 1000000);
}

/* watch_bridge.c */
long test_ask(char const *what);

static pthread_t beside;
static long end_answers[2];              /* what test_end_answers gives */
static int looks_most;                   /* how often to look for a thread inside the driver, 2 ms apart */

static void *end_beside(void *end)
{
	struct timespec const rest = { 0, 2000000 };
	struct timespec from, to;
	int i;
	for (i = 0; test_ask("inside") <= 0 && i < looks_most; i++)
		nanosleep(&rest, NULL);
	clock_gettime(CLOCK_MONOTONIC, &from);
	((void (*)(void))end)();
	clock_gettime(CLOCK_MONOTONIC, &to);
	end_answers[0] = (to.tv_sec - from.tv_sec) * 1000 + (to.tv_nsec - from.tv_nsec) / 1000000;
	end_answers[1] = i < looks_most ? test_ask("inside") : -1;
	return NULL;
}

/* Starts a thread that calls end. Returns 1 if the thread starts and 0 otherwise.
   If inside is zero, the thread calls end immediately. Otherwise it waits for the
   watch to report a thread creating a pipeline or requesting memory.
   It requests up to 10,000 sleeps of 2 ms each, then calls end even if the watch
   reports no such thread. */
int test_end_beside(void (*end)(void), int inside)
{
	looks_most = inside ? 10000 : 0;
	return pthread_create(&beside, NULL, end_beside, (void *)end) == 0;
}

/* Waits for the thread and puts the duration of end in milliseconds in answers[0].
   answers[1] gives the watch's count of threads creating pipelines or requesting
   memory after end returns. It is -1 if the test skips the wait, uses all its
   retries or cannot reach the watch. */
void test_end_answers(long answers[2])
{
	pthread_join(beside, NULL);
	answers[0] = end_answers[0];
	answers[1] = end_answers[1];
}
