/* port/runtime/host_windows.c: the host calls of host_windows.h that are
   more than a rename, for a Windows build of the runtime: files' status,
   folder listings and free space on the C library and GetDiskFreeSpaceExW;
   the clocks, sleeps and threads; mutexes and conditions on slim locks and
   condition variables; per-thread values; virtual memory on the process
   itself; libraries loaded at run time; C99's rounding to an integer.
   Every Windows call here is one whose name the game does not use
   (host_windows.h says why). Built only for Windows. */

#ifdef _WIN32

#include "host_windows.h"

/* ---- the host's calls (kernel32.dll, ntdll.dll; standard calls) ---- */

#define PORT_IMPORT __declspec(dllimport)
#define PORT_INFINITE 0xFFFFFFFFu

PORT_IMPORT void __stdcall AcquireSRWLockExclusive(void **lock);
PORT_IMPORT void __stdcall ReleaseSRWLockExclusive(void **lock);
PORT_IMPORT int __stdcall SleepConditionVariableSRW(void **variable, void **lock, unsigned long milliseconds,
	unsigned long flags);
PORT_IMPORT void __stdcall WakeConditionVariable(void **variable);
PORT_IMPORT void __stdcall WakeAllConditionVariable(void **variable);
PORT_IMPORT int __stdcall InitOnceExecuteOnce(void **once, int(__stdcall *routine)(void **, void *, void **),
	void *parameter, void **context);
PORT_IMPORT unsigned long __stdcall SleepEx(unsigned long milliseconds, int alertable);
PORT_IMPORT void *__stdcall GetCurrentThread(void);
PORT_IMPORT unsigned long __stdcall GetThreadId(void *thread);
PORT_IMPORT void *__stdcall GetCurrentProcess(void);
PORT_IMPORT unsigned long __stdcall TlsAlloc(void);
PORT_IMPORT void *__stdcall TlsGetValue(unsigned long slot);
PORT_IMPORT int __stdcall TlsSetValue(unsigned long slot, void *value);
PORT_IMPORT void *__stdcall VirtualAllocEx(void *process, void *address, size_t size, unsigned long type,
	unsigned long protection);
PORT_IMPORT int __stdcall VirtualFreeEx(void *process, void *address, size_t size, unsigned long type);
PORT_IMPORT int __stdcall VirtualProtectEx(void *process, void *address, size_t size, unsigned long protection,
	unsigned long *old_protection);
PORT_IMPORT void __stdcall GetSystemTimePreciseAsFileTime(uint64_t *time);
PORT_IMPORT int __stdcall GetDiskFreeSpaceExW(const unsigned short *path, uint64_t *available, uint64_t *total,
	uint64_t *free_bytes);
PORT_IMPORT int __stdcall MultiByteToWideChar(unsigned int code_page, unsigned long flags, const char *text,
	int length, unsigned short *wide, int wide_length);

/* MEMORYSTATUSEX */
struct port_memory_status
{
	unsigned long length;
	unsigned long load;
	uint64_t total_physical;
	uint64_t available_physical;
	uint64_t total_page_file;
	uint64_t available_page_file;
	uint64_t total_virtual;
	uint64_t available_virtual;
	uint64_t available_extended_virtual;
};
PORT_IMPORT int __stdcall GlobalMemoryStatusEx(struct port_memory_status *status);

PORT_IMPORT long __stdcall NtQueryPerformanceCounter(int64_t *counter, int64_t *frequency);

/* shared memory: a section of the page file's memory and its views; the
   section's handle is closed, and the system's last error read, through
   ntdll.dll, since CloseHandle and GetLastError are among the runtime's
   own names */
PORT_IMPORT void *__stdcall CreateFileMappingA(void *file, void *security, unsigned long protection,
	unsigned long size_high, unsigned long size_low, const char *name);
PORT_IMPORT void *__stdcall MapViewOfFileEx(void *section, unsigned long access, unsigned long offset_high,
	unsigned long offset_low, size_t size, void *address);
PORT_IMPORT int __stdcall UnmapViewOfFile(const void *address);
PORT_IMPORT long __stdcall NtClose(void *handle);
PORT_IMPORT unsigned long __stdcall RtlGetLastWin32Error(void);
PORT_IMPORT int __stdcall MoveFileExA(const char *from, const char *to, unsigned long flags);

