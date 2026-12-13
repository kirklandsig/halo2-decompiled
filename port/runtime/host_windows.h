/* port/runtime/host_windows.h: the host calls the runtime's files make,
   for a Windows build (_WIN32). On Linux those files call POSIX directly;
   on Windows they include this header instead, which gives the same names
   (open, read, stat, opendir, the pthread mutexes and conditions,
   clock_gettime and the rest) over the C library (msvcrt.dll's
   underscore calls) and over Windows calls whose names the game does not
   use. host_windows.c holds the parts that are more than a rename.

   Why the second rule matters. 41 calls the runtime gives the game
   (CreateFileA, ReadFile, CloseHandle, Sleep, GetTickCount,
   VirtualAlloc ...) are also exported by Windows's kernel32.dll under the
   same names, with other behaviour (the console's paths, handles and
   clock are the runtime's). The game's objects reference them as
   _Name@N; a Windows link must take the runtime's definition, never the
   system library's. A linker takes an import library's member only for a
   name still undefined, so the runtime's objects, given before the import
   libraries, define those names first; and no code in the program may
   import one of them (__imp__Name@N), or the import library's member is
   loaded and its stub of the same name clashes (lld-link stops with
   "duplicate symbol"). So the runtime reaches the host's services only
   through other names: the C library's _open, _read, _write, _lseeki64,
   _stat64, _findfirst64, _beginthread; SleepEx for Sleep, slim locks and
   condition variables for the mutexes and semaphores, GetThreadId for
   GetCurrentThreadId, NtQueryPerformanceCounter for the counter,
   VirtualAllocEx and VirtualFreeEx for VirtualAlloc and VirtualFree,
   GlobalMemoryStatusEx and GetDiskFreeSpaceExW. port/runtime/test.py
   --windows checks the rule on the link map (every one of the 41 defined
   by the runtime's object, none imported).

   Everything here is declared from the host's documented C and Windows
   calls; no Windows header is needed (they would clash with the platform
   layer's console types, which the runtime's files include). Only the
   compiler's own headers are used. */
#ifndef PORT_HOST_WINDOWS_H
#define PORT_HOST_WINDOWS_H

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- the C library: the standard calls the runtime uses ---- */

void *__cdecl malloc(size_t size);
void *__cdecl calloc(size_t count, size_t size);
void *__cdecl realloc(void *block, size_t size);
void __cdecl free(void *block);
char *__cdecl getenv(const char *name);
void *__cdecl memcpy(void *to, const void *from, size_t size);
void *__cdecl memset(void *to, int value, size_t size);
int __cdecl memcmp(const void *a, const void *b, size_t size);
size_t __cdecl strlen(const char *text);
int __cdecl strcmp(const char *a, const char *b);
int __cdecl strncmp(const char *a, const char *b, size_t size);
char *__cdecl strcpy(char *to, const char *from);
char *__cdecl strchr(const char *text, int c);
char *__cdecl strrchr(const char *text, int c);
char *__cdecl _strdup(const char *text);
int __cdecl _stricmp(const char *a, const char *b);
#define strdup _strdup
#define strcasecmp _stricmp

/* snprintf with C99's answer (the length the whole text needs, and the
   buffer always ended); the C library's _vsnprintf ends nothing when the
   text does not fit */
int port_host_snprintf(char *buffer, size_t size, const char *format, ...);
#define snprintf port_host_snprintf

/* errno: the C library's, per thread; the numbers are the C library's */
int *__cdecl _errno(void);
#define errno (*_errno())
#define EPERM 1
#define ENOENT 2
#define EINTR 4
#define EBADF 9
#define EAGAIN 11
#define ENOMEM 12
#define EACCES 13
#define EEXIST 17
#define ENOTDIR 20
#define EISDIR 21
#define EINVAL 22
#define EROFS 30
#define ENAMETOOLONG 38
#define ETIMEDOUT 138
#define EOVERFLOW 132

/* the standard error stream: the C library's handle 2 (a header's form
   of stderr differs between C libraries) */
int __cdecl _write(int handle, const void *data, unsigned int size);
void port_host_error_text(const char *text);

