/* port/runtime/handles.c: the runtime's handles and CloseHandle. One table
   holds the objects of every kind, since the game closes files and searches
   alike, and each entry stores its object's close routine, if any. A handle is a
   place in that table, never NULL and never INVALID_HANDLE_VALUE (-1), the two
   values the game takes for a failure.

   A call holds its object (port_handle_hold) until it is done with it
   (port_handle_drop). Another thread may close the handle meanwhile: it is no
   handle from then on, but the object and its place in the table stay until
   the last call on it has ended. So no call finds its file, semaphore or
   thread freed under it, nor its host file's number given to a file that was
   opened since. port_handle_object gives an object without a hold. It is only
   for an object that no close frees (input.c's gamepads). */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#include <pthread.h>
#include <stdint.h>
#endif

#include "runtime.h"

#define PORT_HANDLE_COUNT 4096
/* a handle's value is this and four times its place: the low two bits are
   clear, as in a console's handle. (The game only stores and compares them) */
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
   closed handle's value need not come back at once. A stale handle fails
   until its place is given out again */
static long port_handle_next;
static pthread_mutex_t port_handle_lock = PTHREAD_MUTEX_INITIALIZER;

/* a handle's place in the table, or -1 for a value that is none */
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

/* An open entry accepts new calls even if other calls already hold it. */
static int port_handle_is_open(enum port_handle_kind kind)
{
	return kind != PORT_HANDLE_FREE && kind != PORT_HANDLE_CLOSED;
}

void *port_handle_hold_any(HANDLE handle, enum port_handle_kind *kind)
{
	void *object = NULL;
	long i = port_handle_index(handle);
	*kind = PORT_HANDLE_FREE;
	if (i >= 0)
	{
		pthread_mutex_lock(&port_handle_lock);
		if (port_handle_is_open(port_handles[i].kind))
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

/* Closes a handle of the requested kind. PORT_HANDLE_FREE accepts any
   open kind. Returns TRUE when new calls can no longer use the handle.
   If a call still holds the object, the last port_handle_drop closes it.
   Returns FALSE and sets the last error for an invalid handle or a
   handle of the wrong kind. */
static BOOL port_handle_free(HANDLE handle, enum port_handle_kind kind)
{
	struct port_handle_entry taken = {PORT_HANDLE_FREE, NULL, NULL, 0};
	BOOL found = FALSE;
	long i = port_handle_index(handle);
	if (i >= 0)
	{
		pthread_mutex_lock(&port_handle_lock);
		if (port_handle_is_open(port_handles[i].kind) && (kind == PORT_HANDLE_FREE || port_handles[i].kind == kind))
		{
			if (port_handles[i].calls)
				port_handles[i].kind = PORT_HANDLE_CLOSED;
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

/* TRUE when the handle was closed: the game asks (file_ref_close, files.cpp) */
PORT_EXPORT(CloseHandle, "_CloseHandle@4");
BOOL WINAPI port_CloseHandle(HANDLE object)
{
	return port_handle_close(object);
}

#ifdef PORT_APP
/* Closes the searches and files left open when the app stops the game.
   All threads that used them have ended, and nothing uses the table
   afterward. An unfinished save in a separate file is discarded and the previous save stays. */
void port_app_files_close(void)
{
	for (int i = 0; i < PORT_HANDLE_COUNT; i++)
	{
		struct port_handle_entry *entry = &port_handles[i];
		/* (by its routine: a thread that ended in a call may have left a
		   closed file with the kind PORT_HANDLE_CLOSED) */
		if (entry->close == port_file_close)
			port_file_abort(entry->object);
		else if (entry->kind == PORT_HANDLE_FIND || entry->kind == PORT_HANDLE_SAVE_FIND ||
			entry->kind == PORT_HANDLE_CONTENT_FIND)
			entry->close(entry->object);
	}
}
#endif