typedef void (__stdcall *port_library_call)(void);
PORT_IMPORT void *__stdcall LoadLibraryA(const char *name);
PORT_IMPORT port_library_call __stdcall GetProcAddress(void *library, const char *name);
PORT_IMPORT int __stdcall FreeLibrary(void *library);
/* the calling thread's error mode: with these two set, the loader tells
   only its caller of a library it cannot load, and shows no error window
   (SEM_FAILCRITICALERRORS, SEM_NOOPENFILEERRORBOX) */
PORT_IMPORT unsigned long __stdcall GetThreadErrorMode(void);
PORT_IMPORT int __stdcall SetThreadErrorMode(unsigned long mode, unsigned long *before);
#define PORT_NO_ERROR_WINDOWS 0x8001ul

/* ---- the C library's (msvcrt.dll) ---- */

int __cdecl _open(const char *path, int flags, ...);
int __cdecl _vsnprintf(char *buffer, size_t size, const char *format, va_list arguments);
/* the C library's fputs and fputc, under other names here (fputs and
   fputc are the header's) */
int __cdecl port_c_fputs(const char *text, FILE *stream) __asm__("_fputs");
int __cdecl port_c_fputc(int character, FILE *stream) __asm__("_fputc");
int64_t __cdecl _time64(int64_t *now);

/* struct _stat64 and struct _finddata64_t, as the C library lays them out */
struct port_stat64
{
	unsigned int st_dev;
	unsigned short st_ino;
	unsigned short st_mode;
	short st_nlink;
	short st_uid;
	short st_gid;
	unsigned int st_rdev;
	int64_t st_size;
	int64_t st_atime;
	int64_t st_mtime;
	int64_t st_ctime;
};
int __cdecl _stat64(const char *path, struct port_stat64 *status);
int __cdecl _fstat64(int handle, struct port_stat64 *status);

struct port_finddata64
{
	unsigned int attrib;
	int64_t time_create;
	int64_t time_access;
	int64_t time_write;
	int64_t size;
	char name[260];
};
intptr_t __cdecl _findfirst64(const char *pattern, struct port_finddata64 *data);
int __cdecl _findnext64(intptr_t handle, struct port_finddata64 *data);
int __cdecl _findclose(intptr_t handle);

uintptr_t __cdecl _beginthread(void(__cdecl *routine)(void *), unsigned int stack_size, void *argument);
int __cdecl _localtime64_s(struct tm *parts, const int64_t *when);
int __cdecl _gmtime64_s(struct tm *parts, const int64_t *when);
int64_t __cdecl _mkgmtime64(struct tm *parts);

/* ---- text ---- */

/* a print's text, whole, in a new block (its length in *length), or NULL.
   Microsoft's _vsnprintf says only -1 when the text does not fit, so the
   block grows until it does. _vscprintf, which measures, is not used: the
   newer C library DLL does not export it, and a link with that DLL then
   took ntdll.dll's, which crashed under Wine. */
static char *port_print_whole(const char *format, va_list arguments, int *length)
{
	size_t size = 512;
	for (;;)
	{
		char *text = (char *)malloc(size);
		va_list copy;
		int printed;
		if (!text)
			return NULL;
		va_copy(copy, arguments);
		printed = _vsnprintf(text, size - 1, format, copy);
		va_end(copy);
		if (printed >= 0 && (size_t)printed < size - 1)
		{
			text[printed] = 0;
			*length = printed;
			return text;
		}
		free(text);
		if (size >= ((size_t)1 << 26))
			return NULL; /* 64 MB: a text no host code prints */
		size *= 4;
	}
}

int port_host_snprintf(char *buffer, size_t size, const char *format, ...)
{
	va_list arguments;
	int needed = -1;
	char *text;
	if (size > 1)
	{
		/* most texts fit the caller's buffer at once */
		va_start(arguments, format);
		needed = _vsnprintf(buffer, size - 1, format, arguments);
		va_end(arguments);
		if (needed >= 0 && (size_t)needed < size - 1)
		{
			buffer[needed] = 0;
			return needed;
		}
	}
	va_start(arguments, format);
	text = port_print_whole(format, arguments, &needed);
	va_end(arguments);
	if (!text)
		return -1;
	if (size > 0)
	{
		size_t kept = (size_t)needed < size ? (size_t)needed : size - 1;
		memcpy(buffer, text, kept);
		buffer[kept] = 0;
	}
	free(text);
	return needed;
}

