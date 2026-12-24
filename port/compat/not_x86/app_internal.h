/* Shared by the two native links only. Nothing in this record is given
   to the game. The lock and the message survive the low link. */
#ifndef PORT_APP_INTERNAL_H
#define PORT_APP_INTERNAL_H
#include "app.h"
#include <pthread.h>
#include <sys/types.h>
#include <time.h>

#if defined(__ANDROID__) || defined(PORT_ANDROID_TEST)
#include "../../android/host/screen.h"
struct port_pad_slot
{
	int connected;
	struct port_pad_state state;
	struct port_motors motors;
};
#endif

struct port_session
{
	pthread_mutex_t lock;
	pthread_cond_t changed;
	struct port_progress progress;
	int pause, stop;
	uint64_t began, paused, wall, lost;
	char last[4096];
	char **settings;
#if defined(__ANDROID__) || defined(PORT_ANDROID_TEST)
	port_show *show;
	pthread_mutex_t input;
	struct port_pad_slot pads[4];
	int film, tap;
#endif
};

static inline uint64_t port_now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

typedef void (*port_init)(int, char **, char **);
typedef int (*port_entry)(struct port_session *, port_init *, size_t);
port_entry port_load(port_init **starts, size_t *count);
void port_unload(void);
_Noreturn void port_load_failed(const char *why);

extern struct port_session *session;
extern int finishing;
#include "app_space.h"
extern uintptr_t port_app_heap;
extern size_t port_stack_peak;
extern size_t port_heap_bytes;
void port_app_no_room(const char *what);
void *port_app_mmap(void *, size_t, int, int, int, off_t);
int port_app_mprotect(void *, size_t, int);
void port_request_end(int status);
_Noreturn void port_leave(void);
int port_run(void *(*start)(void *));
int port_app_pthread_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
void *port_app_malloc(size_t);
void port_app_free(void *);
void port_app_frame(void);
#endif
