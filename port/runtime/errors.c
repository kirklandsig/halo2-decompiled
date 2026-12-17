/* port/runtime/errors.c: the last error (GetLastError, SetLastError), kept
   per thread, and the console error for a host errno.

   The game reads the last error after a failed call and compares it with a
   few codes (files.cpp's function_136970 switch: file and path not found,
   invalid drive, access denied, sharing violation, invalid name;
   content_find_next: no more files; file_ref_read sets end of file
   itself), and it clears it with SetLastError(0) after logging. It never
   reads it after a call that worked, except the file copy in
   unknown_2accd0.cpp (see SetFilePointer in files.c). */

#ifdef _WIN32
#include "host_windows.h" /* errno and a per-thread slot on Windows */
#else
#include <errno.h>
#endif

#include "runtime.h"

#ifdef _WIN32
/* a thread-local variable needs the static part of Microsoft's C library
   on Windows; a slot of the host's thread values does not */
static long port_error_slot = -1;
static pthread_once_t port_error_once = PTHREAD_ONCE_INIT;

static void port_error_slot_make(void)
{
	port_error_slot = port_host_thread_slot();
}

static DWORD port_error_get(void)
{
	pthread_once(&port_error_once, port_error_slot_make);
	return port_error_slot < 0 ? 0 : (DWORD)(uintptr_t)port_host_thread_value(port_error_slot);
}

static void port_error_put(DWORD error)
{
	pthread_once(&port_error_once, port_error_slot_make);
	if (port_error_slot >= 0)
		port_host_set_thread_value(port_error_slot, (void *)(uintptr_t)error);
}
#else
static __thread DWORD port_last_error;

static DWORD port_error_get(void)
{
	return port_last_error;
}

static void port_error_put(DWORD error)
{
	port_last_error = error;
}
#endif

void port_set_error(DWORD error)
{
	port_error_put(error);
}

DWORD port_error_from_errno(int e, int directory_exists)
{
	switch (e)
	{
	case ENOENT:
		/* function_136970 tells the two apart */
		return directory_exists ? ERROR_FILE_NOT_FOUND : ERROR_PATH_NOT_FOUND;
	case ENOTDIR:
		return ERROR_PATH_NOT_FOUND;
	case EACCES:
	case EPERM:
	case EROFS:
	case EISDIR:
		return ERROR_ACCESS_DENIED;
	case ENAMETOOLONG:
		return ERROR_INVALID_NAME;
	default:
		return PORT_ERROR_HOST(e);
	}
}

PORT_EXPORT(GetLastError, "_GetLastError@0");
DWORD WINAPI port_GetLastError(void)
{
	return port_error_get();
}

PORT_EXPORT(SetLastError, "_SetLastError@4");
void WINAPI port_SetLastError(DWORD error)
{
	port_error_put(error);
}
