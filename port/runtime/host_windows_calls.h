/* port/runtime/host_windows_calls.h: what the files of the Windows host layer
   share (host_windows*.c): the system's and the C library's calls that more
   than one of them makes, and the constants those calls take. _beginthread is
   here too, for host_windows.c alone. port_time_from_units turns the system's
   file times into seconds since 1970.
   Every Windows call declared here or in those files has a name that the game
   does not use (host_windows.h says why).
   gamepad_windows.c, gamepad_reports.c and gamepad_reports_send.c include this
   header too. */
#ifndef PORT_HOST_WINDOWS_CALLS_H
#define PORT_HOST_WINDOWS_CALLS_H

#include "host_windows.h"

/* ---- the system's (kernel32.dll, ntdll.dll; standard calls) ---- */

#define PORT_IMPORT __declspec(dllimport)

PORT_IMPORT void __stdcall AcquireSRWLockExclusive(void **lock);
PORT_IMPORT void __stdcall ReleaseSRWLockExclusive(void **lock);
PORT_IMPORT unsigned long __stdcall SleepEx(unsigned long milliseconds, int alertable);
PORT_IMPORT int __stdcall MultiByteToWideChar(unsigned int code_page, unsigned long flags, const char *text,
	int length, unsigned short *wide, int wide_length);
PORT_IMPORT int __stdcall WideCharToMultiByte(unsigned int code_page, unsigned long flags, const unsigned short *wide,
	int wide_length, char *text, int size, const char *instead, int *used_instead);
PORT_IMPORT unsigned long __stdcall GetModuleFileNameW(void *module, unsigned short *name, unsigned long size);
PORT_IMPORT void *__stdcall CreateFileW(const unsigned short *path, unsigned long access, unsigned long share,
	void *security, unsigned long disposition, unsigned long flags, void *template_file);
/* Arguments of CreateFileW: the rights to read and to write, sharing with
   readers, writers and deletes, and opening only a file that exists.
   PORT_INVALID_HANDLE is what it returns when it fails. */
#define PORT_ACCESS_READ 0x80000000ul
#define PORT_ACCESS_WRITE 0x40000000ul
#define PORT_SHARE_ALL 7ul
#define PORT_OPEN_EXISTING 3ul
#define PORT_INVALID_HANDLE ((void *)(intptr_t)-1)
/* a handle is closed, and the system's last error read, through ntdll.dll,
   since CloseHandle and GetLastError are among the runtime's own names. A
   text window's handle is not for NtClose (port_console_close, host_windows.c) */
PORT_IMPORT long __stdcall NtClose(void *handle);
PORT_IMPORT unsigned long __stdcall RtlGetLastWin32Error(void);

typedef void (__stdcall *port_library_call)(void);
PORT_IMPORT void *__stdcall LoadLibraryA(const char *name);
PORT_IMPORT port_library_call __stdcall GetProcAddress(void *library, const char *name);

/* ---- the system's file times ---- */

/* the date 1970-01-01 as the system counts it: in units of 100 ns since
   1601-01-01 */
#define PORT_UNIX_EPOCH_UNITS 116444736000000000LL

/* Converts Windows time in 100-nanosecond units since January 1, 1601
   to seconds and nanoseconds since January 1, 1970. Before 1970 the
   seconds are negative and the nanoseconds still count up from zero. */
static inline void port_time_from_units(struct timespec *time, uint64_t units)
{
	time->tv_sec = (int64_t)(units / 10000000u) - PORT_UNIX_EPOCH_UNITS / 10000000;
	time->tv_nsec = (long)(units % 10000000u) * 100;
}

/* ---- the C library's ---- */

intptr_t __cdecl _get_osfhandle(int handle);
uintptr_t __cdecl _beginthread(void(__cdecl *routine)(void *), unsigned int stack_size, void *argument);

#endif
