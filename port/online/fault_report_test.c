/* port: a program that faults, for fault_report_test.py. Its one argument says
   where: "main" on the main thread, "thread" on a thread started after another
   one, "main-stack" and "thread-stack" where that thread's stack has run out.
   The report is the whole-game tests' own (system_link_test_host.c). */
#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "../runtime/host_faults.h"
#include "system_link_test_host.h"

/* the functions that the report has to name */
__attribute__((noinline)) int touch_nothing(void)
{
	*(volatile int *)16 = 1;
	return 1;
}

__attribute__((noinline)) int fault_from_here(void)
{
	return touch_nothing() + 1;
}

__attribute__((noinline)) int run_the_stack_out(int depth)
{
	volatile char room[4096];
	room[0] = (char)depth;
	return run_the_stack_out(depth + 1) + room[0];
}

static void *fault(void *how)
{
	port_host_fault_stack();
	if (strstr((const char *)how, "stack"))
		run_the_stack_out(0);
	return fault_from_here() ? how : NULL;
}

static void *wait_for_ever(void *unused)
{
	for (;;)
		pause();
	return unused;
}

int main(int count, char **words)
{
	pthread_t thread;
	if (count != 2)
		return 2;
	port_link_test_report_faults();
	printf("said before the fault\n");      /* still in the output buffer: the report has to write it out */
	if (strstr(words[1], "main"))
		fault(words[1]);
	pthread_create(&thread, NULL, wait_for_ever, NULL);
	pthread_create(&thread, NULL, fault, words[1]);
	pthread_join(thread, NULL);
	return 0;
}
