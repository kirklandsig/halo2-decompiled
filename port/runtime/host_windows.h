/* port/runtime/host_windows.h: the host calls the runtime's files make,
   for a Windows build (_WIN32). On Linux those files call POSIX directly;
   on Windows they include this header instead, which gives the same names
   (open, read, stat, opendir, the pthread mutexes and conditions,
   clock_gettime and the rest) over the C library (msvcrt.dll's
   underscore calls) and over Windows calls whose names the game does not
   use. The host layer holds the parts that are more than a rename:
   host_windows_files.c the files, host_windows_folders.c the folders,
   host_windows_names.c the names of both, host_windows_threads.c the clocks
   and threads, host_windows.c all else.

   Start with the section for the call you need. The declarations run
   from the C library and streams through files, time, threads, memory,
   the floating-point environment and libraries loaded at run time.
   The last two sections cover gamepads that the Windows gamepad library
   misses and the math calls.

   Why the port avoids certain Windows imports. 41 calls the runtime gives the game
   (CreateFileA, ReadFile, CloseHandle, Sleep, GetTickCount,
   VirtualAlloc ...) are also exported by Windows's kernel32.dll under the
   same names, with other behavior (the console's paths, handles and
   clock are the runtime's). The game's objects reference them as
   _Name@N; a Windows link must take the runtime's definition, never the
   system library's. A linker takes an import library's member only for a
   name still undefined, so the runtime's objects, given before the import
   libraries, define those names first; and no code in the program may
   import one of them (__imp__Name@N), or the import library's member is
   loaded and its stub of the same name clashes (lld-link stops with
   "duplicate symbol"). So the runtime imports host services under other
   names. It also looks up CloseHandle and GetSystemTimeAsFileTime by
   name when needed. The calls it uses include the C library's _read, _write, _lseeki64,
   _wfindfirst64, _beginthread; SleepEx for Sleep, slim locks and
   condition variables for the mutexes and semaphores, the system's
   GetCurrentThreadId looked up by name (GetProcAddress, so never
   imported) for the thread id, NtQueryPerformanceCounter for the counter,
   VirtualAllocEx and VirtualFreeEx for VirtualAlloc and VirtualFree,
   GlobalMemoryStatusEx, and the wide forms of the file calls (CreateFileW,
   DeleteFileW, GetFileAttributesExW, GetDiskFreeSpaceExW). port/runtime/test.py
   --windows checks the rule on the link map (every one of the 41 defined
   by the runtime's object, none imported).

   Everything here is declared from the host's documented C and Windows
   calls; no Windows header is needed (they would clash with the platform
   layer's console types, which the runtime's files include). Only the
   compiler's own headers are used.

   The port's other host code (the graphics and sound devices, the
   library's files) is written against the same C and POSIX names. For it
   the folder port/runtime/windows holds one small header per C or POSIX
   header those files include (stdio.h, stdlib.h, string.h, math.h,
   errno.h, time.h, pthread.h, unistd.h, fcntl.h, dlfcn.h, malloc.h,
   fenv.h, sys/stat.h, sys/types.h), each of which includes this one: with
   that folder first on the include path of a Windows build, such a file
   compiles as it is, and links with the host layer. For them this header
   also gives joined and detached threads, a mutex taken without waiting,
   a sleep until a given time, a write at an offset, the float forms of
   the math calls, the floating-point environment and a library loaded
   at run time. The layer has no POSIX mmap call, no call to keep a file
   in memory and no call to start a process. See docs/windows.md for the
   limits and the memory section below for Windows calls that map memory
   at a chosen address. */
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
/* a variable set for this program and those it starts: "NAME=value", or
   "NAME=" to take it away */
int __cdecl _putenv(const char *setting);
/* POSIX's two calls for the same, made of _putenv. Windows keeps no empty
   variable: an empty value takes the variable away */