void port_host_error_text(const char *text)
{
	_write(2, text, (unsigned int)strlen(text));
}

/* fprintf: the text made whole, then written: to handle 2 for stderr (cut
   at 1 KB), with the C library's fwrite for any other stream (the newer C
   library DLL exports no vfprintf of its own) */
int port_host_fprintf(FILE *stream, const char *format, ...)
{
	va_list arguments;
	int needed = -1;
	char *whole;
	va_start(arguments, format);
	whole = port_print_whole(format, arguments, &needed);
	va_end(arguments);
	if (!whole)
		return -1;
	if (stream == stderr)
	{
		if (needed >= 1024)
			whole[1023] = 0;
		port_host_error_text(whole);
	}
	else if (needed > 0 && fwrite(whole, 1, (size_t)needed, stream) != (size_t)needed)
		needed = -1;
	free(whole);
	return needed;
}

int port_host_fputs(const char *text, FILE *stream)
{
	if (stream != stderr)
		return port_c_fputs(text, stream);
	port_host_error_text(text);
	return 0;
}

/* the character as an unsigned char, back when written (EOF otherwise),
   as C's fputc */
int port_host_fputc(int character, FILE *stream)
{
	unsigned char byte = (unsigned char)character;
	if (stream != stderr)
		return port_c_fputc(character, stream);
	return _write(2, &byte, 1) == 1 ? byte : EOF;
}

char *port_host_strtok_r(char *text, const char *separators, char **next)
{
	char *word;
	if (!text)
		text = *next;
	while (*text && strchr(separators, *text))
		text++;
	if (!*text)
	{
		*next = text;
		return NULL;
	}
	word = text;
	while (*text && !strchr(separators, *text))
		text++;
	if (*text)
		*text++ = 0;
	*next = text;
	return word;
}

/* ---- files ---- */

#define PORT_O_BINARY 0x8000
#define PORT_READ_WRITE_PERMISSION 0x0180 /* _S_IREAD | _S_IWRITE */

int port_host_open(const char *path, int flags, int mode)
{
	(void)mode;
	return _open(path, flags | PORT_O_BINARY, PORT_READ_WRITE_PERMISSION);
}

ssize_t port_host_pwrite(int handle, const void *data, size_t size, off_t offset)
{
	static pthread_mutex_t one_at_a_time = PTHREAD_MUTEX_INITIALIZER;
	long long position;
	int written = -1;
	pthread_mutex_lock(&one_at_a_time);
	position = _lseeki64(handle, 0, SEEK_CUR);
	if (position >= 0 && _lseeki64(handle, offset, SEEK_SET) >= 0)
	{
		int e;
		written = _write(handle, data, (unsigned int)size);
		e = errno;
		_lseeki64(handle, position, SEEK_SET);
		errno = e;
	}
	pthread_mutex_unlock(&one_at_a_time);
	return written;
}

static void port_status_from(struct stat *status, const struct port_stat64 *host)
{
	status->st_mode = host->st_mode;
	status->st_size = host->st_size;
	status->st_mtim.tv_sec = host->st_mtime;
	status->st_mtim.tv_nsec = 0;
}

/* the C library refuses a folder's name with a separator at its end */
int port_host_stat(const char *path, struct stat *status)
{
	char trimmed[1024];
	size_t length = strlen(path);
	struct port_stat64 host;
	if (length >= sizeof(trimmed))
	{
		errno = ENAMETOOLONG;
		return -1;
	}
	memcpy(trimmed, path, length + 1);
	while (length > 1 && (trimmed[length - 1] == '/' || trimmed[length - 1] == '\\') &&
		!(length == 3 && trimmed[1] == ':'))
		trimmed[--length] = 0;
	if (_stat64(trimmed, &host) != 0)
		return -1;
	port_status_from(status, &host);
	return 0;
}

