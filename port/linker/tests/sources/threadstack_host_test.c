/* Host code that threadstack_game_test.cpp calls to start threads, prepare for a thread
   census or cause a fault at exit in the stack checks (../endings.py). Built as the
   port's C files are.

   A thread census is link.py's list of a program's threads and of the fault signals
   that each one blocks (port/linker/run_threads.py). */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <signal.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "threadstack_test.h"

void port_test_deep_stack(void)
{
	port_test_consume_stack(1);
}
void port_test_null_write(void)
{
	volatile int *volatile nowhere = 0;
	*nowhere = 1;
}
/* Say that the thread runs, then use up its stack. The half second in between gives
   link.py time to read the thread counters before the fault ends the program.
   It reads them every 0.1 seconds (port/linker/progress.py). */
static void *port_test_thread(void *unused)
{
	(void)unused;
	write(2, "port test: thread ready\n", 24);
	usleep(500000);
	port_test_consume_stack(1);
	return 0;
}
void port_test_thread_overflow(void)
{
	pthread_t thread;
	pthread_attr_t attributes;
	pthread_attr_init(&attributes);
	pthread_attr_setstacksize(&attributes, 256 * 1024);
	if (pthread_create(&thread, &attributes, port_test_thread, 0) == 0)
		pthread_join(thread, 0);
}
/* Load the library and ask it to start its own stack overflow thread.
   The port loads the graphics driver this way while the program runs. */
void port_test_library_thread(const char *library)
{
	void *handle = dlopen(library, RTLD_NOW | RTLD_LOCAL);
	void (*start)(void) = handle ? (void (*)(void))dlsym(handle, "port_test_library_start") : 0;
	if (start)
		start();
	else
		write(2, "port test: no library\n", 22);
}
/* Keep the port's thread alive for the census. */
static void *port_test_idle(void *unused)
{
	(void)unused;
	for (;;)
		pause();
	return 0;
}
static void port_test_tick(union sigval value)
{
	(void)value;
}
/* Start the threads that the census must find and return while they wait: one of the
   port's, one of the library's if library names one, and the C library's own helper
   for a timer. The helper does not come through the port's thread start, so it has
   no row in the thread table. */
void port_test_census(const char *library)
{
	pthread_t thread;
	struct sigevent event;
	timer_t timer;
	void *handle = library ? dlopen(library, RTLD_NOW | RTLD_LOCAL) : 0;
	void (*idle)(void) = handle ? (void (*)(void))dlsym(handle, "port_test_library_idle") : 0;
	pthread_create(&thread, 0, port_test_idle, 0);
	if (idle)
		idle();
	memset(&event, 0, sizeof(event));
	event.sigev_notify = SIGEV_THREAD;
	event.sigev_notify_function = port_test_tick;
	if (timer_create(CLOCK_MONOTONIC, &event, &timer) == 0)
		write(2, "port test: census ready\n", 24);
}
