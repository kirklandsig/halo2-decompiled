/* port/link/thread_start.c: an alternate signal stack for every thread the
   port's own code starts, in port/link.py's Linux images.

   The kernel puts a signal's frame on the stack of the thread that
   faulted; when that stack is used up it cannot, and the process ends by
   SIGSEGV with no handler run and nothing written. The port runtime's
   port_host_fault_stack (port/runtime/host_faults.h) gives the calling
   thread an alternate stack of the runtime's, so a stack overflow there is
   reported in one line before the fault goes on to the run image's own
   report. The runtime calls it for the main thread and for each thread it
   starts itself; the port's other folders start threads of their own with
   pthread_create (the graphics device's, the sound output's, the online
   folder's), and the host code is asked to call it first in each.

   This file does that for all of them at once, in the link: port/link.py
   links its Linux images with the linker's wrap of pthread_create when
   this file's object is in the link, so every call of it in the port's
   objects (and the game's, should one call it) comes here. The thread is
   started through port_link_thread_begin, which asks for the runtime's
   alternate stack and then runs the routine it was given with its
   argument; its result is the thread's. A second call of
   port_host_fault_stack (a thread that asks for one itself) changes
   nothing, and HALO2_PORT_FAULT_STACK=0 still gives none. The threads a
   host library starts inside itself (the graphics driver's, the sound
   server's) do not come through here and keep none.

   When the small record that carries the routine cannot be had, the
   thread is started as asked, with no alternate stack. port_host_fault_stack
   is a weak name here, so an image without the runtime (link_test.py's
   own small links) starts its threads as before.

   Only for a Linux host: the port's Windows start-up keeps room for its
   crash report on each thread the host layer starts
   (port/runtime/windows/start.c), so on Windows this file is empty and
   link.py adds no wrap there. */

#ifdef __linux__

#define _GNU_SOURCE
#include <pthread.h>
#include <stdlib.h>

#include "../runtime/host_faults.h"

#pragma weak port_host_fault_stack

/* the linker's name for the C library's own pthread_create */
int __real_pthread_create(pthread_t *thread, const pthread_attr_t *attributes, void *(*routine)(void *),
	void *argument);

struct port_link_thread_start
{
	void *(*routine)(void *);
	void *argument;
};

/* the threads started here, and how many of them the runtime gave an
   alternate stack (read by link_test.py's check) */
volatile unsigned long port_link_threads_started, port_link_threads_given;

static void *port_link_thread_begin(void *data)
{
	struct port_link_thread_start start = *(struct port_link_thread_start *)data;
	free(data);
	__sync_add_and_fetch(&port_link_threads_started, 1);
	if (port_host_fault_stack && port_host_fault_stack())
		__sync_add_and_fetch(&port_link_threads_given, 1);
	return start.routine(start.argument);
}

int __wrap_pthread_create(pthread_t *thread, const pthread_attr_t *attributes, void *(*routine)(void *),
	void *argument)
{
	struct port_link_thread_start *start = malloc(sizeof(*start));
	int result;
	if (!start)
		return __real_pthread_create(thread, attributes, routine, argument);
	start->routine = routine;
	start->argument = argument;
	result = __real_pthread_create(thread, attributes, port_link_thread_begin, start);
	if (result != 0)
		free(start);
	return result;
}

#endif
