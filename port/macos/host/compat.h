/* port/macos/host/compat.h: forced into each of the port's C files built for the Mac. It gives them the few Linux calls
   they use, and keeps what they hand the game inside the window: heap blocks and thread stacks. */
#ifndef PORT_MACOS_COMPAT_H
#define PORT_MACOS_COMPAT_H
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "window.h"

#define st_mtim st_mtimespec
#define st_atim st_atimespec
#define st_ctim st_ctimespec

#define PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP PTHREAD_RECURSIVE_MUTEX_INITIALIZER
#ifndef TIMER_ABSTIME
#define TIMER_ABSTIME 1
#endif
int port_mac_clock_nanosleep(clockid_t, int, const struct timespec *, struct timespec *);
int port_mac_getcpuclockid(pthread_t, clockid_t *);
#define clock_nanosleep port_mac_clock_nanosleep
#define pthread_getcpuclockid port_mac_getcpuclockid
int port_mac_cond_clockwait(pthread_cond_t *, pthread_mutex_t *, clockid_t, const struct timespec *);
int port_mac_mutex_clocklock(pthread_mutex_t *, clockid_t, const struct timespec *);
int port_mac_fallocate(int, int, long long, long long);
int port_mac_thread_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
void *port_mac_realloc(void *, size_t);
char *port_mac_strdup(const char *);
#define pthread_cond_clockwait port_mac_cond_clockwait
void *port_mac_dlopen(const char *, int);
#define dlopen port_mac_dlopen
/* glibc's: hand freed memory back to the system */
static inline int malloc_trim(size_t keep) { (void)keep; return 0; }
#define pthread_mutex_clocklock port_mac_mutex_clocklock
#define fallocate port_mac_fallocate
#define pthread_create port_mac_thread_create
void *port_mac_malloc(size_t);
void *port_mac_calloc(size_t, size_t);
/* by name alone, so that free handed on as a function is the window's too */
#define malloc port_mac_malloc
#define calloc port_mac_calloc
#define realloc port_mac_realloc
#define free window_free
#undef strdup
#define strdup port_mac_strdup
#endif