int port_host_setenv(const char *name, const char *value, int overwrite);
#define setenv port_host_setenv
#define unsetenv(name) port_host_setenv(name, "", 1)
char *__cdecl _fullpath(char *whole, const char *path, size_t size);
void *__cdecl memcpy(void *to, const void *from, size_t size);
void *__cdecl memset(void *to, int value, size_t size);
int __cdecl memcmp(const void *a, const void *b, size_t size);
size_t __cdecl strlen(const char *text);
int __cdecl strcmp(const char *a, const char *b);
int __cdecl strncmp(const char *a, const char *b, size_t size);
char *__cdecl strcpy(char *to, const char *from);
char *__cdecl strchr(const char *text, int c);
/* the C library's own */
void *__cdecl memchr(const void *block, int value, size_t size);
char *__cdecl strrchr(const char *text, int c);
char *__cdecl _strdup(const char *text);
int __cdecl _stricmp(const char *a, const char *b);
int __cdecl _strnicmp(const char *a, const char *b, size_t count);
#define strdup _strdup
#define strcasecmp _stricmp
#define strncasecmp _strnicmp
char *__cdecl strncpy(char *to, const char *from, size_t size);
char *__cdecl strerror(int number);
double __cdecl strtod(const char *text, char **end);
unsigned long __cdecl strtoul(const char *text, char **end, int base);
long __cdecl strtol(const char *text, char **end, int base);
int __cdecl atoi(const char *text);
int __cdecl abs(int value);
void __cdecl qsort(void *items, size_t count, size_t size, int(__cdecl *compare)(const void *, const void *));
void __cdecl exit(int status);
void __cdecl _exit(int status);
void *__cdecl memmove(void *to, const void *from, size_t size);
char *__cdecl strstr(const char *text, const char *part);
size_t __cdecl strcspn(const char *text, const char *letters);
size_t __cdecl strspn(const char *text, const char *letters);
int __cdecl atexit(void(__cdecl *routine)(void));
/* rename replaces a file already at the new name, as POSIX's does (the
   graphics device writes its frame file under a temporary name and renames
   it over the last one), open or not; the C library's refuses then */
int port_host_rename(const char *from, const char *to);
/* Move a folder only if the destination is still free. */
int port_host_move_folder(const char *from, const char *to);
#define rename(from, to) port_host_rename(from, to)
/* remove is unlink (below): the port's host code removes no folder so */
#define remove(path) port_host_unlink(path)
/* Returns the next word in text, or NULL when no words remain. It skips
   separators and replaces the separator after a word with a zero byte.
   Pass the string on the first call. Pass NULL and the same next pointer
   to resume where the last call stopped. The C library has no reentrant
   form under this name. */
char *port_host_strtok_r(char *text, const char *separators, char **next);
#define strtok_r port_host_strtok_r

/* ---- streams: the C library's FILE, only ever through a pointer ---- */

typedef struct port_host_stream FILE;
#define EOF (-1)
/* the C library's stream on a file opened as open does (below), so it may
   be deleted or replaced while the stream is open (host_windows_names.c,
   "names"). The mode starts with r, w or a and accepts +, b, x, e and t
   in any order after it. With w or a, x requires a new file. The flags
   e and t have no effect. */
FILE *port_host_fopen(const char *path, const char *mode);
#define fopen port_host_fopen
int __cdecl fclose(FILE *file);
size_t __cdecl fread(void *data, size_t size, size_t count, FILE *file);
size_t __cdecl fwrite(const void *data, size_t size, size_t count, FILE *file);
int __cdecl fflush(FILE *file);
char *__cdecl fgets(char *line, int size, FILE *file);
int __cdecl fgetc(FILE *file);
int __cdecl ferror(FILE *file);
int __cdecl fseek(FILE *file, long offset, int origin);
long __cdecl ftell(FILE *file);
/* the standard output: the C library's own stream, the one its printf
   writes to, so a text sent to stdout and printf's keep their order. Each
   C library DLL gives that stream its own way, so the start-up's part for
   the DLL (windows/start_msvcrt.c, windows/start_ucrtbase.c) returns it:
   a program that uses stdout links that part, as every Windows program of
   the port does */
int __cdecl printf(const char *format, ...);
FILE *__cdecl port_windows_c_library_stdout(void);
#define stdout (port_windows_c_library_stdout())
/* a header's form of stderr differs between C libraries, so here stderr
   is a marker: fprintf and fputs write text to the C library's handle 2
   through port_host_error_text. fprintf cuts the text to 1023 bytes.
   fputc writes one byte to handle 2 through port_error_write. All three
   pass any other stream on to the C library. The formats are
   the Windows C library's (msvcrt.dll knows no %zu). */