/* ---- files ---- */

typedef int64_t off_t;
typedef int ssize_t;
typedef unsigned short mode_t;

/* the C library's flags (fcntl.h's names) */
#define O_RDONLY 0x0000
#define O_WRONLY 0x0001
#define O_RDWR 0x0002
#define O_CREAT 0x0100
#define O_TRUNC 0x0200
#define O_EXCL 0x0400
#define O_CLOEXEC 0x0080 /* not inherited by a child process */
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2

/* open always in binary mode */
int port_host_open(const char *path, int flags, int mode);
#define open port_host_open
int __cdecl _close(int handle);
int __cdecl _read(int handle, void *data, unsigned int size);
long long __cdecl _lseeki64(int handle, long long offset, int origin);
int __cdecl _commit(int handle);
int __cdecl _chsize_s(int handle, long long size);
int __cdecl _unlink(const char *path);
int __cdecl _mkdir(const char *path);
int __cdecl _rmdir(const char *path);
#define close _close
#define read(handle, data, size) _read(handle, data, (unsigned int)(size))
#define write(handle, data, size) _write(handle, data, (unsigned int)(size))
#define lseek _lseeki64
#define fsync _commit
#define ftruncate(handle, size) (_chsize_s(handle, size) == 0 ? 0 : -1)
#define unlink _unlink
#define mkdir(path, mode) _mkdir(path)
#define rmdir _rmdir

struct timespec
{
	int64_t tv_sec;
	long tv_nsec;
};
typedef int64_t time_t;

/* what the runtime reads of a file's status */
struct stat
{
	unsigned int st_mode;
	int64_t st_size;
	struct timespec st_mtim;
};
#define S_IFMT 0xF000
#define S_IFDIR 0x4000
#define S_IFREG 0x8000
#define S_ISDIR(mode) (((mode) & S_IFMT) == S_IFDIR)
int port_host_stat(const char *path, struct stat *status);
int port_host_fstat(int handle, struct stat *status);
#define stat(path, status) port_host_stat(path, status)
#define lstat(path, status) port_host_stat(path, status)
#define fstat port_host_fstat

/* free space (statvfs's fields the runtime reads, in bytes: f_frsize 1) */
struct statvfs
{
	uint64_t f_bavail;
	uint64_t f_blocks;
	uint64_t f_bfree;
	unsigned long f_frsize;
};
int port_host_statvfs(const char *path, struct statvfs *status);
#define statvfs(path, status) port_host_statvfs(path, status)

/* folder listings, on the C library's _findfirst64 */
struct dirent
{
	char d_name[260];
};
typedef struct port_host_directory DIR;
DIR *port_host_opendir(const char *path);
struct dirent *port_host_readdir(DIR *directory);
int port_host_closedir(DIR *directory);
#define opendir port_host_opendir
#define readdir port_host_readdir
#define closedir port_host_closedir

/* a name against a pattern of * and ?, without regard to case (the only
   form the runtime asks for) */
#define FNM_CASEFOLD 0x10
int port_host_fnmatch(const char *pattern, const char *name, int flags);
#define fnmatch port_host_fnmatch

/* ---- time ---- */

#define CLOCK_REALTIME 0
#define CLOCK_MONOTONIC 1
int port_host_clock_gettime(int clock, struct timespec *now);
int port_host_nanosleep(const struct timespec *wait, struct timespec *left);
#define clock_gettime port_host_clock_gettime
#define nanosleep port_host_nanosleep

/* the C library's broken-down time (nine ints: no offset field) */
struct tm
{
	int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year, tm_wday, tm_yday, tm_isdst;
};
struct tm *port_host_localtime_r(const time_t *when, struct tm *parts);
struct tm *port_host_gmtime_r(const time_t *when, struct tm *parts);
#define localtime_r port_host_localtime_r
#define gmtime_r port_host_gmtime_r
/* the host's offset from UTC at that time, in seconds */
long port_host_local_offset(int64_t seconds);

/* ---- threads ---- */

