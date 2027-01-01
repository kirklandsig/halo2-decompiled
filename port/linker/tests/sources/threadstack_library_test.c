/* A stand-in for a library of the PC's, the graphics driver for example, in the checks of
   the threads' stacks (../endings.py). It starts threads inside itself: one that uses its
   256 KB of stack up, or one that waits. */
#define _GNU_SOURCE
#include <pthread.h>
#include <signal.h>
#include <stdlib.h>
#include <unistd.h>
#include "threadstack_test.h"

/* Block all signals that the thread can block and save its old mask in before.
   The next thread inherits this mask, including all four fault signals:
   SIGSEGV, SIGBUS, SIGILL and SIGFPE.
   On the Vulkan device tested, threads started with three of the four blocked. */
static void port_test_library_block(sigset_t *before)
{
	sigset_t all;
	sigfillset(&all);
	pthread_sigmask(SIG_SETMASK, &all, before);
}
/* Start a thread that uses up its stack and wait for it to finish.
   If PORT_TEST_LIBRARY_BLOCKED is set, the thread inherits a mask
   that blocks all four fault signals. */
void port_test_library_start(void)
{
	pthread_t thread;
	pthread_attr_t attributes;
	sigset_t before;
	int blocked = getenv("PORT_TEST_LIBRARY_BLOCKED") != 0;
	pthread_attr_init(&attributes);
	pthread_attr_setstacksize(&attributes, port_test_stack_bytes);
	if (blocked)
		port_test_library_block(&before);
	if (pthread_create(&thread, &attributes, port_test_overflow_thread, "port test: library thread ready\n") == 0)
	{
		if (blocked)
			pthread_sigmask(SIG_SETMASK, &before, 0);
		pthread_join(thread, 0);
	}
}
/* Start a thread that waits for the census and return without joining it.
   The thread inherits a mask that blocks all four fault signals. */
void port_test_library_idle(void)
{
	pthread_t thread;
	sigset_t before;
	port_test_library_block(&before);
	pthread_create(&thread, 0, port_test_idle, 0);
	pthread_sigmask(SIG_SETMASK, &before, 0);
}