#define stderr ((FILE *)0)
int port_host_fprintf(FILE *stream, const char *format, ...);
#define fprintf port_host_fprintf
int port_host_fputs(const char *text, FILE *stream);
#define fputs port_host_fputs
int port_host_fputc(int character, FILE *stream);
#define fputc port_host_fputc

/* snprintf with C99's answer (the length the whole text needs, and the
   buffer ended on success if there is room for the end); the C library's
   _vsnprintf ends nothing when the text does not fit */
int port_host_snprintf(char *buffer, size_t size, const char *format, ...);
#define snprintf port_host_snprintf

/* errno: the C library's, per thread; the numbers are the C library's */
int *__cdecl _errno(void);
#define errno (*_errno())
#define EPERM 1
#define ENOENT 2
#define ESRCH 3
#define EINTR 4
#define EIO 5
#define EBADF 9
#define EAGAIN 11
#define ENOMEM 12
#define EBUSY 16
#define EACCES 13
#define EEXIST 17
#define EXDEV 18
#define ENOTDIR 20
#define EISDIR 21
#define EINVAL 22
#define ENFILE 23
#define EMFILE 24
#define ENOSPC 28
#define ESPIPE 29
#define EROFS 30
#define ENAMETOOLONG 38
#define ENOTEMPTY 41
#define ETIMEDOUT 138
#define EOVERFLOW 132

/* the standard error stream: the C library's handle 2 (a header's form
   of stderr differs between C libraries) */
int __cdecl _write(int handle, const void *data, unsigned int size);
void port_host_error_text(const char *text);
/* Locks standard error while log_limit.c removes the middle of the log,
   as flockfile does on Linux. Returns 1 with the lock held or 0 after
   waiting two seconds. Call port_host_errors_free only if you got the lock.
   Each writer to stderr above waits for the same lock. If the wait times
   out, it writes anyway so a thread that stops in the middle of a line
   cannot block all later lines. */
int port_host_errors_hold(void);
void port_host_errors_free(void);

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
/* an open that may not wait: the flag has no effect here. The port
   opens the NUL device without this flag. An open may still wait
   to try again when another program holds the file */
#define O_NONBLOCK 0
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2

/* Converts a host path to the wide form Windows accepts. The buffer
   holds size 16-bit words. Returns 0 on success or -1 with errno set
   to ENAMETOOLONG. The input uses the process's code page. The startup
   manifest (windows/start_image.h) selects UTF-8 on Windows 10 version
   1903 and later.
   The plain Windows form allows 260 characters including the end of
   the string, or 248 for a folder. The port leaves extra room and uses
   the "\\?\" prefix for full drive and network paths of 240 characters
   or more. It also uses the prefix for parts Windows would otherwise
   read differently, such as "aux", "nul.map" or a name that ends in
   a dot or space. It makes a relative path such as "maps/nul.map"
   absolute first. A name alone, such as "NUL", stays unchanged. */
#define PORT_HOST_WIDE_SIZE 1100
int port_host_wide_name(const char *path, unsigned short *wide, int size);

/* Returns how many bytes to advance when looking for a path separator.
   Returns 2 for a lead byte followed by a nonzero byte in a double-byte
   code page. Otherwise it returns 1.
   On Japanese or Chinese Windows before Windows 10 version 1903, the
   second byte of a character can have the same value as a backslash.
   UTF-8 is safe to scan one byte at a time because its continuation
   bytes never have ASCII values. */
int port_host_letter_size(const char *letter);

/* a text of UTF-8, as the settings file has it, in the process's code page,
   which a file's name and the environment are in: a new block, or NULL for
   one that is no UTF-8 or has a letter that page lacks */
char *port_host_from_utf8(const char *text);

/* open always in binary mode; the file may be deleted, or another put at
   its name, while it is open, as on Linux; an open that fails makes no
   file and empties none. A file opened with O_TRUNC can be written to,
   O_RDONLY or not. The mode given for a new file is ignored.
   The save tests wrap this call with the same three arguments on both systems. */
