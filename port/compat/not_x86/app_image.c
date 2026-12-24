/* Native side of the embedded app image. link_arm.py gives references
   in this link alone private names. This file itself calls libc. */
#define _GNU_SOURCE
#include "app_internal.h"
#include "app_calls.h"
#include <dirent.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

struct port_session *session;
static port_init *constructors;
static size_t constructor_count;
static __thread int primary;
extern int port_low_main(int, uint32_t *);
extern const uint32_t __start_game_starts[], __stop_game_starts[];
extern uint32_t game_text __asm__("?g_46fbf0~~3PADA");
char *port_app_text;
extern void port_app_drain(void), port_app_drives_close(void), port_app_files_close(void);
extern void sound_lock(void), sound_unlock(void);
static unsigned playing;
static void (*ends[256])(void);
static size_t end_count;
static int in_main;
FILE *port_app_stderr;
char **port_app_environ;

#ifdef __ANDROID__
#include <android/log.h>
/* Bionic can deliver even one fprintf a field at a time. Keep the
   unbuffered tail for readers, but give logcat a line per record. */
static void log_text(const char *text, int size)
{
	static char line[3800];
	static unsigned used;
	for (int i = 0; i < size; i++)
	{
		line[used++] = text[i];
		if (text[i] == '\n' || used == sizeof(line))
		{
			__android_log_print(ANDROID_LOG_INFO, "halo2-port", "%.*s", (int)used, line);
			used = 0;
		}
	}
}

static int note(void *unused, const char *text, int size)
#else
static ssize_t note(void *unused, const char *text, size_t size)
#endif
{
	(void)unused;
	pthread_mutex_lock(&session->lock);
	size_t room = sizeof(session->last) - 1, old = strlen(session->last);
	size_t add = size < room ? size : room;
	if (old + add > room)
	{
		memmove(session->last, session->last + old + add - room, room - add);
		old = room - add;
	}
	memcpy(session->last + old, text + size - add, add);
	session->last[old + add] = 0;
	pthread_mutex_unlock(&session->lock);
#ifdef __ANDROID__
	log_text(text, size);
#else
	fwrite(text, 1, size, stderr);
#endif
	return size;
}

void port_request_end(int status)
{
	pthread_mutex_lock(&session->lock);
	if (status)
		session->progress.result = status;
	session->stop = 1;
	pthread_cond_broadcast(&session->changed);
	pthread_mutex_unlock(&session->lock);
}

/* The process keeps all its signal actions and alternate stacks. */
int port_host_fault_stack(void) { return 0; }
void port_host_interrupt(void) { port_request_end(0); }

/* start.cpp registers the boundary after the static destructors.
   Neither those destructors nor its process terminator should run. */
int port_app_on_exit(void (*function)(int, void *), void *object)
{
	(void)function;
	(void)object;
	pthread_mutex_lock(&session->lock);
	in_main = 1;
	pthread_mutex_unlock(&session->lock);
	return 0;
}

int port_app_atexit(void (*function)(void))
{
	int error = 0;
	pthread_mutex_lock(&session->lock);
	if (in_main)
	{
		if (end_count == sizeof(ends) / sizeof(*ends))
			error = -1;
		else
			ends[end_count++] = function;
	}
	pthread_mutex_unlock(&session->lock);
	return error;
}

_Noreturn void port_app_exit(int status)
{
	port_request_end(status);
	if (primary)
	{
		pthread_mutex_lock(&session->lock);
		session->progress.state = PORT_STOPPING;
		pthread_cond_broadcast(&session->changed);
		while (end_count)
		{
			void (*finish)(void) = ends[--end_count];
			pthread_mutex_unlock(&session->lock);
			finish();
			pthread_mutex_lock(&session->lock);
		}
		__atomic_store_n(&finishing, 1, __ATOMIC_RELEASE);
		pthread_cond_broadcast(&session->changed);
		pthread_mutex_unlock(&session->lock);
	}
	port_leave();
}

_Noreturn void port_app_abort(void)
{
	fprintf(port_app_stderr, "port app: abort in the game\n");
	port_app_exit(134);
}

unsigned port_app_word(uintptr_t address, const char *place)
{
	if (address > UINT32_MAX)
	{
		fprintf(port_app_stderr, "port app: %s: address %#lx does not fit in four bytes\n", place, address);
		port_app_exit(125);
	}
	return address;
}

/* The game's wall and elapsed clocks omit the pause. Absolute waits
   still have to use the system's clock. */
