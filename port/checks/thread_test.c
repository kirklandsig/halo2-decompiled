/* port/checks/thread_test.c: for port/checks/test.py, a program that starts
   one thread and waits for its end, linked as port/link.py links the game
   with the port's thread start in front of the host's (port/link/thread_start.c
   or this folder's form of it for a checked program). It prints the thread's
   result; under the address checker the port's own form ends before that,
   as the checker never saw the thread begin. */

#include <pthread.h>
#include <stdio.h>

static void *thread_test_routine(void *argument)
{
	return (char *)argument + 1;
}

int main(void)
{
	pthread_t thread;
	void *result = 0;
	if (pthread_create(&thread, 0, thread_test_routine, (void *)41) != 0)
		return 2;
	if (pthread_join(thread, &result) != 0)
		return 3;
	printf("thread: %ld\n", (long)result);
	return (long)result == 42 ? 0 : 4;
}