int port_host_open(const char *path, int flags, int mode);
int __cdecl _close(int handle);
int __cdecl _read(int handle, void *data, unsigned int size);
long long __cdecl _lseeki64(int handle, long long offset, int origin);
int __cdecl _commit(int handle);
unsigned long *__cdecl __doserrno(void); /* the system's error behind the last errno */
int port_host_ftruncate(int handle, long long size);
/* Return 1 if extending the open file requires writing the added bytes.
   The test uses the file system's name. FAT and FAT32 require those
   writes. NTFS and exFAT can record the new length without them. */
int port_host_disk_fills_room(int handle);
/* Locks the folder against other programs that use the same lock.
   Returns 1 with the lock in *lock. Returns 0 if the lock file is
   already held, even by this program, if its deletion is pending,
   or if it exists but access stays denied. Returns -1 for other failures.
   The lock file is port~saves.lock. Windows deletes it when the handle
   closes, however the program ends. */
int port_host_folder_take(const char *folder, intptr_t *lock);
void port_host_folder_let_go(intptr_t lock);
/* Writes the folder's identity into two 64-bit words. Compare both words
   to tell whether two paths name the same folder. Returns 0 on success
   or -1 if the system cannot supply the identity. */
int port_host_folder_identity(const char *folder, uint64_t identity[2]);
unsigned long port_host_process_id(void);
/* a line in the program's text window too, when the standard error goes
   elsewhere (player.c) */
void port_host_console_say(const char *line);
/* a text in a message window, with the game's name as its title. Texts wait
   for each other, so one window is there at a time. SECONDS 0: the call
   returns at once and the window comes a moment later, so a program that
   ends straight after shows none; else it returns when the player has
   closed the window, or after so many seconds (player.c) */
void port_host_message(const char *text, int seconds);
/* Returns 1 if standard error goes to the named file in the program's
   folder and both descriptors are ready for log_limit.c. The launcher
   sends standard error there. On a return of 0, use neither descriptor.
   *writes writes bytes unchanged at standard error's current position.
   Never close it because it shares the handle with standard error.
   *reads reads the same file through a separate handle. */
int port_host_own_log(const char *name, int *writes, int *reads);
int port_host_unlink(const char *path);
int port_host_chmod(const char *path, unsigned int mode);
int port_host_mkdir(const char *path);
int port_host_rmdir(const char *path);
/* how much was written, less than SIZE where the disk filled up, or -1 */
ssize_t port_host_write(int handle, const void *data, size_t size);
/* a write or a read at an offset: the file's position is moved and put
   back, one such call at a time, so the file must have no other user of
   its position meanwhile */
ssize_t port_host_pwrite(int handle, const void *data, size_t size, off_t offset);
ssize_t port_host_pread(int handle, void *data, size_t size, off_t offset);
/* a read at an offset for a file whose position nobody uses: it leaves the
   position anywhere and waits for no read of another file, so each thread
   that reads through a file of its own goes on at its own pace */
ssize_t port_host_read_at(int handle, void *data, size_t size, off_t offset);
/* POSIX's names as functions of this file, not macros, so a structure
   member or a variable of the same name (a sink's write, a count called
   read) is left alone */
static inline int open(const char *path, int flags, ...) { return port_host_open(path, flags, 0); }
static inline int close(int handle) { return _close(handle); }
/* -1, with errno as the system's own error has it: the C library calls a
   disk that fails "access denied" or "invalid argument", and any failure of
   _commit a bad handle */
int port_host_io_failed(int flush);
static inline ssize_t read(int handle, void *data, size_t size)
{
	int got = _read(handle, data, (unsigned int)size);
	return got < 0 ? port_host_io_failed(0) : got;
}
static inline ssize_t write(int handle, const void *data, size_t size) { return port_host_write(handle, data, size); }
static inline ssize_t pwrite(int handle, const void *data, size_t size, off_t offset)
{
	return port_host_pwrite(handle, data, size, offset);
}
static inline ssize_t pread(int handle, void *data, size_t size, off_t offset)
{
	return port_host_pread(handle, data, size, offset);
}
static inline off_t lseek(int handle, off_t offset, int origin) { return _lseeki64(handle, offset, origin); }
static inline int fsync(int handle) { return _commit(handle) ? port_host_io_failed(1) : 0; }
static inline int ftruncate(int handle, off_t size) { return port_host_ftruncate(handle, size); }
static inline int unlink(const char *path) { return port_host_unlink(path); }
static inline int chmod(const char *path, unsigned int mode) { return port_host_chmod(path, mode); }
static inline int mkdir(const char *path, int mode) { (void)mode; return port_host_mkdir(path); }
static inline int rmdir(const char *path) { return port_host_rmdir(path); }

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
#define S_IFLNK 0xA000 /* a link's own entry (lstat) */
#define S_ISDIR(mode) (((mode) & S_IFMT) == S_IFDIR)
/* a regular file */
#define S_ISREG(mode) (((mode) & S_IFMT) == S_IFREG)
int port_host_stat(const char *path, struct stat *status);
int port_host_fstat(int handle, struct stat *status);
#define stat(path, status) port_host_stat(path, status)
int port_host_lstat(const char *path, struct stat *status);
#define lstat(path, status) port_host_lstat(path, status)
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

