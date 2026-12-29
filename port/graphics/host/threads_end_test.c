/* The drawing threads' end, as in an app that stops the game (port/compat/not_x86/app_threads.c): each leaves at its next
   wait, and its stack goes as soon as it has ended, with the thread's own record on it. The last ones still hand draws
   over then and look at the processor time of all.

   The test puts its own calls in front of the C library's: a thread gets a stack that the test takes away again, a wait is
   left once the end has begun, and there are twenty processors, since the look is made only with more than sixteen threads.
   A read of a thread that is gone ends the program with a fault. */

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

/* (they are joined, as in the app: only that says that a stack is no longer in use) */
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

/* Waits longer than PORT_PIPE_FOLLOW_NS, the least time between two looks, then has a look made. */
static void look_after_a_while(void)
{
	struct timespec const wait = { 0, LOOK_EVERY_NS };
	nanosleep(&wait, NULL);
	port_pipe_follow_look(DRAW_THAT_LOOKS);
}

int main(void)
{
	int i;
	test_check("a thread starts for each processor", port_pipe_start() && port_pipe_threads == PROCESSORS && made_count == PROCESSORS);
	look_after_a_while();
	test_check("their processor time is looked at", 1);
	__atomic_store_n(&ending, 1, __ATOMIC_RELEASE);
	for (i = 0; i < made_count; i++)
	{
		pthread_join(made[i].thread, NULL);
		munmap(made[i].stack, STACK_BYTES);
		if (i == 0 || i == made_count - 1)
			look_after_a_while();
	}
	test_check("the look goes on while they end and after the last", 1);
	printf("threads ended %d\n", made_count);
	return test_done();
}