/* a mutex: a slim lock guarding an owner and a count, with a condition
   for the waiters, so it can be taken again by its owner, waited for with
   a time limit, and given up by a condition wait; all zeros is a free
   mutex */
typedef struct
{
	void *lock;      /* SRWLOCK */
	void *released;  /* CONDITION_VARIABLE */
	unsigned long owner;
	int count;
} pthread_mutex_t;
#define PTHREAD_MUTEX_INITIALIZER {0, 0, 0, 0}
typedef struct
{
	int type;
} pthread_mutexattr_t;
#define PTHREAD_MUTEX_RECURSIVE 1
typedef struct
{
	void *variable; /* CONDITION_VARIABLE */
} pthread_cond_t;
typedef struct
{
	size_t stack_size;
	int detached;
} pthread_attr_t;
#define PTHREAD_CREATE_DETACHED 1
typedef void *pthread_once_t; /* INIT_ONCE */
#define PTHREAD_ONCE_INIT 0
typedef unsigned long pthread_t;

int pthread_mutex_init(pthread_mutex_t *mutex, const pthread_mutexattr_t *attributes);
int pthread_mutex_destroy(pthread_mutex_t *mutex);
int pthread_mutex_lock(pthread_mutex_t *mutex);
int pthread_mutex_timedlock(pthread_mutex_t *mutex, const struct timespec *deadline);
int pthread_mutex_unlock(pthread_mutex_t *mutex);
int pthread_mutexattr_init(pthread_mutexattr_t *attributes);
int pthread_mutexattr_settype(pthread_mutexattr_t *attributes, int type);
int pthread_mutexattr_destroy(pthread_mutexattr_t *attributes);
int pthread_cond_init(pthread_cond_t *condition, const void *attributes);
int pthread_cond_destroy(pthread_cond_t *condition);
int pthread_cond_wait(pthread_cond_t *condition, pthread_mutex_t *mutex);
int pthread_cond_timedwait(pthread_cond_t *condition, pthread_mutex_t *mutex, const struct timespec *deadline);
int pthread_cond_broadcast(pthread_cond_t *condition);
int pthread_cond_signal(pthread_cond_t *condition);
int pthread_once(pthread_once_t *once, void (*routine)(void));
int pthread_attr_init(pthread_attr_t *attributes);
int pthread_attr_destroy(pthread_attr_t *attributes);
int pthread_attr_setstacksize(pthread_attr_t *attributes, size_t size);
int pthread_attr_setdetachstate(pthread_attr_t *attributes, int state);
/* threads are always detached (the runtime never joins one) */
int pthread_create(pthread_t *thread, const pthread_attr_t *attributes, void *(*routine)(void *), void *argument);
int sched_yield(void);

/* the calling thread's id (GetThreadId of the current thread) */
unsigned long port_host_thread_id(void);

/* one value per thread (TlsAlloc's slots): a slot, or -1 */
long port_host_thread_slot(void);
void *port_host_thread_value(long slot);
void port_host_set_thread_value(long slot, void *value);

/* ---- memory ---- */

#define _SC_PAGESIZE 30
#define sysconf(name) 4096L /* the page on every Windows for x86 */

/* the host's virtual memory (VirtualAllocEx and the rest on the process
   itself); protections are the console's PAGE_ words, which are Windows's */
void *port_host_virtual_alloc(void *address, size_t size, unsigned long type, unsigned long protection);
int port_host_virtual_free(void *address, size_t size, unsigned long type);
int port_host_virtual_protect(void *address, size_t size, unsigned long protection);
/* MEM_ words (the console's, which are Windows's) */
#define PORT_HOST_MEM_COMMIT 0x1000
#define PORT_HOST_MEM_RESERVE 0x2000
#define PORT_HOST_MEM_DECOMMIT 0x4000
#define PORT_HOST_MEM_RELEASE 0x8000
/* the free physical memory, in bytes */
uint64_t port_host_free_memory(void);

void *__cdecl _aligned_malloc(size_t size, size_t alignment);
void __cdecl _aligned_free(void *block);

#ifdef __cplusplus
}
#endif

#endif