/* folder listings, on the C library's _wfindfirst64; a name of the most
   characters Windows has (255) takes up to three bytes for each in UTF-8 */
struct dirent
{
	char d_name[780];
};
typedef struct port_host_directory DIR;
DIR *port_host_opendir(const char *path);
struct dirent *port_host_readdir(DIR *directory);
int port_host_closedir(DIR *directory);
#define opendir port_host_opendir
#define readdir port_host_readdir
#define closedir port_host_closedir

/* ---- time ---- */

/* the clocks: the time of day, the steady clock, and the calling
   thread's processor time (its time in user and in kernel mode, which
   the system counts in its scheduler's ticks: about 16 ms on Windows, 10
   ms under Wine, which reads the host's count). Linux's numbers; a
   thread's own processor-time clock (pthread_getcpuclockid, below) is
   another number, made from the thread */
typedef int clockid_t;
#define CLOCK_REALTIME 0
#define CLOCK_MONOTONIC 1
#define CLOCK_THREAD_CPUTIME_ID 3
int port_host_clock_gettime(clockid_t clock, struct timespec *now);
int port_host_nanosleep(const struct timespec *wait, struct timespec *left);
#define clock_gettime port_host_clock_gettime
#define nanosleep port_host_nanosleep

/* the time now in seconds since 1970, 64 bits wide (the C library's
   _time64; its plain time is 32 bits in msvcrt.dll) */
time_t port_host_time(time_t *now);
#define time(now) port_host_time(now)

/* a sleep until a time on a clock (TIMER_ABSTIME is the only form given) */
#define TIMER_ABSTIME 1
int port_host_clock_nanosleep(int clock, int flags, const struct timespec *until, struct timespec *left);
#define clock_nanosleep port_host_clock_nanosleep

/* the C library's broken-down time (nine ints: no offset field) */
struct tm
{
	int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year, tm_wday, tm_yday, tm_isdst;
};
struct tm *port_host_localtime_r(const time_t *when, struct tm *parts);
struct tm *port_host_gmtime_r(const time_t *when, struct tm *parts);
#define localtime_r port_host_localtime_r
#define gmtime_r port_host_gmtime_r
/* the host's offset from UTC at that time, in seconds.
   Returns 0 if _localtime64_s fails. */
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
/* every mutex here may be taken again by its owner */
#define PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP PTHREAD_MUTEX_INITIALIZER
typedef struct
{
	int type;
} pthread_mutexattr_t;
#define PTHREAD_MUTEX_RECURSIVE 1
typedef struct
{
	void *variable; /* CONDITION_VARIABLE */
} pthread_cond_t;
#define PTHREAD_COND_INITIALIZER {0}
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
/* a deadline on a clock of the caller's choice: CLOCK_MONOTONIC for a wait
   that must not grow when the calendar's clock is set back */
