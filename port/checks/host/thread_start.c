/* port/checks/host/thread_start.c: port/link/thread_start.c for a program
   built with the address checker (port/checks/run.py gives it to
   port/link.py in that file's place; no other program is made of it).

   port/link/thread_start.c starts each thread with "the next
   pthread_create after the image's own", which is the C library's. In a
   checked program the checker has one too, inside the image, and it must
   see every thread begin: it gives the thread its record, its stack's ends
   and the memory for the variables of functions that have returned. A
   thread started past it has none of these, so a fault there is reported
   without its stack and a use of a returned function's variable is not
   seen at all. So the next one is the checker's here; the checker then
   calls the C library's itself. Everything else is the file as it is. */

#ifdef __linux__

#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <string.h>

/* the checker's own entry; weak, so the file also builds without it */
extern int __interceptor_pthread_create(pthread_t *thread, const pthread_attr_t *attributes,
	void *(*routine)(void *), void *argument) __attribute__((weak));

static void *port_checks_next(void *handle, const char *name)
{
	if (__interceptor_pthread_create && strcmp(name, "pthread_create") == 0)
		return (void *)__interceptor_pthread_create;
	return dlsym(handle, name);
}

#define dlsym port_checks_next

#endif

#include "../../link/thread_start.c"
