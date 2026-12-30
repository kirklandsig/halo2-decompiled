/* Run the embedded game without changing the host process. link_arm.py
   redirects the game's libc calls here. Those on threads are in
   app_threads.c. Its environment, streams and mappings belong to one run
   and are released before the image goes.
   This file also keeps the end of the game's log for the host (note) and
   the lines that are to stay (port_app_keep). Two headers are parts of it:
   app_clock.h has the clocks and the pause, app_mappings.h the mappings.
   Begin with port_image_start, the last function. It has the function game
   run on a stack below 4 GB and then releases what the run leaves. */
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
extern void port_window_on_close(void); /* port/window/window.c: the close of a PC's window */
static void (*ends[256])(void);
static size_t end_count;
static int in_main;
FILE *port_app_stderr;
char **port_app_environ;

static void keep_tail(const char *text, size_t size)
{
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
}

#ifdef __ANDROID__
#include <android/log.h>
/* Send text to logcat, a line per record. Bionic can deliver even one
   fprintf a field at a time, so collect a line until it ends or fills the
   buffer. The tail for readers stays unbuffered. */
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
{
	(void)unused;
	keep_tail(text, size);
	log_text(text, size);
	return size;
}

static FILE *open_log(void) { return funopen(NULL, NULL, note, NULL, NULL); }
static void log_report(const char *text) { log_text(text, strlen(text)); }

static void finish_graphics(void)
{
	extern void port_vulkan_end(void);
	/* The app omits the desktop exit hook. Join the compiler and
	   save its work before the other workers are told to leave. */
	port_vulkan_end();
}

static void release_thread_key(void)
{
	/* The low executable has no crtend. Release compiler-rt's emulated
	   TLS key after all its workers have gone, before unmapping it. */
	extern void __emutls_unregister_key(void);
	__emutls_unregister_key();
}
#else
static ssize_t note(void *unused, const char *text, size_t size)
{
	(void)unused;
	keep_tail(text, size);
	fwrite(text, 1, size, stderr);
	return size;
}

static FILE *open_log(void) { return fopencookie(NULL, "w", (cookie_io_functions_t){.write = note}); }
static void log_report(const char *text) { fputs(text, stderr); }
static void finish_graphics(void) {}
static void release_thread_key(void) {}
#endif

/* Keep the latest full lines on each subject for the player's report,
   even after they scroll out of the log. They also go to the host's log,
   but not to the tail that keep_tail holds. */
void port_app_keep(enum port_app_kept about, const char *text)
{
	struct port_kept_lines *kept = &session->kept;
	pthread_mutex_lock(&session->lock);
	if (about == PORT_KEPT_SOUND)
		snprintf(kept->sound, sizeof(kept->sound), "%s", text);
	else if (about == PORT_KEPT_FILMS)
		snprintf(kept->films, sizeof(kept->films), "%s", text);
	else
		snprintf(kept->packs, sizeof(kept->packs), "%s", text);
	pthread_mutex_unlock(&session->lock);
	flockfile(port_app_stderr);
	log_report(text);
	funlockfile(port_app_stderr);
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

/* Takes the place of on_exit. It registers nothing, returns 0 and notes
   that main has begun: port_app_atexit keeps only the functions that come
   after that. port/link/start.cpp makes this call first in main, when the
   static destructors are registered, and passes the function that ends the
   process. Neither those destructors nor that function should run. */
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
	if (!primary)
	{
		/* The primary thread may be waiting for work we cannot finish. */
		pthread_mutex_lock(&session->lock);
		session->worker_failed = 1;
		session->progress.state = PORT_STOPPING;
		__atomic_store_n(&finishing, 1, __ATOMIC_RELEASE);
		pthread_cond_broadcast(&session->changed);
		pthread_mutex_unlock(&session->lock);
		port_leave();
	}
	finish_graphics();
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
	port_leave();
}

enum { PORT_APP_ABORTED = 134 };	/* the status of a process that abort ends */

_Noreturn void port_app_abort(void)
{
	fprintf(port_app_stderr, "port app: abort in the game\n");
	port_app_exit(PORT_APP_ABORTED);
}