int port_app_clock_gettime(clockid_t clock, struct timespec *at)
{
	if (clock != CLOCK_MONOTONIC && clock != CLOCK_REALTIME)
		return clock_gettime(clock, at);
	pthread_mutex_lock(&session->lock);
	int error = clock_gettime(clock, at);
	if (!error)
	{
		uint64_t ns = (uint64_t)at->tv_sec * 1000000000 + at->tv_nsec;
		if (session->paused)
			ns = clock == CLOCK_MONOTONIC ? session->paused : session->wall;
		ns -= session->lost;
		at->tv_sec = ns / 1000000000;
		at->tv_nsec = ns % 1000000000;
	}
	pthread_mutex_unlock(&session->lock);
	return error;
}

time_t port_app_time(time_t *out)
{
	struct timespec now;
	port_app_clock_gettime(CLOCK_REALTIME, &now);
	if (out)
		*out = now.tv_sec;
	return now.tv_sec;
}

static struct timespec deadline(const struct timespec *when)
{
	pthread_mutex_lock(&session->lock);
	uint64_t ns = (uint64_t)when->tv_sec * 1000000000 + when->tv_nsec + session->lost;
	pthread_mutex_unlock(&session->lock);
	return (struct timespec){ns / 1000000000, ns % 1000000000};
}

int port_app_pthread_mutex_clocklock(pthread_mutex_t *lock, clockid_t clock, const struct timespec *until)
{
	struct timespec end = deadline(until);
	return pthread_mutex_clocklock(lock, clock, &end);
}

int port_app_pthread_cond_clockwait(pthread_cond_t *cond, pthread_mutex_t *lock, clockid_t clock, const struct timespec *until)
{
	struct timespec end = deadline(until);
	return pthread_cond_clockwait(cond, lock, clock, &end);
}

void port_app_wait(void)
{
	pthread_mutex_lock(&session->lock);
	while (session->paused && !session->stop)
		pthread_cond_wait(&session->changed, &session->lock);
	int done = finishing;
	pthread_mutex_unlock(&session->lock);
	if (done)
		port_leave();
}

int port_app_clock_nanosleep(clockid_t clock, int flags, const struct timespec *when, struct timespec *left)
{
	struct timespec end = flags & TIMER_ABSTIME ? deadline(when) : *when;
	int error = clock_nanosleep(clock, flags, &end, left);
	port_app_wait();
	return error;
}

void port_app_output_begin(void)
{
	pthread_mutex_lock(&session->lock);
	while (session->paused && !session->stop)
		pthread_cond_wait(&session->changed, &session->lock);
	playing++;
	pthread_mutex_unlock(&session->lock);
}

void port_app_output_end(void)
{
	pthread_mutex_lock(&session->lock);
	playing--;
	pthread_cond_broadcast(&session->changed);
	pthread_mutex_unlock(&session->lock);
}

void port_app_frame(void)
{
	pthread_mutex_lock(&session->lock);
	session->progress.frames++;
	if (session->pause && !session->stop)
	{
		pthread_mutex_unlock(&session->lock);
		port_app_drain();
		sound_lock();
		pthread_mutex_lock(&session->lock);
		struct timespec wall;
		clock_gettime(CLOCK_REALTIME, &wall);
		session->wall = (uint64_t)wall.tv_sec * 1000000000 + wall.tv_nsec;
		session->paused = port_now();
		sound_unlock();
		while (playing)
			pthread_cond_wait(&session->changed, &session->lock);
		session->progress.state = PORT_PAUSED;
		pthread_cond_broadcast(&session->changed);
		while (session->pause && !session->stop)
			pthread_cond_wait(&session->changed, &session->lock);
		session->lost += port_now() - session->paused;
		session->paused = 0;
		session->progress.state = PORT_RUNNING;
		pthread_cond_broadcast(&session->changed);
	}
	int stop = session->stop;
	pthread_mutex_unlock(&session->lock);
	if (stop)
		port_app_exit(0);
}

/* The environment belongs to the image, including changes made while
   reading the settings file. Published values live as long as the heap. */
char *port_app_getenv(const char *name)
{
	size_t n = strlen(name);
	for (char **p = __atomic_load_n(&port_app_environ, __ATOMIC_ACQUIRE); *p; p++)
		if (!strncmp(*p, name, n) && (*p)[n] == '=')
			return *p + n + 1;
	return NULL;
}

char *port_app_strndup(const char *s, size_t limit)
{
	size_t n = strnlen(s, limit);
	char *copy = port_app_malloc(n + 1);
	if (copy)
	{
		memcpy(copy, s, n);
		copy[n] = 0;
	}
	return copy;
}

char *port_app_strdup(const char *s)
{
	return port_app_strndup(s, strlen(s));
}

