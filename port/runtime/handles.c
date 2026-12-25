/* port/runtime/handles.c: the runtime's handles and CloseHandle.

   A handle is the runtime's own: an index into a table, as a small
   pointer-sized value that is never NULL and never INVALID_HANDLE_VALUE
   (-1), the two values the game tests for failure (file_ref_open for a
   file, file_search_next for a search, async.cpp keeps mutexes and
   semaphores without testing them). The game closes files and searches
   alike with CloseHandle (file_search_end closes a search handle with it),
   so one table holds every kind, and each entry carries its own close
   routine. render_device.cpp also closes four handles at shutdown that no
   game code sets (NULL): CloseHandle fails on them, as on any bad handle.

   A call on an object holds it (port_handle_hold) until it is done with it
   (port_handle_drop). A handle closed meanwhile by another thread is no
   handle from then on, but its object stays, and its place in the table
   stays taken, until the last call on it ends: the call never finds its
   file, semaphore or thread freed under it, nor its host file's number
   given to a file opened since. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#include <pthread.h>
#include <stdint.h>
#endif

#include "runtime.h"

#define PORT_HANDLE_COUNT 4096
/* handle value = base + index * 4, the low two bits clear as a console
   handle's are (the port's own choice; the game only stores and compares
   handles) */
#define PORT_HANDLE_BASE 0x1000u

struct port_handle_entry
{
	enum port_handle_kind kind;
	void *object;
	void (*close)(void *object);
	int calls; /* the calls that hold the object now */
};

static struct port_handle_entry port_handles[PORT_HANDLE_COUNT];
/* where the search for a free place starts: past the last one given, so a
   closed handle's value comes back only after the rest of the table, and a
   stale handle fails instead of reaching the object opened next */
static long port_handle_next;
static pthread_mutex_t port_handle_lock = PTHREAD_MUTEX_INITIALIZER;

static long port_handle_index(HANDLE handle)
{
	uintptr_t value = (uintptr_t)handle;
	if (value < PORT_HANDLE_BASE || (value & 3) != 0)
		return -1;
	value = (value - PORT_HANDLE_BASE) / 4;
	if (value >= PORT_HANDLE_COUNT)
		return -1;
	return (long)value;
}

HANDLE port_handle_new(enum port_handle_kind kind, void *object, void (*close)(void *object))
{
	long n;
	HANDLE result = NULL;
	pthread_mutex_lock(&port_handle_lock);
	for (n = 0; n < PORT_HANDLE_COUNT; n++)
	{
		long i = (port_handle_next + n) % PORT_HANDLE_COUNT;
		if (port_handles[i].kind == PORT_HANDLE_FREE)
		{
			port_handles[i].kind = kind;
			port_handles[i].object = object;
			port_handles[i].close = close;
			port_handles[i].calls = 0;
			port_handle_next = i + 1;
			result = (HANDLE)(uintptr_t)(PORT_HANDLE_BASE + (uintptr_t)i * 4);
			break;
		}
	}
	pthread_mutex_unlock(&port_handle_lock);
	if (!result)
		port_set_error(PORT_ERROR_NOT_ENOUGH_MEMORY);
	return result;
}

void *port_handle_object(HANDLE handle, enum port_handle_kind kind)
{
	void *object = NULL;
	long i = port_handle_index(handle);
	if (i >= 0)
	{
		pthread_mutex_lock(&port_handle_lock);
		if (port_handles[i].kind == kind)
			object = port_handles[i].object;
		pthread_mutex_unlock(&port_handle_lock);
	}
	if (!object)
		port_set_error(PORT_ERROR_INVALID_HANDLE);
	return object;
}

