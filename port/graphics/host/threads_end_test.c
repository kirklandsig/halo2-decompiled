/* Check that the drawing queue can inspect worker processor time as the drawing threads end.
   This simulates an app stopping the game (port/compat/not_x86/app_threads.c).
   During shutdown the remaining threads can still hand over draws and check the time of all workers.

   The test replaces several C library calls. It reports twenty processors because the queue
   checks processor time only with more than sixteen workers. Each worker gets its own stack
   and exits at its next wait once shutdown begins. The test joins each worker and removes
   its stack, which holds the thread's own record. Reading that record then causes a fault.

   main asks the queue to check processor time before shutdown, after it removes the first
   stack and after it removes the last. */

#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <sched.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>

#define TEST_NAME "threads-end"
#include "host_test.h"

/* the queue's calls (graphics_queue.h) */
int port_pipe_start(void);
void port_pipe_follow_look(unsigned long number);
extern unsigned port_pipe_threads;

enum { PROCESSORS = 20, MOST_THREADS = 64, STACK_BYTES = 1 << 20, LOOK_EVERY_NS = 260000000 };
/* A sleeping thread wakes so often by itself, to see that the end has begun. */
enum { WAKE_EVERY_NS = 20000000 };
/* The queue looks only at a draw whose number 16 divides. */
enum { DRAW_THAT_LOOKS = 16 };

static struct { pthread_t thread; void *stack; } made[MOST_THREADS];
static int made_count, ending;

int sched_getaffinity(pid_t process, size_t size, cpu_set_t *allowed)
{
	int i;
	(void)process;
	CPU_ZERO_S(size, allowed);
	for (i = 0; i < PROCESSORS; i++)
		CPU_SET_S(i, size, allowed);
	return 0;
}

int pthread_create(pthread_t *thread, pthread_attr_t const *attributes, void *(*routine)(void *), void *argument)
{
	int (*const make)(pthread_t *, pthread_attr_t const *, void *(*)(void *), void *) = dlsym(RTLD_NEXT, "pthread_create");
	pthread_attr_t own;
	void *const stack = mmap(NULL, STACK_BYTES, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	(void)attributes;
	if (made_count == MOST_THREADS || stack == MAP_FAILED || pthread_attr_init(&own) || pthread_attr_setstack(&own, stack, STACK_BYTES) ||
		make(thread, &own, routine, argument))
		return 1;
	made[made_count].thread = *thread;
	made[made_count++].stack = stack;
	return 0;
}

/* Report success but leave the thread available to join. As in the app, only a join
   tells us that the thread no longer uses its stack. */
int pthread_detach(pthread_t thread)
{
	(void)thread;
	return 0;
}

int pthread_cond_wait(pthread_cond_t *condition, pthread_mutex_t *lock)
{
	struct timespec until;
	clock_gettime(CLOCK_REALTIME, &until);
	until.tv_nsec += WAKE_EVERY_NS;
	if (until.tv_nsec >= 1000000000)
	{
		until.tv_nsec -= 1000000000;
		until.tv_sec++;
	}
	if (__atomic_load_n(&ending, __ATOMIC_ACQUIRE))
	{
		pthread_mutex_unlock(lock);
		pthread_exit(NULL);
	}
	pthread_cond_timedwait(condition, lock, &until);
	return 0;
}

/* Linux gives each worker a negative CPU clock ID. Count attempts even
   when the thread has ended and the clock can no longer be read. */
static __thread int worker_reads;

int clock_gettime(clockid_t clock, struct timespec *now)
{
#ifdef __USE_TIME_BITS64
	int (*read_clock)(clockid_t, struct timespec *) = dlsym(RTLD_NEXT, "__clock_gettime64");
#else
	int (*read_clock)(clockid_t, struct timespec *) = dlsym(RTLD_NEXT, "clock_gettime");
#endif
	if (clock < 0)
		worker_reads++;
	return read_clock(clock, now);
}

/* Wait longer than PORT_PIPE_FOLLOW_NS before asking for a new sample. */
static int look_after_a_while(void)
{
	struct timespec const wait = { 0, LOOK_EVERY_NS };
	nanosleep(&wait, NULL);
	worker_reads = 0;
	port_pipe_follow_look(DRAW_THAT_LOOKS);
	return worker_reads == PROCESSORS;
}

int main(void)
{
	int i, looks = 0;
	test_check("a thread starts for each processor", port_pipe_start() && port_pipe_threads == PROCESSORS && made_count == PROCESSORS);
	test_check("their processor time is looked at", look_after_a_while());
	__atomic_store_n(&ending, 1, __ATOMIC_RELEASE);
	for (i = 0; i < made_count; i++)
	{
		if (pthread_join(made[i].thread, NULL) || munmap(made[i].stack, STACK_BYTES))
		{
			test_check("join the worker and remove its stack", 0);
			return test_done();
		}
		if (i == 0 || i == made_count - 1)
			looks += look_after_a_while();
	}
	test_check("the look goes on while they end and after the last", looks == 2);
	printf("threads ended %d\n", made_count);
	return test_done();
}