int port_app_setenv(const char *name, const char *value, int replace)
{
	size_t n = strlen(name), count = 0;
	while (port_app_environ[count])
		count++;
	char *old = port_app_getenv(name);
	if (old && !replace)
		return 0;
	char *line = port_app_malloc(n + strlen(value) + 2);
	char **list = port_app_malloc((count + 2) * sizeof(*list));
	if (!line || !list)
		return -1;
	sprintf(line, "%s=%s", name, value);
	for (size_t i = 0; i < count; i++)
		list[i] = old && port_app_environ[i] == old - n - 1 ? line : port_app_environ[i];
	if (!old)
		list[count++] = line;
	list[count] = NULL;
	__atomic_store_n(&port_app_environ, list, __ATOMIC_RELEASE);
	return 0;
}

/* The directory list is the one libc allocation that port code frees
   element by element. Keep both halves of that contract in one heap. */
int port_app_scandir64(const char *path, struct dirent64 ***out, int (*filter)(const struct dirent64 *),
	int (*compare)(const struct dirent64 **, const struct dirent64 **))
{
	struct dirent64 **host, **list;
	int n = scandir64(path, &host, filter, compare);
	if (n < 0)
		return n;
	list = port_app_malloc(n * sizeof(*list));
	int got = 0;
	for (int i = 0; i < n; i++)
	{
		if (list && got == i && (list[i] = port_app_malloc(host[i]->d_reclen)))
		{
			memcpy(list[i], host[i], host[i]->d_reclen);
			got++;
		}
		free(host[i]);
	}
	free(host);
	if (got != n)
	{
		while (got)
			port_app_free(list[--got]);
		port_app_free(list);
		errno = ENOMEM;
		return -1;
	}
	*out = list;
	return n;
}

/* A FILE is opaque to the game. Its low record holds the native stream
   at full width, including for the two formatted input calls. */
struct stream
{
	FILE *file;
	struct stream *next;
};
static struct stream *streams;
extern FILE *port_fopen(const char *, const char *);

struct stream *port_stream_open(const char *name, const char *mode)
{
	FILE *file = port_fopen(name, mode);
	if (!file)
		return NULL;
	struct stream *s = port_app_malloc(sizeof(*s));
	if (!s)
	{
		fclose(file);
		return NULL;
	}
	s->file = file;
	pthread_mutex_lock(&session->lock);
	s->next = streams;
	streams = s;
	pthread_mutex_unlock(&session->lock);
	return s;
}

int port_stream_fclose(struct stream *s)
{
	pthread_mutex_lock(&session->lock);
	struct stream **at = &streams;
	while (*at != s)
		at = &(*at)->next;
	*at = s->next;
	pthread_mutex_unlock(&session->lock);
	int error = fclose(s->file);
	port_app_free(s);
	return error;
}

int port_stream_fflush(struct stream *s) { return s ? fflush(s->file) : 0; }
int port_stream_fseek(struct stream *s, int at, int origin) { return fseek(s->file, at, origin); }
long port_stream_ftell(struct stream *s) { return ftell(s->file); }
char *port_stream_fgets(char *p, int n, struct stream *s) { return fgets(p, n, s->file); }
size_t port_stream_fread(void *p, size_t n, size_t count, struct stream *s) { return fread(p, n, count, s->file); }
size_t port_stream_fwrite(const void *p, size_t n, size_t count, struct stream *s) { return fwrite(p, n, count, s->file); }

int port_app_fflush(FILE *file)
{
	return fflush(file ? file : port_app_stderr);
}

/* MAP_FIXED is used only to change the backing of a reservation.
   Record the original spans, never infer ownership from an address. */
static struct mapping
{
	void *start;
	size_t size;
	struct mapping *next;
} *maps;
static pthread_mutex_t map_lock = PTHREAD_MUTEX_INITIALIZER;

int port_app_mprotect(void *start, size_t size, int prot)
{
	if ((prot & PROT_WRITE) && (prot & PROT_EXEC))
	{
		errno = EACCES;
		return -1;
	}
	return mprotect(start, size, prot);
}