void *port_handle_hold_any(HANDLE handle, enum port_handle_kind *kind)
{
	void *object = NULL;
	long i = port_handle_index(handle);
	*kind = PORT_HANDLE_FREE;
	if (i >= 0)
	{
		pthread_mutex_lock(&port_handle_lock);
		if (port_handles[i].kind != PORT_HANDLE_FREE && port_handles[i].kind != PORT_HANDLE_CLOSED)
		{
			*kind = port_handles[i].kind;
			object = port_handles[i].object;
			port_handles[i].calls++;
		}
		pthread_mutex_unlock(&port_handle_lock);
	}
	return object;
}

void *port_handle_hold(HANDLE handle, enum port_handle_kind kind)
{
	enum port_handle_kind found;
	void *object = port_handle_hold_any(handle, &found);
	if (found == kind)
		return object;
	if (found != PORT_HANDLE_FREE)
		port_handle_drop(handle);
	port_set_error(PORT_ERROR_INVALID_HANDLE);
	return NULL;
}

/* takes an entry's object out and frees its place, under the lock; the
   caller runs the close routine once the lock is free */
static void port_handle_empty(struct port_handle_entry *entry, struct port_handle_entry *taken)
{
	*taken = *entry;
	entry->kind = PORT_HANDLE_FREE;
	entry->object = NULL;
	entry->close = NULL;
}

void port_handle_drop(HANDLE handle)
{
	struct port_handle_entry taken = {PORT_HANDLE_FREE, NULL, NULL, 0};
	long i = port_handle_index(handle);
	if (i < 0)
		return;
	pthread_mutex_lock(&port_handle_lock);
	if (--port_handles[i].calls == 0 && port_handles[i].kind == PORT_HANDLE_CLOSED)
		port_handle_empty(&port_handles[i], &taken);
	pthread_mutex_unlock(&port_handle_lock);
	if (taken.close)
		taken.close(taken.object);
}

static BOOL port_handle_free(HANDLE handle, enum port_handle_kind kind)
{
	struct port_handle_entry taken = {PORT_HANDLE_FREE, NULL, NULL, 0};
	BOOL found = FALSE;
	long i = port_handle_index(handle);
	if (i >= 0)
	{
		pthread_mutex_lock(&port_handle_lock);
		if (port_handles[i].kind != PORT_HANDLE_FREE && port_handles[i].kind != PORT_HANDLE_CLOSED &&
			(kind == PORT_HANDLE_FREE || port_handles[i].kind == kind))
		{
			if (port_handles[i].calls)
				port_handles[i].kind = PORT_HANDLE_CLOSED; /* the last call on it closes it */
			else
				port_handle_empty(&port_handles[i], &taken);
			found = TRUE;
		}
		pthread_mutex_unlock(&port_handle_lock);
	}
	if (!found)
	{
		port_set_error(PORT_ERROR_INVALID_HANDLE);
		return FALSE;
	}
	if (taken.close)
		taken.close(taken.object);
	return TRUE;
}

BOOL port_handle_close(HANDLE handle)
{
	return port_handle_free(handle, PORT_HANDLE_FREE);
}

BOOL port_handle_close_kind(HANDLE handle, enum port_handle_kind kind)
{
	return port_handle_free(handle, kind);
}

/* nonzero when the handle was closed (files.cpp's file_ref_close and the
   copy in online_daily_message.cpp test it) */
PORT_EXPORT(CloseHandle, "_CloseHandle@4");
BOOL WINAPI port_CloseHandle(HANDLE object)
{
	return port_handle_close(object);
}

#ifdef PORT_APP
/* Only after joining all the users. Drop the searches and files still
   open when the host stopped the game at a frame boundary. */
void port_app_files_close(void)
{
	for (int i = 0; i < PORT_HANDLE_COUNT; i++)
	{
		struct port_handle_entry *entry = &port_handles[i];
		/* A last holder may have left without dropping a closed handle. */
		if (entry->close == port_file_close)
			port_file_abort(entry->object);
		else if (entry->kind == PORT_HANDLE_FIND || entry->kind == PORT_HANDLE_SAVE_FIND ||
			entry->kind == PORT_HANDLE_CONTENT_FIND)
			entry->close(entry->object);
	}
}
#endif