int pthread_mutex_clocklock(pthread_mutex_t *mutex, int clock, const struct timespec *deadline);
/* takes the mutex if it is free or the caller's already; EBUSY otherwise */
int pthread_mutex_trylock(pthread_mutex_t *mutex);
int pthread_mutex_unlock(pthread_mutex_t *mutex);
int pthread_mutexattr_init(pthread_mutexattr_t *attributes);
int pthread_mutexattr_settype(pthread_mutexattr_t *attributes, int type);
int pthread_mutexattr_destroy(pthread_mutexattr_t *attributes);
int pthread_cond_init(pthread_cond_t *condition, const void *attributes);
int pthread_cond_destroy(pthread_cond_t *condition);
int pthread_cond_wait(pthread_cond_t *condition, pthread_mutex_t *mutex);
int pthread_cond_timedwait(pthread_cond_t *condition, pthread_mutex_t *mutex, const struct timespec *deadline);
int pthread_cond_clockwait(pthread_cond_t *condition, pthread_mutex_t *mutex, int clock, const struct timespec *deadline);
int pthread_cond_broadcast(pthread_cond_t *condition);
int pthread_cond_signal(pthread_cond_t *condition);
int pthread_once(pthread_once_t *once, void (*routine)(void));
int pthread_attr_init(pthread_attr_t *attributes);
int pthread_attr_destroy(pthread_attr_t *attributes);
int pthread_attr_setstacksize(pthread_attr_t *attributes, size_t size);
int pthread_attr_setdetachstate(pthread_attr_t *attributes, int state);
/* a thread made with the detached attribute is on its own (its pthread_t
   is 0); any other must be joined or detached once, as POSIX has it.
   pthread_join returns when the thread has ended, not only its routine
   (it waits on the thread's handle), so a library built with this layer
   can be unloaded once its threads are joined. */
int pthread_create(pthread_t *thread, const pthread_attr_t *attributes, void *(*routine)(void *), void *argument);
int pthread_join(pthread_t thread, void **result);
int pthread_detach(pthread_t thread);
int sched_yield(void);
/* a thread's processor-time clock, for clock_gettime: for a thread made by
   pthread_create, while it runs, joined or detached (ESRCH for one made
   with the detached attribute, which has no pthread_t). A detached
   thread keeps its handle until it ends, so its clock can be read until
   then, as POSIX has it */
int pthread_getcpuclockid(pthread_t thread, clockid_t *clock);

/* the calling thread's id: the system's current-thread-id call, looked
   up by name once (it reads the id in user mode; GetThreadId of the
   current thread, the fallback, asks the system, under Wine the Wine
   server). port_host_thread_id_source says which one answers: 1 for the
   system's call, 0 for the fallback */
unsigned long port_host_thread_id(void);
int port_host_thread_id_source(void);

/* one value per thread (TlsAlloc's slots): a slot, or -1 */
long port_host_thread_slot(void);
void *port_host_thread_value(long slot);
void port_host_set_thread_value(long slot, void *value);

/* ---- memory ---- */

/* the system's numbers by name, as POSIX's sysconf gives them: the page
   (4096 on every Windows for x86) and the logical processors the system
   reports to this 32-bit program (32 at most); -1 with errno EINVAL for any other
   name (Linux's numbers for the two names) */
#define _SC_PAGESIZE 30
#define _SC_NPROCESSORS_ONLN 84
long port_host_sysconf(int name);
#define sysconf port_host_sysconf

/* Allocates, frees or changes the protection of virtual memory in this
   process through VirtualAllocEx, VirtualFreeEx and VirtualProtectEx.
   The console and Windows use the same PAGE_ protection values.
   Allocation returns the address or NULL with errno set to ENOMEM.
   Free and protect return 0 on success or -1 on failure. A failed
   protect sets errno to EINVAL. */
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
/* the highest address the system gives this program: 0xfffeffff on a
   64-bit Windows with /LARGEADDRESSAWARE, 0x7ffeffff without it */
uintptr_t port_host_highest_address(void);
/* the language the user's Windows speaks, as a locale's two letters; NULL
   for one the console's settings do not have */
const char *port_host_language(void);
/* the folder in which Windows has this user's programs keep their own files,
   as the system itself says it, whatever the environment has: 0, or -1 where
   it names none; and the folder the program is in. Both with no backslash at
   the end except at a drive's root, -1 too when the name does not fit */
int port_host_user_folder(char *folder, size_t size);
int port_host_program_folder(char *folder, size_t size);
/* whether the program is somewhere inside the folder a variable of the
   environment names (L"TEMP": it may have been opened inside a ZIP file) */
int port_host_program_inside(const unsigned short *variable);