void *port_app_mmap(void *start, size_t size, int prot, int flags, int fd, off_t offset)
{
	if ((prot & PROT_WRITE) && (prot & PROT_EXEC))
	{
		errno = EACCES;
		return MAP_FAILED;
	}
	pthread_mutex_lock(&map_lock);
	void *result = MAP_FAILED;
	if (flags & MAP_FIXED)
	{
		errno = EINVAL;
		for (struct mapping *m = maps; m; m = m->next)
			if (m->size >= size && (uintptr_t)start - (uintptr_t)m->start <= m->size - size)
			{
				result = mmap(start, size, prot, flags, fd, offset);
				break;
			}
	}
	else
	{
		struct mapping *m = malloc(sizeof(*m));
		if (m)
		{
			result = mmap(start, size, prot, flags & ~MAP_FIXED_NOREPLACE, fd, offset);
			if (result != MAP_FAILED && (flags & MAP_FIXED_NOREPLACE) && result != start)
			{
				munmap(result, size);
				result = MAP_FAILED;
				errno = EEXIST;
			}
			if (result == MAP_FAILED)
				free(m);
			else
			{
				*m = (struct mapping){result, size, maps};
				maps = m;
				pthread_mutex_lock(&session->lock);
				session->progress.mappings++;
				pthread_mutex_unlock(&session->lock);
			}
		}
	}
	pthread_mutex_unlock(&map_lock);
	return result;
}

int port_app_munmap(void *start, size_t size)
{
	pthread_mutex_lock(&map_lock);
	struct mapping **at = &maps;
	while (*at && ((*at)->start != start || (*at)->size != size))
		at = &(*at)->next;
	int error = -1;
	if (*at && !(error = munmap(start, size)))
	{
		struct mapping *m = *at;
		*at = m->next;
		free(m);
		pthread_mutex_lock(&session->lock);
		session->progress.mappings--;
		pthread_mutex_unlock(&session->lock);
	}
	pthread_mutex_unlock(&map_lock);
	return error;
}

static void *game(void *unused)
{
	(void)unused;
	primary = 1;
	static char name[] = "game";
	char *args[] = {name, NULL};
	uint32_t words[] = {PORT_APP_WORD(name), 0};
	for (size_t i = 0; i < constructor_count; i++)
		constructors[i](1, args, port_app_environ);
	/* A native pointer store here would also clear the following
	   game word. Transfer only the address, after the native initializers. */
	if (port_app_text)
		game_text = port_app_word((uintptr_t)port_app_text, "g_46fbf0");
	for (const uint32_t *p = __start_game_starts; p < __stop_game_starts; p++)
		if (*p)
			((void (*)(void))(uintptr_t)*p)();
	pthread_mutex_lock(&session->lock);
	session->progress.state = PORT_RUNNING;
	int stop = session->stop;
	pthread_mutex_unlock(&session->lock);
	port_app_exit(stop ? 0 : port_low_main(1, words));
}

void port_app_no_room(const char *what)
{
	char map[3200];
	port_low_map_text(map, sizeof(map));
	fprintf(port_app_stderr, "port app: no room for %s%s\n", what, map);
}

int port_image_start(struct port_session *host, port_init *starts, size_t count)
{
	int result = 125;
	session = host;
	constructors = starts;
	constructor_count = count;
#ifdef __ANDROID__
	port_app_stderr = funopen(NULL, NULL, note, NULL, NULL);
#else
	port_app_stderr = fopencookie(NULL, "w", (cookie_io_functions_t){.write = note});
#endif
	if (!port_app_stderr)
		return 125;
	setvbuf(port_app_stderr, NULL, _IONBF, 0);
	size_t n = 0;
	while (host->settings[n])
		n++;
	port_app_environ = port_app_malloc((n + 1) * sizeof(char *));
	if (!port_app_environ)
		goto done;
	for (size_t i = 0; i < n; i++)
		if (!(port_app_environ[i] = port_app_strdup(host->settings[i])))
			goto done;
	port_app_environ[n] = NULL;
	result = port_run(game);
	fprintf(port_app_stderr, "port app: heap %zu bytes, stacks peak %zu bytes with guards\n",
		port_heap_bytes, port_stack_peak);
	while (streams)
		port_stream_fclose(streams);
	port_app_files_close();
	port_app_drives_close();
done:
#ifdef __ANDROID__
	/* The low executable has no crtend. Release compiler-rt's emulated
	   TLS key after all its workers have gone, before unmapping it. */
	extern void __emutls_unregister_key(void);
	__emutls_unregister_key();
#endif
	while (maps)
	{
		if (port_app_munmap(maps->start, maps->size))
		{
			fprintf(port_app_stderr, "port app: cannot release %p\n", maps->start);
			result = 125;
			break;
		}
	}
	fprintf(port_app_stderr, "port app: ended with status %d\n", result);
	fclose(port_app_stderr);
	pthread_mutex_lock(&host->lock);
	host->progress.nanoseconds = port_now() - host->began - host->lost;
	pthread_mutex_unlock(&host->lock);
	return result;
}
