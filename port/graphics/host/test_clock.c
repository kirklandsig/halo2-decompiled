/* port/graphics/host/test_clock.c: a steady clock that a test program can move on, which the backend
   asks where it is built with PORT_VK_CLOCK=port_test_clock; and the program's end on a thread of its
   own, as a closed window's is. */
#define _POSIX_C_SOURCE 200809L
#include <pthread.h>
#include <stddef.h>
#include <time.h>

static long later;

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

/* watch_bridge.c */
long test_ask(char const *what);

/* the program's end on a thread of its own, as a closed window's is, once a
   thread is inside the driver; the milliseconds it took, and how many were
   still inside when it came back */
static pthread_t beside;
static long end_answers[2];
static void *end_beside(void *end)
{
	struct timespec const rest = { 0, 2000000 };
	struct timespec from, to;
	int i;
	for (i = 0; test_ask("inside") <= 0 && i < 10000; i++)
		nanosleep(&rest, NULL);
	clock_gettime(CLOCK_MONOTONIC, &from);
	((void (*)(void))end)();
	clock_gettime(CLOCK_MONOTONIC, &to);
	end_answers[0] = (to.tv_sec - from.tv_sec) * 1000 + (to.tv_nsec - from.tv_nsec) / 1000000;
	end_answers[1] = i < 10000 ? test_ask("inside") : -1;
	return NULL;
}

int test_end_beside(void (*end)(void))
{
	return pthread_create(&beside, NULL, end_beside, (void *)end) == 0;
}

void test_end_answers(long answers[2])
{
	pthread_join(beside, NULL);
	answers[0] = end_answers[0];
	answers[1] = end_answers[1];
}
