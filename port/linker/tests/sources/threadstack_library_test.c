/* A stand-in for a library of the PC's, the graphics driver for example, in the checks of
   the threads' stacks (../endings.py). It starts threads inside itself: one that uses its
   256 KB of stack up, or one that waits. */
#define _GNU_SOURCE
#include <pthread.h>
#include <signal.h>
#include <stdlib.h>
#include <unistd.h>
#include "threadstack_test.h"

/* Say that the thread runs, then use up its stack. The half second in between gives
   link.py time to read the thread counters before the fault ends the program.
   It reads them every 0.1 seconds (port/linker/progress.py). */
static void *port_test_library_main(void *unused)
{
	(void)unused;
	write(2, "port test: library thread ready\n", 32);
	usleep(500000);
	port_test_consume_stack(1);
	return 0;
}
/* Block all signals that the thread can block and save its old mask in before.
   The next thread inherits this mask, including all four fault signals:
   SIGSEGV, SIGBUS, SIGILL and SIGFPE.
   The graphics drivers start their threads with three of the four blocked. */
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
	pthread_attr_setstacksize(&attributes, 256 * 1024);
	if (blocked)
		port_test_library_block(&before);
	if (pthread_create(&thread, &attributes, port_test_library_main, 0) == 0)
	{
		if (blocked)
			pthread_sigmask(SIG_SETMASK, &before, 0);
		pthread_join(thread, 0);
	}
}
static void *port_test_library_wait(void *unused)
{
	(void)unused;
	for (;;)
		pause();
	return 0;
}
/* Start a thread that waits for the census and return without joining it.
   The thread inherits a mask that blocks all four fault signals. */
void port_test_library_idle(void)
{
	pthread_t thread;
	sigset_t before;
	port_test_library_block(&before);
	pthread_create(&thread, 0, port_test_library_wait, 0);
	pthread_sigmask(SIG_SETMASK, &before, 0);
}