unsigned port_app_word(uintptr_t address, const char *place)
{
	if (address > UINT32_MAX)
	{
		fprintf(port_app_stderr, "port app: %s: address %#lx does not fit in four bytes\n", place, address);
		port_app_exit(PORT_APP_FAILURE);
	}
	return address;
}

#include "app_clock.h"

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

/* Does what scandir64 does and puts the list and its entries into the
   game's heap. Returns -1 with ENOMEM if they do not fit.
   The directory list is the one libc allocation that port code frees
   element by element. Keep both halves of that contract in one heap. */
int port_app_scandir64(const char *path, struct dirent64 ***out, int (*filter)(const struct dirent64 *),
	int (*compare)(const struct dirent64 **, const struct dirent64 **))
{
	struct dirent64 **host, **list;
	int count = scandir64(path, &host, filter, compare);
	if (count < 0)
		return count;
	list = port_app_malloc(count * sizeof(*list));
	int copied = 0;
	for (int i = 0; i < count; i++)
	{
		if (list && copied == i && (list[i] = port_app_malloc(host[i]->d_reclen)))
		{
			memcpy(list[i], host[i], host[i]->d_reclen);
			copied++;
		}
		free(host[i]);
	}
	free(host);
	if (copied != count)
	{
		while (copied)
			port_app_free(list[--copied]);
		port_app_free(list);
		errno = ENOMEM;
		return -1;
	}
	*out = list;
	return count;
}

/* What the game gets for a FILE, which is opaque to it. This low record
   holds the native stream at full width. file must stay the first field:
   port_values_fscanf (../runtime/print.h) reads it there. */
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

#include "app_mappings.h"

/* Run both sets of constructors on the low stack before main. */
static void *game(void *unused)
{
	(void)unused;
	primary = 1;
	static char name[] = "game";
	char *args[] = {name, NULL};
	uint32_t words[] = {PORT_APP_WORD(name), 0};
	for (size_t i = 0; i < constructor_count; i++)
		constructors[i](1, args, port_app_environ);
	/* port/library/startup.c sets one text of the physics library.
	   link_arm.py has it write to port_app_text and not to game_text.
	   A native pointer store here would also clear the following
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

/* Copy the settings below 4 GB, where the game can read them. Return 0 if
   there is no room for them. */
static int copy_environment(char **settings)
{
	size_t n = 0;
	while (settings[n])
		n++;
	port_app_environ = port_app_malloc((n + 1) * sizeof(char *));
	if (!port_app_environ)
		return 0;
	for (size_t i = 0; i < n; i++)
		if (!(port_app_environ[i] = port_app_strdup(settings[i])))
			return 0;
	port_app_environ[n] = NULL;
	return 1;
}

static void close_files(void)
{
	while (streams)
		port_stream_fclose(streams);
	port_app_files_close();
	port_app_drives_close();
}

/* Give every mapping back to the system. Return 0 at the first one that
   cannot be released, and leave the rest. */
static int release_mappings(void)
{
	while (maps)
		if (port_app_munmap(maps->start, maps->size))
		{
			fprintf(port_app_stderr, "port app: cannot release %p\n", maps->start);
			return 0;
		}
	return 1;
}

int port_image_start(struct port_session *host, port_init *starts, size_t count)
{
	int result = PORT_APP_FAILURE;
	session = host;
	constructors = starts;
	constructor_count = count;
	port_app_stderr = open_log();
	if (!port_app_stderr)
		return PORT_APP_FAILURE;
	setvbuf(port_app_stderr, NULL, _IONBF, 0);
	if (copy_environment(host->settings))
	{
		result = port_run(game);
		fprintf(port_app_stderr, "port app: heap %zu bytes, stacks peak %zu bytes with guards\n",
			port_heap_bytes, port_stack_peak);
		close_files();
	}
	release_thread_key();
	if (!release_mappings())
		result = PORT_APP_FAILURE;
	fprintf(port_app_stderr, "port app: ended with status %d\n", result);
	fclose(port_app_stderr);
	pthread_mutex_lock(&host->lock);
	host->progress.nanoseconds = port_monotonic_ns() - host->began - host->paused_duration;
	pthread_mutex_unlock(&host->lock);
	return result;
}