int port_host_fstat(int handle, struct stat *status)
{
	struct port_stat64 host;
	if (_fstat64(handle, &host) != 0)
		return -1;
	port_status_from(status, &host);
	return 0;
}

/* MoveFileExA: a file at the new name is replaced (POSIX's rule), and a
   move to another drive is a copy and a delete */
#define PORT_MOVEFILE_REPLACE_EXISTING 0x1
#define PORT_MOVEFILE_COPY_ALLOWED 0x2
int port_host_rename(const char *from, const char *to)
{
	unsigned long error;
	if (MoveFileExA(from, to, PORT_MOVEFILE_REPLACE_EXISTING | PORT_MOVEFILE_COPY_ALLOWED))
		return 0;
	error = RtlGetLastWin32Error();
	errno = error == 2 || error == 3 ? ENOENT : error == 5 ? EACCES : EIO; /* file or path not found, access */
	return -1;
}

int port_host_statvfs(const char *path, struct statvfs *status)
{
	unsigned short wide[1024];
	uint64_t available, total, free_bytes;
	if (!MultiByteToWideChar(0 /* the ANSI code page */, 0, path, -1, wide, 1024))
	{
		errno = ENAMETOOLONG;
		return -1;
	}
	if (!GetDiskFreeSpaceExW(wide, &available, &total, &free_bytes))
	{
		errno = ENOENT;
		return -1;
	}
	status->f_bavail = available;
	status->f_blocks = total;
	status->f_bfree = free_bytes;
	status->f_frsize = 1;
	return 0;
}

struct port_host_directory
{
	intptr_t search;
	int first; /* the first name is in data still */
	struct port_finddata64 data;
	struct dirent entry;
};

DIR *port_host_opendir(const char *path)
{
	char pattern[1024 + 4];
	size_t length = strlen(path);
	DIR *directory;
	if (length + 3 > sizeof(pattern))
	{
		errno = ENAMETOOLONG;
		return NULL;
	}
	memcpy(pattern, path, length);
	if (length && pattern[length - 1] != '/' && pattern[length - 1] != '\\')
		pattern[length++] = '/';
	pattern[length++] = '*';
	pattern[length] = 0;
	directory = (DIR *)calloc(1, sizeof(*directory));
	if (!directory)
	{
		errno = ENOMEM;
		return NULL;
	}
	directory->search = _findfirst64(pattern, &directory->data);
	if (directory->search == -1)
	{
		int e = errno;
		free(directory);
		errno = e;
		return NULL;
	}
	directory->first = 1;
	return directory;
}

struct dirent *port_host_readdir(DIR *directory)
{
	if (!directory->first && _findnext64(directory->search, &directory->data) != 0)
		return NULL;
	directory->first = 0;
	strcpy(directory->entry.d_name, directory->data.name);
	return &directory->entry;
}

int port_host_closedir(DIR *directory)
{
	_findclose(directory->search);
	free(directory);
	return 0;
}

static int port_lower(int c)
{
	return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c;
}

int port_host_fnmatch(const char *pattern, const char *name, int flags)
{
	/* the last star's place, to go back to when the rest fails */
	const char *star = NULL, *resume = NULL;
	(void)flags; /* always without regard to case */
	while (*name)
	{
		if (*pattern == '*')
		{
			star = pattern++;
			resume = name;
		}
		else if (*pattern && (*pattern == '?' || port_lower((unsigned char)*pattern) == port_lower((unsigned char)*name)))
		{
			pattern++;
			name++;
		}
		else if (star)
		{
			pattern = star + 1;
			name = ++resume;
		}
		else
			return 1;
	}
	while (*pattern == '*')
		pattern++;
	return *pattern ? 1 : 0;
}

/* ---- time ---- */

/* 100-nanosecond units from 1601 to 1970 */
#define PORT_UNIX_EPOCH_UNITS 116444736000000000LL

