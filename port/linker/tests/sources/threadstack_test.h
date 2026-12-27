/* This helper deliberately overflows the calling thread's stack.
   The host and its loaded library each need a private copy. */
#ifndef PORT_THREADSTACK_TEST_H
#define PORT_THREADSTACK_TEST_H

#include <string.h>

/* Use up the calling thread's stack. Read the frame after the recursive call
   so each call needs its own frame. */
static int port_test_consume_stack(int n)
{
	volatile char frame[1024];
	memset((char *)frame, n, sizeof(frame));
	if (n > 1000000)
		return 0;
	return port_test_consume_stack(n + 1) + frame[n & (sizeof(frame) - 1)];
}

#endif