/* These calls let host_memory.h show the same memory at two addresses.
   port_host_shared_new creates a zero-filled block of size bytes backed
   by the page file. It returns the block's handle or NULL with errno set.
   port_host_shared_map maps the first size bytes of the block at the requested address.
   It returns that address or NULL on failure. errno is EINVAL for a
   zero size or an address outside a 64 KB boundary, EEXIST if the range
   is occupied, and ENOMEM otherwise.
   port_host_shared_unmap removes one view. port_host_shared_close closes
   the block's handle. The memory lives on while any view remains. */
#define PORT_HOST_SHARED_UNIT 0x10000u
void *port_host_shared_new(size_t size);
void *port_host_shared_map(void *block, void *address, size_t size);
int port_host_shared_unmap(void *address);
int port_host_shared_close(void *block);

void *__cdecl _aligned_malloc(size_t size, size_t alignment);
void __cdecl _aligned_free(void *block);

/* ---- the floating-point environment (fenv.h's fegetenv and fesetenv:
   the x87 environment, 28 bytes, as the 32-bit Linux one; the SSE control
   word is not part of it) ---- */

typedef struct
{
	unsigned int words[7];
} fenv_t;
/* storing the environment masks every exception, so it is loaded back */
static inline int fegetenv(fenv_t *environment)
{
	__asm__ volatile("fnstenv %0\n\tfldenv %0" : "+m"(*environment));
	return 0;
}
static inline int fesetenv(const fenv_t *environment)
{
	__asm__ volatile("fldenv %0" : : "m"(*environment));
	return 0;
}

/* ---- libraries loaded at run time: dlfcn.h's dlopen, dlsym and dlclose
   on LoadLibraryA, GetProcAddress and FreeLibrary, so a file that loads a
   host library by name (a graphics or sound library) needs no Windows
   name of its own, only the library's Windows file name.
   - dlopen takes a file name ("name.dll": Windows looks beside the
     program, in the system's folders and along PATH) or a path; the flags
     are not used. A library that is not there or cannot be loaded gives
     NULL, and no error window (the loader's are off during the call).
     Each dlopen of a library needs its dlclose. NULL as the name, POSIX's
     way to the program itself, is not given, and there is no dlerror.
   - dlsym finds a call by its name in the library's export list; NULL
     when the library has none of that name. A Windows library's calls
     are usually standard calls, exported under their plain names: the
     pointer type dlsym's result is given must then say __stdcall, where
     the Linux library's are plain C calls. ---- */

#define RTLD_NOW 2
#define RTLD_LOCAL 0
#define RTLD_GLOBAL 0x100
void *port_host_dlopen(const char *name, int flags);
void *port_host_dlsym(void *library, const char *name);
int port_host_dlclose(void *library);
/* the system's error of the calling thread's last call of its own, for a call
   found by its name */
unsigned long port_host_last_error(void);
#define dlopen port_host_dlopen
#define dlsym port_host_dlsym
#define dlclose port_host_dlclose

/* ---- gamepads that Windows has and its gamepad library does not ----

   The library (gamepad_windows.c) presents the kinds it knows and says
   nothing of any other pad, so a player whose pad is plugged in and does
   nothing would be told that there is none. Windows's own list of input
   devices has them: this counts the gamepads and joysticks in it that the
   library leaves out, and gives the first MOST of them. LIBRARY: where the
   list's two calls are looked for first, for a test's stand-in; NULL: only
   in the system. */
#define PORT_HOST_PADS 16 /* room for four players' gamepads in two halves, and as many others */
#define PORT_HOST_PAD_NAME 512
struct port_host_pad
{
	unsigned long model;           /* its maker's number << 16 | its model's */
	char name[PORT_HOST_PAD_NAME]; /* the path it opens by */
};
int port_host_other_gamepads(void *library, struct port_host_pad *pads, int most);
/* which kind of gamepad a model is that the port reads without that library,
   by its own reports (gamepad_reports.c); 0: none of them */
#define PORT_HOST_PAD_PLAYSTATION 1 /* a PlayStation 4 or 5 one, or the wireless adapter for the first */
#define PORT_HOST_PAD_SWITCH 2      /* a Switch Pro Controller */
#define PORT_HOST_PAD_JOY_CON 3     /* half a gamepad, or a side of the charging grip for two of them */
#define PORT_HOST_PAD_KINDS 4
#define PORT_HOST_JOY_CON_LEFT 0x057e2006ul /* the last kind's three models */
#define PORT_HOST_JOY_CON_RIGHT 0x057e2007ul
#define PORT_HOST_JOY_CON_GRIP 0x057e200eul
int port_host_report_pad(unsigned long model);