int port_host_clock_gettime(int clock, struct timespec *now)
{
	if (clock == CLOCK_MONOTONIC)
	{
		int64_t counter = 0, frequency = 1;
		NtQueryPerformanceCounter(&counter, &frequency);
		if (frequency <= 0)
			frequency = 1;
		now->tv_sec = counter / frequency;
		now->tv_nsec = (long)((counter % frequency) * 1000000000LL / frequency);
	}
	else
	{
		uint64_t units;
		GetSystemTimePreciseAsFileTime(&units);
		units -= PORT_UNIX_EPOCH_UNITS;
		now->tv_sec = (int64_t)(units / 10000000u);
		now->tv_nsec = (long)(units % 10000000u) * 100;
	}
	return 0;
}

int port_host_nanosleep(const struct timespec *wait, struct timespec *left)
{
	int64_t milliseconds = wait->tv_sec * 1000 + (wait->tv_nsec + 999999) / 1000000;
	SleepEx(milliseconds > 0xFFFFFFFELL ? 0xFFFFFFFEu : (unsigned long)milliseconds, 0);
	if (left)
	{
		left->tv_sec = 0;
		left->tv_nsec = 0;
	}
	return 0;
}

time_t port_host_time(time_t *now)
{
	return _time64(now);
}

/* sleeps until a time on the clock; a time already past returns at once */
int port_host_clock_nanosleep(int clock, int flags, const struct timespec *until, struct timespec *left)
{
	(void)left;
	if (flags != TIMER_ABSTIME)
		return EINVAL;
	for (;;)
	{
		struct timespec now;
		int64_t milliseconds;
		port_host_clock_gettime(clock, &now);
		milliseconds = (until->tv_sec - now.tv_sec) * 1000 + (until->tv_nsec - now.tv_nsec + 999999) / 1000000;
		if (milliseconds <= 0)
			return 0;
		SleepEx(milliseconds > 0x7FFFFFFF ? 0x7FFFFFFFu : (unsigned long)milliseconds, 0);
	}
}

struct tm *port_host_localtime_r(const time_t *when, struct tm *parts)
{
	int64_t value = *when;
	return _localtime64_s(parts, &value) == 0 ? parts : NULL;
}

struct tm *port_host_gmtime_r(const time_t *when, struct tm *parts)
{
	int64_t value = *when;
	return _gmtime64_s(parts, &value) == 0 ? parts : NULL;
}

long port_host_local_offset(int64_t seconds)
{
	struct tm parts;
	if (_localtime64_s(&parts, &seconds) != 0)
		return 0;
	/* the local time's fields read as UTC, less the time itself */
	return (long)(_mkgmtime64(&parts) - seconds);
}

/* ---- threads ---- */

unsigned long port_host_thread_id(void)
{
	return GetThreadId(GetCurrentThread());
}

/* milliseconds to a deadline on the real-time clock (0 when it passed);
   PORT_INFINITE without one */
static unsigned long port_wait_milliseconds(const struct timespec *deadline)
{
	struct timespec now;
	int64_t left;
	if (!deadline)
		return PORT_INFINITE;
	port_host_clock_gettime(CLOCK_REALTIME, &now);
	left = (deadline->tv_sec - now.tv_sec) * 1000 + (deadline->tv_nsec - now.tv_nsec + 999999) / 1000000;
	return left <= 0 ? 0 : left >= PORT_INFINITE ? PORT_INFINITE - 1 : (unsigned long)left;
}

int pthread_mutex_init(pthread_mutex_t *mutex, const pthread_mutexattr_t *attributes)
{
	(void)attributes; /* every mutex may be taken again by its owner */
	memset(mutex, 0, sizeof(*mutex));
	return 0;
}

int pthread_mutex_destroy(pthread_mutex_t *mutex)
{
	(void)mutex;
	return 0;
}

static int port_mutex_take(pthread_mutex_t *mutex, const struct timespec *deadline)
{
	unsigned long self = port_host_thread_id();
	int result = 0;
	AcquireSRWLockExclusive(&mutex->lock);
	while (mutex->owner && mutex->owner != self)
	{
		unsigned long wait = port_wait_milliseconds(deadline);
		if (wait == 0)
		{
			result = ETIMEDOUT;
			break;
		}
		SleepConditionVariableSRW(&mutex->released, &mutex->lock, wait, 0);
	}
	if (result == 0)
	{
		mutex->owner = self;
		mutex->count++;
	}
	ReleaseSRWLockExclusive(&mutex->lock);
	return result;
}

