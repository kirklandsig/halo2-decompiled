/* port/graphics/host/watch_ask.c: for a test of the backend under
   vulkan_watch.c (round 379; from lane 15's reading of the backend, its
   round 254): a steady clock the program can move on (the backend built
   with PORT_VK_CLOCK=port_test_clock asks it), and the program's questions
   to the stand-in for the loader. No part of the port. */
#define _POSIX_C_SOURCE 200809L
#include <dlfcn.h>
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

static void *watch_call(char const *name)
{
	void *library = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_NOLOAD);
	return library ? dlsym(library, name) : NULL;
}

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

long test_ask(char const *what)
{
	long (*ask)(char const *) = (long (*)(char const *))watch_call("watch_ask");
	return ask ? ask(what) : -1;
}

void test_fail(char const *name, long count, int result)
{
	void (*fail)(char const *, long, int) = (void (*)(char const *, long, int))watch_call("watch_fail");
	if (fail)
		fail(name, count, result);
}
