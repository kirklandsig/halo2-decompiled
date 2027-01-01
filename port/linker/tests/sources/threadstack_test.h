/* Thread bodies for the stack overflow and census tests in ../endings.py.
   The host and its loaded library each need a private copy. */
#ifndef PORT_THREADSTACK_TEST_H
#define PORT_THREADSTACK_TEST_H

#include <string.h>
#include <unistd.h>

enum { port_test_stack_bytes = 256 * 1024 };

/* Use up the calling thread's stack. Read the frame after the recursive call
   so each call needs its own frame. The limit gives the recursion a base
   case far beyond what the test stacks can hold. */
static int port_test_consume_stack(int n)
{
	enum { recursion_limit = 1000000 };
	volatile char frame[1024];
	memset((char *)frame, n, sizeof(frame));
	if (n > recursion_limit)
		return 0;
	return port_test_consume_stack(n + 1) + frame[n & (sizeof(frame) - 1)];
}

/* Say that the thread runs, then use up its stack. The half second in between gives
   link.py time to read the thread counters before the fault ends the program.
   It waits 0.1 seconds between polls (port/linker/progress.py). */
static void *port_test_overflow_thread(void *ready)
{
	write(2, ready, strlen(ready));
	usleep(500000);
	port_test_consume_stack(1);
	return 0;
}

/* Keep the thread alive for the census. */
static void *port_test_idle(void *unused)
{
	(void)unused;
	for (;;)
		pause();
	return 0;
}

#endif