int pthread_mutex_lock(pthread_mutex_t *mutex)
{
	return port_mutex_take(mutex, NULL);
}

int pthread_mutex_timedlock(pthread_mutex_t *mutex, const struct timespec *deadline)
{
	return port_mutex_take(mutex, deadline);
}

int pthread_mutex_trylock(pthread_mutex_t *mutex)
{
	unsigned long self = port_host_thread_id();
	int result = EBUSY;
	AcquireSRWLockExclusive(&mutex->lock);
	if (!mutex->owner || mutex->owner == self)
	{
		mutex->owner = self;
		mutex->count++;
		result = 0;
	}
	ReleaseSRWLockExclusive(&mutex->lock);
	return result;
}

int pthread_mutex_unlock(pthread_mutex_t *mutex)
{
	unsigned long self = port_host_thread_id();
	int result = EPERM;
	AcquireSRWLockExclusive(&mutex->lock);
	if (mutex->owner == self)
	{
		result = 0;
		if (--mutex->count == 0)
		{
			mutex->owner = 0;
			WakeConditionVariable(&mutex->released);
		}
	}
	ReleaseSRWLockExclusive(&mutex->lock);
	return result;
}

int pthread_mutexattr_init(pthread_mutexattr_t *attributes)
{
	attributes->type = 0;
	return 0;
}

int pthread_mutexattr_settype(pthread_mutexattr_t *attributes, int type)
{
	attributes->type = type;
	return 0;
}

int pthread_mutexattr_destroy(pthread_mutexattr_t *attributes)
{
	(void)attributes;
	return 0;
}

int pthread_cond_init(pthread_cond_t *condition, const void *attributes)
{
	(void)attributes;
	condition->variable = NULL;
	return 0;
}

int pthread_cond_destroy(pthread_cond_t *condition)
{
	(void)condition;
	return 0;
}

/* gives the mutex up and sleeps on the condition in one step (the slim
   lock is held from the give-up until the sleep releases it, so a signal
   sent once the mutex is free cannot be missed), then takes the mutex
   back with its count */
static int port_condition_wait(pthread_cond_t *condition, pthread_mutex_t *mutex, const struct timespec *deadline)
{
	unsigned long self = port_host_thread_id();
	int count, result = 0;
	AcquireSRWLockExclusive(&mutex->lock);
	count = mutex->count;
	mutex->owner = 0;
	mutex->count = 0;
	WakeConditionVariable(&mutex->released);
	if (!SleepConditionVariableSRW(&condition->variable, &mutex->lock, port_wait_milliseconds(deadline), 0) && deadline)
		result = ETIMEDOUT;
	while (mutex->owner && mutex->owner != self)
		SleepConditionVariableSRW(&mutex->released, &mutex->lock, PORT_INFINITE, 0);
	mutex->owner = self;
	mutex->count = count;
	ReleaseSRWLockExclusive(&mutex->lock);
	return result;
}

int pthread_cond_wait(pthread_cond_t *condition, pthread_mutex_t *mutex)
{
	return port_condition_wait(condition, mutex, NULL);
}

int pthread_cond_timedwait(pthread_cond_t *condition, pthread_mutex_t *mutex, const struct timespec *deadline)
{
	return port_condition_wait(condition, mutex, deadline);
}

int pthread_cond_broadcast(pthread_cond_t *condition)
{
	WakeAllConditionVariable(&condition->variable);
	return 0;
}

int pthread_cond_signal(pthread_cond_t *condition)
{
	WakeConditionVariable(&condition->variable);
	return 0;
}

static int __stdcall port_once_routine(void **once, void *routine, void **context)
{
	(void)once;
	(void)context;
	((void (*)(void))routine)();
	return 1;
}

int pthread_once(pthread_once_t *once, void (*routine)(void))
{
	return InitOnceExecuteOnce(once, port_once_routine, (void *)routine, NULL) ? 0 : EINVAL;
}

int pthread_attr_init(pthread_attr_t *attributes)
{
	attributes->stack_size = 0;
	attributes->detached = 0;
	return 0;
}

int pthread_attr_destroy(pthread_attr_t *attributes)
{
	(void)attributes;
	return 0;
}

