/* port: threads, mutexes, semaphores, waits, the tick count and the clock
   of the console's system services, as the game calls them.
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

/* waits */
void WINAPI WaitForSingleObject(HANDLE object, DWORD milliseconds);

/* handles */
BOOL WINAPI CloseHandle(HANDLE object);

/* errors */
DWORD WINAPI GetLastError(void);
void WINAPI SetLastError(DWORD error);

/* the tick count, in milliseconds */
DWORD WINAPI GetTickCount(void);

/* the clock */
void WINAPI GetSystemTimeAsFileTime(FILETIME *time);
void WINAPI GetLocalTime(SYSTEMTIME *time);
LONG WINAPI CompareFileTime(const FILETIME *first, const FILETIME *second);
BOOL WINAPI FileTimeToLocalFileTime(const FILETIME *time, FILETIME *local_time);
BOOL WINAPI FileTimeToSystemTime(const FILETIME *time, SYSTEMTIME *system_time);

#ifdef __cplusplus
}
#endif

#endif
