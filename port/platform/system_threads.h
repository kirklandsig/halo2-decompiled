/* port: threads, mutexes, semaphores, waits, closing a handle, the last
   error, the tick count and the clock of the console's system services, as
   the game calls them.
   Part of the platform layer's xtl.h; port/runtime has the calls.

   Calls whose result the game never reads are declared void. The game
   declares the performance counter calls itself (with __int64 counts), so
   they are not declared here. The game uses no critical sections. */
#ifndef PORT_SYSTEM_THREADS_H
#define PORT_SYSTEM_THREADS_H

#include "system_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* a thread's entry point: async_thread_proc takes a pointer and returns a DWORD */
typedef DWORD (__stdcall *port_thread_routine)(void *parameter);

/* threads (async.cpp requests a 0x4000-byte stack and priority 1;
   the port enlarges the stack and ignores priority) */
HANDLE WINAPI CreateThread(void *security, DWORD stack_size, port_thread_routine routine, void *parameter,
	DWORD flags, DWORD *thread_id);
void WINAPI SetThreadPriority(HANDLE thread, int priority);
DWORD WINAPI GetCurrentThreadId(void);
void WINAPI SwitchToThread(void);
void WINAPI Sleep(DWORD milliseconds);

/* mutexes and semaphores (async.cpp) */
HANDLE WINAPI CreateMutexA(void *security, BOOL initial_owner, const char *name);
void WINAPI ReleaseMutex(HANDLE mutex);
HANDLE WINAPI CreateSemaphoreA(void *security, LONG initial_count, LONG maximum_count, const char *name);
void WINAPI ReleaseSemaphore(HANDLE semaphore, LONG release_count, LONG *previous_count);

/* Waits to acquire a mutex, take one count from a semaphore or see a
   thread finish. The game passes INFINITE. A finite wait can time out,
   and the caller gets no result to tell it whether the wait succeeded. */
void WINAPI WaitForSingleObject(HANDLE object, DWORD milliseconds);

/* Closes a handle: a thread, a mutex, a semaphore, or a file or file search
   (system_files.h). Returns TRUE if the handle was open. */
BOOL WINAPI CloseHandle(HANDLE object);

/* the last error of the calling thread */
DWORD WINAPI GetLastError(void);
void WINAPI SetLastError(DWORD error);

/* the tick count, in milliseconds */
DWORD WINAPI GetTickCount(void);

/* The clock. A file time counts units of 100 nanoseconds since 1601-01-01.
   CompareFileTime returns 1 if the first time is later, 0 if they are equal
   and -1 if it is earlier. The conversions return TRUE on success. */
void WINAPI GetSystemTimeAsFileTime(FILETIME *time);
void WINAPI GetLocalTime(SYSTEMTIME *time);
LONG WINAPI CompareFileTime(const FILETIME *first, const FILETIME *second);
BOOL WINAPI FileTimeToLocalFileTime(const FILETIME *time, FILETIME *local_time);
BOOL WINAPI FileTimeToSystemTime(const FILETIME *time, SYSTEMTIME *system_time);

#ifdef __cplusplus
}
#endif

#endif