int pthread_attr_setstacksize(pthread_attr_t *attributes, size_t size)
{
	attributes->stack_size = size;
	return 0;
}

int pthread_attr_setdetachstate(pthread_attr_t *attributes, int state)
{
	attributes->detached = state;
	return 0;
}

/* a thread's record: freed by the thread itself when it is detached, by
   pthread_join otherwise. One lock and one condition for all records
   (threads start and end rarely), so a record can be freed as soon as its
   reader is done with it. */
struct port_thread_record
{
	void *(*routine)(void *);
	void *argument;
	void *result;
	int finished;
	int detached;
};

static void *port_threads_lock;    /* SRWLOCK */
static void *port_threads_changed; /* CONDITION_VARIABLE */

static void __cdecl port_thread_entry(void *start)
{
	struct port_thread_record *record = (struct port_thread_record *)start;
	void *result = record->routine(record->argument);
	AcquireSRWLockExclusive(&port_threads_lock);
	if (record->detached)
		free(record);
	else
	{
		record->result = result;
		record->finished = 1;
		WakeAllConditionVariable(&port_threads_changed);
	}
	ReleaseSRWLockExclusive(&port_threads_lock);
}

/* _beginthread: the C library closes the thread's handle when it ends
   (CloseHandle is one of the runtime's own names) */
int pthread_create(pthread_t *thread, const pthread_attr_t *attributes, void *(*routine)(void *), void *argument)
{
	struct port_thread_record *record = (struct port_thread_record *)calloc(1, sizeof(*record));
	int detached = attributes && attributes->detached;
	if (!record)
		return ENOMEM;
	record->routine = routine;
	record->argument = argument;
	record->detached = detached;
	/* set before the thread can end: a detached thread frees its record */
	*thread = detached ? 0 : (pthread_t)(uintptr_t)record;
	if (_beginthread(port_thread_entry, attributes ? (unsigned int)attributes->stack_size : 0, record) == (uintptr_t)-1)
	{
		free(record);
		*thread = 0;
		return EAGAIN;
	}
	return 0;
}

int pthread_join(pthread_t thread, void **result)
{
	struct port_thread_record *record = (struct port_thread_record *)(uintptr_t)thread;
	void *value;
	if (!record)
		return EINVAL;
	AcquireSRWLockExclusive(&port_threads_lock);
	while (!record->finished)
		SleepConditionVariableSRW(&port_threads_changed, &port_threads_lock, PORT_INFINITE, 0);
	value = record->result;
	free(record);
	ReleaseSRWLockExclusive(&port_threads_lock);
	if (result)
		*result = value;
	return 0;
}

int pthread_detach(pthread_t thread)
{
	struct port_thread_record *record = (struct port_thread_record *)(uintptr_t)thread;
	if (!record)
		return 0; /* detached from its start */
	AcquireSRWLockExclusive(&port_threads_lock);
	if (record->finished)
		free(record);
	else
		record->detached = 1;
	ReleaseSRWLockExclusive(&port_threads_lock);
	return 0;
}

int sched_yield(void)
{
	SleepEx(0, 0);
	return 0;
}

long port_host_thread_slot(void)
{
	unsigned long slot = TlsAlloc();
	return slot == 0xFFFFFFFFu ? -1 : (long)slot;
}

void *port_host_thread_value(long slot)
{
	return TlsGetValue((unsigned long)slot);
}

void port_host_set_thread_value(long slot, void *value)
{
	TlsSetValue((unsigned long)slot, value);
}

/* ---- memory ---- */

void *port_host_virtual_alloc(void *address, size_t size, unsigned long type, unsigned long protection)
{
	void *result = VirtualAllocEx(GetCurrentProcess(), address, size, type, protection);
	if (!result)
		errno = ENOMEM;
	return result;
}

int port_host_virtual_free(void *address, size_t size, unsigned long type)
{
	return VirtualFreeEx(GetCurrentProcess(), address, size, type) ? 0 : -1;
}

int port_host_virtual_protect(void *address, size_t size, unsigned long protection)
{
	unsigned long old;
	if (VirtualProtectEx(GetCurrentProcess(), address, size, protection, &old))
		return 0;
	errno = EINVAL;
	return -1;
}

