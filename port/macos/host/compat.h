/* port/macos/host/compat.h: gives the port's shared C files their Linux calls on the Mac and keeps heap blocks and
   thread stacks inside the game's address window. The Mac build puts this header in front of those files.
   compat.c has most of the calls. */
#ifndef PORT_MACOS_COMPAT_H
#define PORT_MACOS_COMPAT_H
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>

#include "window.h"

/* ---- names the Mac has for the same thing ---- */

#define st_mtim st_mtimespec
#define st_atim st_atimespec
#define st_ctim st_ctimespec
#define PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP PTHREAD_RECURSIVE_MUTEX_INITIALIZER
#ifndef TIMER_ABSTIME
#define TIMER_ABSTIME 1
#endif
/* a thread's number. The Mac's call of that name is about users: it answers every thread with the same -1 */
#undef SYS_gettid
#define SYS_gettid SYS_thread_selfid

/* ---- Linux's calls ---- */

int port_mac_clock_nanosleep(clockid_t, int, const struct timespec *, struct timespec *);
int port_mac_getcpuclockid(pthread_t, clockid_t *);
int port_mac_cond_clockwait(pthread_cond_t *, pthread_mutex_t *, clockid_t, const struct timespec *);
int port_mac_mutex_clocklock(pthread_mutex_t *, clockid_t, const struct timespec *);
int port_mac_fallocate(int, int, long long, long long);
void *port_mac_dlopen(const char *, int);
#define clock_nanosleep port_mac_clock_nanosleep
#define pthread_getcpuclockid port_mac_getcpuclockid
#define pthread_cond_clockwait port_mac_cond_clockwait
#define pthread_mutex_clocklock port_mac_mutex_clocklock
#define fallocate port_mac_fallocate
#define dlopen port_mac_dlopen
/* glibc's call to hand freed memory back to the system does nothing here */
static inline int malloc_trim(size_t keep) { (void)keep; return 0; }

/* ---- threads and blocks inside the window ---- */

int port_mac_thread_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
int port_mac_thread_join(pthread_t, void **);
int port_mac_thread_detach(pthread_t);
void *port_mac_malloc(size_t);
void *port_mac_calloc(size_t, size_t);
void *port_mac_realloc(void *, size_t);
char *port_mac_strdup(const char *);
#define pthread_create port_mac_thread_create
#define pthread_join port_mac_thread_join
#define pthread_detach port_mac_thread_detach
/* by name alone, so that free handed on as a function is the window's too */
#define malloc port_mac_malloc
#define calloc port_mac_calloc
#define realloc port_mac_realloc
#define free window_free
#undef strdup
#define strdup port_mac_strdup
#endif
