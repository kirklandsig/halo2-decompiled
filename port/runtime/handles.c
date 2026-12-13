/* port/runtime/handles.c: the runtime's handles and CloseHandle.

   A handle is the runtime's own: an index into a table, as a small
   pointer-sized value that is never NULL and never INVALID_HANDLE_VALUE
   (-1), the two values the game tests for failure (function_136970 for a
   file, function_137000 for a search, async.cpp keeps mutexes and
   semaphores without testing them). The game closes files and searches
   alike with CloseHandle (function_136fc0 closes a search handle with it),
   so one table holds every kind, and each entry carries its own close
   routine. unknown_01cf50.cpp also closes four handles at shutdown that no
   game code sets (NULL): CloseHandle fails on them, as on any bad handle. */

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
};

static struct port_handle_entry port_handles[PORT_HANDLE_COUNT];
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
	long i;
	HANDLE result = NULL;
	pthread_mutex_lock(&port_handle_lock);
	for (i = 0; i < PORT_HANDLE_COUNT; i++)
	{
		if (port_handles[i].kind == PORT_HANDLE_FREE)
		{
			port_handles[i].kind = kind;
			port_handles[i].object = object;
			port_handles[i].close = close;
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

void *port_handle_lookup(HANDLE handle, enum port_handle_kind *kind)
{
	void *object = NULL;
	long i = port_handle_index(handle);
	*kind = PORT_HANDLE_FREE;
	if (i >= 0)
	{
		pthread_mutex_lock(&port_handle_lock);
		*kind = port_handles[i].kind;
		object = port_handles[i].object;
		pthread_mutex_unlock(&port_handle_lock);
	}
	return object;
}

static BOOL port_handle_free(HANDLE handle, enum port_handle_kind kind)
{
	void *object = NULL;
	void (*close)(void *object) = NULL;
	BOOL found = FALSE;
	long i = port_handle_index(handle);
	if (i >= 0)
	{
		pthread_mutex_lock(&port_handle_lock);
		if (port_handles[i].kind != PORT_HANDLE_FREE &&
			(kind == PORT_HANDLE_FREE || port_handles[i].kind == kind))
		{
			object = port_handles[i].object;
			close = port_handles[i].close;
			port_handles[i].kind = PORT_HANDLE_FREE;
			port_handles[i].object = NULL;
			port_handles[i].close = NULL;
			found = TRUE;
		}
		pthread_mutex_unlock(&port_handle_lock);
	}
	if (!found)
	{
		port_set_error(PORT_ERROR_INVALID_HANDLE);
		return FALSE;
	}
	if (close)
		close(object);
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

/* nonzero when the handle was closed (files.cpp's function_136bb0 and the
   copy in unknown_08ca00.cpp test it) */
PORT_EXPORT(CloseHandle, "_CloseHandle@4");
BOOL WINAPI port_CloseHandle(HANDLE object)
{
	return port_handle_close(object);
}