uint64_t port_host_free_memory(void)
{
	struct port_memory_status status;
	memset(&status, 0, sizeof(status));
	status.length = sizeof(status);
	return GlobalMemoryStatusEx(&status) ? status.available_physical : 0;
}

/* ---- memory seen at more than one address ---- */

#define PORT_INVALID_HANDLE ((void *)(intptr_t)-1)
#define PORT_PAGE_READWRITE 0x04
#define PORT_FILE_MAP_WRITE 0x0002 /* reading and writing */
#define PORT_ERROR_INVALID_ADDRESS 487

void *port_host_shared_new(size_t size)
{
	/* backed by the page file: no file handle, no name */
	void *section = CreateFileMappingA(PORT_INVALID_HANDLE, NULL, PORT_PAGE_READWRITE, 0, (unsigned long)size, NULL);
	if (!section)
		errno = ENOMEM;
	return section;
}

void *port_host_shared_map(void *block, void *address, size_t size)
{
	void *view;
	if (((uintptr_t)address & (PORT_HOST_SHARED_UNIT - 1)) || size == 0)
	{
		errno = EINVAL;
		return NULL;
	}
	view = MapViewOfFileEx(block, PORT_FILE_MAP_WRITE, 0, 0, size, address);
	if (view == address)
		return view;
	/* the system's word for an address in use (ERROR_INVALID_ADDRESS).
	   Asking first whether the range is free does not work under Wine,
	   which reports the free space above 2 GB of a large-address program
	   as reserved, yet maps there. */
	errno = !view && RtlGetLastWin32Error() == PORT_ERROR_INVALID_ADDRESS ? EEXIST : ENOMEM;
	if (view)
		UnmapViewOfFile(view);
	return NULL;
}

int port_host_shared_unmap(void *address)
{
	if (UnmapViewOfFile(address))
		return 0;
	errno = EINVAL;
	return -1;
}

int port_host_shared_close(void *block)
{
	return NtClose(block) >= 0 ? 0 : -1;
}

/* ---- libraries loaded at run time ---- */

/* A library that cannot be loaded gives NULL and nothing else. Without the
   error mode, Windows may show a window for a library it finds but cannot
   load (one of that library's own libraries missing, or a file that is
   not a library of this kind) and wait for a click there, which a run
   without a desktop would never get. The mode is the calling thread's
   own, and is put back after the load. POSIX's NULL name, for the program
   itself, is not given. */
void *port_host_dlopen(const char *name, int flags)
{
	unsigned long before;
	void *library;
	(void)flags;
	if (!name)
		return NULL;
	before = GetThreadErrorMode();
	SetThreadErrorMode(before | PORT_NO_ERROR_WINDOWS, NULL);
	library = LoadLibraryA(name);
	SetThreadErrorMode(before, NULL);
	return library;
}

void *port_host_dlsym(void *library, const char *name)
{
	return (void *)(uintptr_t)GetProcAddress(library, name);
}

int port_host_dlclose(void *library)
{
	return FreeLibrary(library) ? 0 : -1;
}

/* ---- math ---- */

/* 2 to the power x: the whole part of x by scaling, which is exact, and
   the rest through exp; a power too large or small to scale, or not a
   number, is left to exp */
double port_host_exp2(double x)
{
	double whole = floor(x);
	if (!(whole > -2000.0 && whole < 2000.0))
		return exp(x * 0.693147180559945309417);
	return ldexp(exp((x - whole) * 0.693147180559945309417), (int)whole);
}

/* SSE's conversions round in the current rounding mode. The compiler's
   own vector forms are used directly: its SSE header includes a C library
   header, which a Windows build here does not have. */
typedef double port_two_doubles __attribute__((__vector_size__(16)));
typedef float port_four_floats __attribute__((__vector_size__(16)));

__attribute__((target("sse2"))) long port_host_lrint(double x)
{
	port_two_doubles value = {x, 0};
	return __builtin_ia32_cvtsd2si(value);
}

__attribute__((target("sse2"))) long port_host_lrintf(float x)
{
	port_four_floats value = {x, 0, 0, 0};
	return __builtin_ia32_cvtss2si(value);
}

#endif
