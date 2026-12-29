/* port/runtime/errors.c: the last error (GetLastError, SetLastError), kept
   per thread, and the console error for a host errno.

   The game reads the last error after a failed call and compares it with a
   few codes (files.cpp's file_ref_open switch: file and path not found,
   invalid drive, access denied, sharing violation, invalid name;
   content_find_next: no more files; file_ref_read sets end of file
   itself). It often clears it with SetLastError(0) after reading it.
   The file copy in saved_game_file_tasks.cpp checks the last error
   to tell whether a seek worked (see SetFilePointer in files.c). */

#ifdef _WIN32
#include "host_windows.h" /* errno on Windows */
#else
#include <errno.h>
#endif

#include "runtime.h"

static __thread DWORD port_last_error;

void port_set_error(DWORD error)
{
	port_last_error = error;
}

DWORD port_error_from_errno(int e, int directory_exists)
{
	switch (e)
	{
	case ENOENT:
		/* file_ref_open tells the two apart */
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
	return port_last_error;
}

PORT_EXPORT(SetLastError, "_SetLastError@4");
void WINAPI port_SetLastError(DWORD error)
{
	port_set_error(error);
}
