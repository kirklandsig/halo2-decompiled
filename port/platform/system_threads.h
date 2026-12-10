/* port: threads, mutexes, semaphores, waits, the tick count and the clock
   of the console's system services, as the game calls them.
   Part of the platform layer's xtl.h; declarations only.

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

/* threads (async.cpp starts its worker with a 0x4000-byte stack, priority 1) */
HANDLE CreateThread(void *security, DWORD stack_size, port_thread_routine routine, void *parameter, DWORD flags, DWORD *thread_id);
void SetThreadPriority(HANDLE thread, int priority);
DWORD GetCurrentThreadId(void);
void SwitchToThread(void);
void Sleep(DWORD milliseconds);

/* mutexes and semaphores (async.cpp) */
HANDLE CreateMutexA(void *security, BOOL initial_owner, const char *name);
void ReleaseMutex(HANDLE mutex);
HANDLE CreateSemaphoreA(void *security, LONG initial_count, LONG maximum_count, const char *name);
void ReleaseSemaphore(HANDLE semaphore, LONG release_count, LONG *previous_count);

/* waits */
void WaitForSingleObject(HANDLE object, DWORD milliseconds);

/* handles */
BOOL CloseHandle(HANDLE object);

/* errors */
DWORD GetLastError(void);
void SetLastError(DWORD error);

/* the tick count, in milliseconds */
DWORD GetTickCount(void);

/* the clock */
void GetSystemTimeAsFileTime(FILETIME *time);
void GetLocalTime(SYSTEMTIME *time);
LONG CompareFileTime(const FILETIME *first, const FILETIME *second);
BOOL FileTimeToLocalFileTime(const FILETIME *time, FILETIME *local_time);
BOOL FileTimeToSystemTime(const FILETIME *time, SYSTEMTIME *system_time);

#ifdef __cplusplus
}
#endif

#endif
