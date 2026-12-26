/* Host code that threadstack_game_test.cpp calls to start threads, prepare for a thread
   census or cause a fault at exit in the stack checks (../endings.py). Built as the
   port's C files are. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <signal.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
/* calls itself until the stack is used up */
static int port_test_deep(int n)
{
	volatile char frame[1024];
	memset((char *)frame, n, sizeof(frame));
	if (n > 1000000)
		return 0;
	return port_test_deep(n + 1) + frame[n & 1023];
}
void port_test_deep_stack(void)
{
	port_test_deep(1);
}
void port_test_null_write(void)
{
	volatile int *volatile nowhere = 0;
	*nowhere = 1;
}
static void *port_test_thread(void *unused)
{
	(void)unused;
	write(2, "port test: thread ready\n", 24);
	usleep(500000);
	port_test_deep(1);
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
/* a library loaded while the program runs, as the port loads the graphics driver: a
   function of its own starts its thread */
void port_test_library_thread(const char *library)
{
	void *handle = dlopen(library, RTLD_NOW | RTLD_LOCAL);
	void (*start)(void) = handle ? (void (*)(void))dlsym(handle, "port_test_library_start") : 0;
	if (start)
		start();
	else
		write(2, "port test: no library\n", 22);
}
/* Keeps the port's thread waiting for the census. The census also includes a library
   thread started with all four fault signals blocked and the C library's helper,
   which its first timer with a callback starts. */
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