/* ---- math (math.h's names) ---- */

/* the C library's own (both msvcrt.dll and ucrtbase.dll have them) */
double __cdecl sin(double x);
double __cdecl cos(double x);
double __cdecl tan(double x);
double __cdecl asin(double x);
double __cdecl acos(double x);
double __cdecl atan(double x);
double __cdecl atan2(double y, double x);
double __cdecl exp(double x);
double __cdecl log(double x);
double __cdecl log10(double x);
double __cdecl pow(double x, double y);
double __cdecl sqrt(double x);
double __cdecl fabs(double x);
double __cdecl floor(double x);
double __cdecl ceil(double x);
double __cdecl fmod(double x, double y);
double __cdecl ldexp(double x, int power);

/* C99's that msvcrt.dll does not export on 32-bit Windows, built here on
   the ones above and on the compiler: most float forms go through double
   (exact for floor, ceil, fmax and sqrt; within float's last digit for
   the others), lrint rounds in the current rounding mode (to nearest,
   ties to even, unless changed) with SSE2's conversion, and fmin and
   fmax give the other value when one is NaN */
#define INFINITY (__builtin_inff())
#define NAN (__builtin_nanf(""))
#define isfinite(x) __builtin_isfinite(x)
#define isnan(x) __builtin_isnan(x)
#define isinf(x) __builtin_isinf(x)
#define M_PI 3.14159265358979323846

static inline float port_host_floorf(float x) { return (float)floor(x); }
static inline float port_host_ceilf(float x) { return (float)ceil(x); }
static inline float port_host_fabsf(float x) { return __builtin_fabsf(x); }
static inline float port_host_sqrtf(float x) { return (float)sqrt(x); }
/* Return x raised to the power y as a float. The definition stays in
   host_windows.c so the compiler cannot see a constant base of 2 and
   replace pow with exp2, which msvcrt.dll lacks. */
float port_host_powf(float x, float y);
static inline float port_host_expf(float x) { return (float)exp(x); }
static inline float port_host_logf(float x) { return (float)log(x); }
static inline float port_host_sinf(float x) { return (float)sin(x); }
static inline float port_host_cosf(float x) { return (float)cos(x); }
static inline float port_host_asinf(float x) { return (float)asin(x); }
static inline float port_host_log10f(float x) { return (float)log10(x); }
/* 2 to a power, exact for a whole power (host_windows.c; not written as
   pow(2, x), which the compiler turns into a call of the C library's
   exp2, and msvcrt.dll has none) */
double port_host_exp2(double x);
static inline float port_host_exp2f(float x) { return (float)port_host_exp2(x); }
static inline double port_host_log2(double x) { return log(x) * 1.44269504088896340736; }
static inline float port_host_log2f(float x) { return (float)port_host_log2(x); }
static inline double port_host_fmin(double x, double y) { return x != x ? y : y != y ? x : x < y ? x : y; }
static inline double port_host_fmax(double x, double y) { return x != x ? y : y != y ? x : x > y ? x : y; }
static inline float port_host_fmaxf(float x, float y) { return (float)port_host_fmax(x, y); }
long port_host_lrint(double x);
long port_host_lrintf(float x);
#define floorf port_host_floorf
#define ceilf port_host_ceilf
#define fabsf port_host_fabsf
#define sqrtf port_host_sqrtf
#define powf port_host_powf
#define expf port_host_expf
#define logf port_host_logf
#define sinf port_host_sinf
#define cosf port_host_cosf
#define asinf port_host_asinf
#define log10f port_host_log10f
#define exp2 port_host_exp2
#define exp2f port_host_exp2f
#define log2 port_host_log2
#define log2f port_host_log2f
#define fmin port_host_fmin
#define fmax port_host_fmax
#define fmaxf port_host_fmaxf
#define lrint port_host_lrint
#define lrintf port_host_lrintf

#ifdef __cplusplus
}
#endif

#endif
