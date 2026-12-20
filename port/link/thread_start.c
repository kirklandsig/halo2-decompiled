/* port/link/thread_start.c: an alternate signal stack for every thread
   started in port/link.py's Linux images: the port's own code's threads,
   and the threads a host library starts inside itself.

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

   The port's own threads (round 335). This file does that for all of them
   at once, in the link: port/link.py links its Linux images with the
   linker's wrap of pthread_create when this file's object is in the link,
   so every call of it in the port's objects (and the game's, should one
   call it) comes to __wrap_pthread_create here. The thread is started
   through port_link_thread_begin, which asks for the runtime's alternate
   stack and then runs the routine it was given with its argument; its
   result is the thread's. A second call of port_host_fault_stack (a
   thread that asks for one itself) changes nothing, and
   HALO2_PORT_FAULT_STACK=0 still gives none.

   A host library's threads (round 336). A library the image loads (the
   graphics driver, the sound server's client) starts threads inside
   itself, and its calls are not the link's to wrap. They are the dynamic
   loader's to place, though: this file also defines pthread_create
   itself, and an image's own definition of a name comes before every
   library's when the loader looks a library's reference up (port/link.py
   asks the linker to keep the name among the image's exported ones). So a
   library's thread start comes here too and goes through the same
   beginning, counted apart. A thread of a host library runs the port's
   code where the library calls back into it, and the library's own code
   otherwise; either way a stack overflow or fault there is now reported
   as on any other thread.

   Both entries start the thread with the C library's own pthread_create,
   found once as the next definition of the name after the image's
   (dlsym's RTLD_NEXT): with the image's own definition in the link, the
   linker's name for "the real one" (__real_pthread_create) would be this
   file's entry again. Should the C library's not be found, no thread is
   started and the call returns EAGAIN.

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
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stdlib.h>

#include "../runtime/host_faults.h"

#pragma weak port_host_fault_stack

typedef int (*port_link_create)(pthread_t *thread, const pthread_attr_t *attributes, void *(*routine)(void *),
	void *argument);

struct port_link_thread_start
{
	void *(*routine)(void *);
	void *argument;
	int library; /* started by a host library, not by the image's code */
};

/* the threads started here, and how many of them the runtime gave an
   alternate stack: those the image's code started, and those a host
   library started inside itself (read by port/link.py's runs and
   link_test.py's check) */
volatile unsigned long port_link_threads_started, port_link_threads_given;
volatile unsigned long port_link_library_threads_started, port_link_library_threads_given;

/* the C library's own pthread_create: the next definition after the image's */
static port_link_create port_link_real_create(void)
{
	static port_link_create volatile found;
	port_link_create real = found;
	if (!real)
	{
		real = (port_link_create)dlsym(RTLD_NEXT, "pthread_create");
		found = real;
	}
	return real;
}

static void *port_link_thread_begin(void *data)
{
	struct port_link_thread_start start = *(struct port_link_thread_start *)data;
	free(data);
	__sync_add_and_fetch(start.library ? &port_link_library_threads_started : &port_link_threads_started, 1);
	if (port_host_fault_stack && port_host_fault_stack())
		__sync_add_and_fetch(start.library ? &port_link_library_threads_given : &port_link_threads_given, 1);
	return start.routine(start.argument);
}

static int port_link_thread_create(int library, pthread_t *thread, const pthread_attr_t *attributes,
	void *(*routine)(void *), void *argument)
{
	port_link_create real = port_link_real_create();
	struct port_link_thread_start *start;
	int result;
	if (!real)
		return EAGAIN;
	start = malloc(sizeof(*start));
	if (!start)
		return real(thread, attributes, routine, argument);
	start->routine = routine;
	start->argument = argument;
	start->library = library;
	result = real(thread, attributes, port_link_thread_begin, start);
	if (result != 0)
		free(start);
	return result;
}

/* the port's own code's calls, by the linker's wrap */
int __wrap_pthread_create(pthread_t *thread, const pthread_attr_t *attributes, void *(*routine)(void *),
	void *argument)
{
	return port_link_thread_create(0, thread, attributes, routine, argument);
}

/* the first and last addresses of the image's code, as the linker names
   them (weak: a linker that gives neither leaves both null) */
extern char __executable_start[] __attribute__((weak));
extern char etext[] __attribute__((weak));

/* a host library's calls, by the dynamic loader's lookup. A call from the
   image's own code (a link without the wrap) is told by where it returns
   to, and counted with the port's own. */
int pthread_create(pthread_t *thread, const pthread_attr_t *attributes, void *(*routine)(void *), void *argument)
{
	char *caller = (char *)__builtin_return_address(0);
	int own = __executable_start && etext && caller >= __executable_start && caller < etext;
	return port_link_thread_create(!own, thread, attributes, routine, argument);
}

#endif
