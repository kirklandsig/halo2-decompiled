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
#include "host_wave.h"
#include "host_faults.h" /* port_host_fault_stack */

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
/* a thread's times (its creation, its end, its time in kernel mode and in
   user mode, the last two in units of 100 ns), for the processor-time
   clocks */
PORT_IMPORT int __stdcall GetThreadTimes(void *thread, uint64_t *creation, uint64_t *end, uint64_t *kernel,
	uint64_t *user);
/* SYSTEM_INFO (36 bytes for x86): its processors' count is the word at 20 */
PORT_IMPORT void __stdcall GetSystemInfo(void *information);
PORT_IMPORT int __stdcall GetDiskFreeSpaceExW(const unsigned short *path, uint64_t *available, uint64_t *total,
	uint64_t *free_bytes);
PORT_IMPORT int __stdcall MultiByteToWideChar(unsigned int code_page, unsigned long flags, const char *text,
	int length, unsigned short *wide, int wide_length);

/* a file's attributes and times (WIN32_FILE_ATTRIBUTE_DATA, 36 bytes; the
   times as two words each, since the block is 4-byte aligned), asked by
   the wide name: the other form of the call is one of the runtime's own
   names. And an open file's times, by its system handle */
struct port_file_data
{
	unsigned long attributes;
	unsigned long creation[2], access[2], write[2]; /* low word, high word */
	unsigned long size_high, size_low;
};
PORT_IMPORT int __stdcall GetFileAttributesExW(const unsigned short *path, int level, struct port_file_data *data);
PORT_IMPORT int __stdcall GetFileTime(void *file, uint64_t *creation, uint64_t *access, uint64_t *write);
#define PORT_FILE_IS_LINK 0x400ul /* FILE_ATTRIBUTE_REPARSE_POINT */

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
/* a wait on a thread's handle (WaitForSingleObject is one of the runtime's
   own names) */
PORT_IMPORT long __stdcall NtWaitForSingleObject(void *handle, unsigned char alertable, const int64_t *timeout);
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
intptr_t __cdecl _get_osfhandle(int handle);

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
uintptr_t __cdecl _beginthreadex(void *security, unsigned int stack_size, unsigned int(__stdcall *routine)(void *),
	void *argument, unsigned int flags, unsigned int *id);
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

/* the writes and reads at an offset, one at a time (each moves the
   file's position and puts it back) */
static pthread_mutex_t port_offset_calls = PTHREAD_MUTEX_INITIALIZER;

ssize_t port_host_pwrite(int handle, const void *data, size_t size, off_t offset)
{
	long long position;
	int written = -1;
	pthread_mutex_lock(&port_offset_calls);
	position = _lseeki64(handle, 0, SEEK_CUR);
	if (position >= 0 && _lseeki64(handle, offset, SEEK_SET) >= 0)
	{
		int e;
		written = _write(handle, data, (unsigned int)size);
		e = errno;
		_lseeki64(handle, position, SEEK_SET);
		errno = e;
	}
	pthread_mutex_unlock(&port_offset_calls);
	return written;
}

ssize_t port_host_pread(int handle, void *data, size_t size, off_t offset)
{
	long long position;
	int got = -1;
	pthread_mutex_lock(&port_offset_calls);
	position = _lseeki64(handle, 0, SEEK_CUR);
	if (position >= 0 && _lseeki64(handle, offset, SEEK_SET) >= 0)
	{
		int e;
		got = _read(handle, data, (unsigned int)size);
		e = errno;
		_lseeki64(handle, position, SEEK_SET);
		errno = e;
	}
	pthread_mutex_unlock(&port_offset_calls);
	return got;
}

/* 1970-01-01 in the system's file times: units of 100 ns since 1601 */
#define PORT_UNIX_EPOCH_UNITS 116444736000000000LL

/* the C library's status, with the last write time from the system itself
   (units; 0: not known, and the C library's whole seconds stand). The C
   library rounds the time down to a second; the game compares file times
   exactly (its font table's with the one in its preferences), and the
   Linux build gives them in units of 100 ns too, so one file has one time
   to the game whichever build looks at it (round 298, lane 7's request of
   its round 340). A time before 1970 has negative seconds and nanoseconds
   from 0 up, as on Linux. */
static void port_status_from(struct stat *status, const struct port_stat64 *host, uint64_t units)
{
	status->st_mode = host->st_mode;
	status->st_size = host->st_size;
	status->st_mtim.tv_sec = host->st_mtime;
	status->st_mtim.tv_nsec = 0;
	if (units)
	{
		status->st_mtim.tv_sec = (int64_t)(units / 10000000u) - PORT_UNIX_EPOCH_UNITS / 10000000;
		status->st_mtim.tv_nsec = (long)(units % 10000000u) * 100;
	}
}

/* a file's last write time from the system, or 0 when it does not say or
   the name is a link's (whose own time this call gives, not that of the
   file it names) */
static uint64_t port_write_time(const char *path)
{
	unsigned short wide[1024];
	struct port_file_data data;
	if (!MultiByteToWideChar(0 /* the ANSI code page, as the C library reads the name */, 0, path, -1, wide, 1024) ||
		!GetFileAttributesExW(wide, 0 /* the standard block */, &data) || (data.attributes & PORT_FILE_IS_LINK))
		return 0;
	return ((uint64_t)data.write[1] << 32) | data.write[0];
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
	port_status_from(status, &host, port_write_time(trimmed));
	return 0;
}

int port_host_fstat(int handle, struct stat *status)
{
	struct port_stat64 host;
	uint64_t units = 0;
	if (_fstat64(handle, &host) != 0)
		return -1;
	if (!GetFileTime((void *)_get_osfhandle(handle), NULL, NULL, &units))
		units = 0;
	port_status_from(status, &host, units);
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

static int port_thread_clock_time(void *thread, struct timespec *now);
static void *port_thread_clock_handle(clockid_t clock);

int port_host_clock_gettime(clockid_t clock, struct timespec *now)
{
	if (clock == CLOCK_THREAD_CPUTIME_ID)
		return port_thread_clock_time(GetCurrentThread(), now);
	if ((clock & 3) == 2)
		return port_thread_clock_time(port_thread_clock_handle(clock), now);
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

/* the calling thread's id, asked for at every mutex lock, unlock and
   condition wait. The system's own current-thread-id call reads it from
   the thread's information block, with no request to the system; the id
   of the current thread's handle (GetThreadId) is the same id but asks
   the system for it, which under Wine is a request to the Wine server
   (some 30 to 50 microseconds, one at a time for every Wine process), and
   made a Windows build run at a third of the Linux build's pace. The
   system's call has a name the game uses, which the runtime defines (see
   host_windows.h), so it may not be imported: it is looked up once by
   name in kernel32.dll. Threads that ask before the look-up is done make
   it too (the same address); should it fail, the handle's id */
typedef unsigned long (__stdcall *port_thread_id_call)(void);
static port_thread_id_call port_thread_id_system;
static int port_thread_id_looked_up;

unsigned long port_host_thread_id(void)
{
	port_thread_id_call call = __atomic_load_n(&port_thread_id_system, __ATOMIC_ACQUIRE);
	if (!call && !__atomic_load_n(&port_thread_id_looked_up, __ATOMIC_ACQUIRE))
	{
		void *library = LoadLibraryA("kernel32.dll");
		call = library ? (port_thread_id_call)GetProcAddress(library, "GetCurrentThreadId") : NULL;
		__atomic_store_n(&port_thread_id_system, call, __ATOMIC_RELEASE);
		__atomic_store_n(&port_thread_id_looked_up, 1, __ATOMIC_RELEASE);
	}
	return call ? call() : GetThreadId(GetCurrentThread());
}

/* where the calling thread's id comes from: 1 for the system's
   current-thread-id call, 0 for the thread handle's id (for the test) */
int port_host_thread_id_source(void)
{
	port_host_thread_id();
	return __atomic_load_n(&port_thread_id_system, __ATOMIC_ACQUIRE) != NULL;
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
   reader is done with it.

   A thread that may be joined keeps its handle (_beginthreadex gives it to
   the caller; _beginthread's is closed by the C library when the thread
   ends), and pthread_join waits on it after the routine's result is in:
   the thread has then left this file's code and the C library's, as
   glibc's join waits for the thread's end. Without that wait, a library
   (a DLL) built with the host layer could not be unloaded safely after
   joining its threads: a thread joined a moment before could still be in
   port_thread_entry, which lives in the library. A thread detached while
   it runs keeps its handle until it ends (it closes the handle itself, as
   it frees its record), so its processor-time clock can be read until
   then; pthread_detach closes the handle of a thread that has ended. */
struct port_thread_record
{
	void *(*routine)(void *);
	void *argument;
	void *result;
	void *handle;
	int finished;
	int detached;
};

static void *port_threads_lock;    /* SRWLOCK */
static void *port_threads_changed; /* CONDITION_VARIABLE */

/* the start-up's room at the bottom of a thread's stack for a stack
   overflow's report (windows/start.c, "A stack overflow"), kept by each
   thread before its routine runs; a weak name, null in a library built
   with the host layer and no start-up, whose threads keep none */
void __cdecl port_windows_stack_room(void) __attribute__((weak));

/* host_faults.h's alternate signal stack for a stack overflow's report
   is Linux's (sse_fixup.c); on Windows the start-up keeps its room on the
   main thread before main and on each thread started here, so there is
   nothing to do: 1 when the program has the start-up, 0 without it */
int PORT_HOST_CALL port_host_fault_stack(void)
{
	return port_windows_stack_room != NULL;
}

static void port_thread_run(struct port_thread_record *record)
{
	void *result;
	if (port_windows_stack_room)
		port_windows_stack_room();
	result = record->routine(record->argument);
	AcquireSRWLockExclusive(&port_threads_lock);
	if (record->detached)
	{
		/* its handle, kept since pthread_detach (null for a thread made
		   detached, whose handle is the C library's), closed here; the
		   thread goes on to its end */
		void *handle = record->handle;
		free(record);
		ReleaseSRWLockExclusive(&port_threads_lock);
		if (handle)
			NtClose(handle);
		return;
	}
	record->result = result;
	record->finished = 1;
	WakeAllConditionVariable(&port_threads_changed);
	ReleaseSRWLockExclusive(&port_threads_lock);
}

/* a detached thread: _beginthread's routine */
static void __cdecl port_thread_entry(void *start)
{
	port_thread_run((struct port_thread_record *)start);
}

/* a thread that may be joined: _beginthreadex's routine */
static unsigned int __stdcall port_thread_entry_joinable(void *start)
{
	port_thread_run((struct port_thread_record *)start);
	return 0;
}

/* _beginthread for a detached thread: the C library closes its handle when
   it ends (CloseHandle is one of the runtime's own names); _beginthreadex
   for one that may be joined, whose handle is the record's until
   pthread_join or pthread_detach closes it */
int pthread_create(pthread_t *thread, const pthread_attr_t *attributes, void *(*routine)(void *), void *argument)
{
	struct port_thread_record *record = (struct port_thread_record *)calloc(1, sizeof(*record));
	int detached = attributes && attributes->detached;
	unsigned int stack_size = attributes ? (unsigned int)attributes->stack_size : 0;
	uintptr_t handle;
	if (!record)
		return ENOMEM;
	record->routine = routine;
	record->argument = argument;
	record->detached = detached;
	/* set before the thread can end: a detached thread frees its record */
	*thread = detached ? 0 : (pthread_t)(uintptr_t)record;
	if (detached)
		handle = _beginthread(port_thread_entry, stack_size, record) == (uintptr_t)-1 ? 0 : 1;
	else
	{
		/* the record holds the handle before anyone may join (the caller
		   has not had the thread's name yet) */
		handle = _beginthreadex(NULL, stack_size, port_thread_entry_joinable, record, 0, NULL);
		record->handle = (void *)handle;
	}
	if (!handle)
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
	void *value, *handle;
	if (!record)
		return EINVAL;
	AcquireSRWLockExclusive(&port_threads_lock);
	while (!record->finished)
		SleepConditionVariableSRW(&port_threads_changed, &port_threads_lock, PORT_INFINITE, 0);
	value = record->result;
	handle = record->handle;
	free(record);
	ReleaseSRWLockExclusive(&port_threads_lock);
	/* the thread itself to its end (above) */
	if (handle)
	{
		NtWaitForSingleObject(handle, 0, NULL);
		NtClose(handle);
	}
	if (result)
		*result = value;
	return 0;
}

int pthread_detach(pthread_t thread)
{
	struct port_thread_record *record = (struct port_thread_record *)(uintptr_t)thread;
	void *handle;
	if (!record)
		return 0; /* detached from its start */
	AcquireSRWLockExclusive(&port_threads_lock);
	/* a thread that has ended: its record and handle go now; one that
	   runs keeps both, and closes them at its end (port_thread_run) */
	handle = NULL;
	if (record->finished)
	{
		handle = record->handle;
		free(record);
	}
	else
		record->detached = 1;
	ReleaseSRWLockExclusive(&port_threads_lock);
	if (handle)
		NtClose(handle);
	return 0;
}

int sched_yield(void)
{
	SleepEx(0, 0);
	return 0;
}

/* a thread's processor-time clock: its record's address with 2 in its two
   low bits (a record, from calloc, is aligned to 8 at least), which no
   other clock's number has (0, 1 and 3 are the header's clocks); the
   record's handle is read when the clock is (until the thread ends) */
int pthread_getcpuclockid(pthread_t thread, clockid_t *clock)
{
	uintptr_t record = (uintptr_t)thread;
	if (!record || (record & 3))
		return ESRCH;
	*clock = (clockid_t)(record | 2);
	return 0;
}

static void *port_thread_clock_handle(clockid_t clock)
{
	struct port_thread_record *record =
		(struct port_thread_record *)((uintptr_t)(unsigned int)clock & ~(uintptr_t)3);
	return record ? record->handle : NULL;
}

/* a thread's processor time: its time in kernel and in user mode (in the
   system's units of 100 ns, counted at its scheduler's ticks); -1 with
   errno EINVAL when the thread's handle is gone or its times cannot be
   read */
static int port_thread_clock_time(void *thread, struct timespec *now)
{
	uint64_t creation, end, kernel, user, units;
	if (!thread || !GetThreadTimes(thread, &creation, &end, &kernel, &user))
	{
		errno = EINVAL;
		return -1;
	}
	units = kernel + user;
	now->tv_sec = (int64_t)(units / 10000000u);
	now->tv_nsec = (long)(units % 10000000u) * 100;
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

/* sysconf by name (the header): the page, and the system's count of
   logical processors (SYSTEM_INFO's word at 20; for a 32-bit program
   the system gives 32 at most) */
long port_host_sysconf(int name)
{
	if (name == _SC_PAGESIZE)
		return 4096L;
	if (name == _SC_NPROCESSORS_ONLN)
	{
		unsigned long information[9] = {0};
		GetSystemInfo(information);
		return information[5] ? (long)information[5] : 1L;
	}
	errno = EINVAL;
	return -1L;
}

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

/* ---- the system's wave calls (host_wave.h) ---- */

/* the libraries loaded so far, by name, each with its table; guarded by
   one slim lock (a load is rare) */
static struct
{
	char name[260];
	struct port_wave_calls calls;
} port_wave_loaded[PORT_WAVE_LIBRARIES];
static int port_wave_count;
static void *port_wave_lock; /* SRWLOCK */

/* each call's name and its place in the table */
static const struct
{
	const char *name;
	size_t offset;
} port_wave_names[] = {
	{"waveInOpen", offsetof(struct port_wave_calls, in_open)},
	{"waveInPrepareHeader", offsetof(struct port_wave_calls, in_prepare)},
	{"waveInAddBuffer", offsetof(struct port_wave_calls, in_add)},
	{"waveInStart", offsetof(struct port_wave_calls, in_start)},
	{"waveInReset", offsetof(struct port_wave_calls, in_reset)},
	{"waveInUnprepareHeader", offsetof(struct port_wave_calls, in_unprepare)},
	{"waveInClose", offsetof(struct port_wave_calls, in_close)},
	{"waveOutOpen", offsetof(struct port_wave_calls, out_open)},
	{"waveOutPrepareHeader", offsetof(struct port_wave_calls, out_prepare)},
	{"waveOutWrite", offsetof(struct port_wave_calls, out_write)},
	{"waveOutReset", offsetof(struct port_wave_calls, out_reset)},
	{"waveOutUnprepareHeader", offsetof(struct port_wave_calls, out_unprepare)},
	{"waveOutClose", offsetof(struct port_wave_calls, out_close)},
	{"waveOutPause", offsetof(struct port_wave_calls, out_pause)},
	{"waveOutRestart", offsetof(struct port_wave_calls, out_restart)},
};
#define PORT_WAVE_INPUT_CALLS 7  /* the first seven are the input's set */
#define PORT_WAVE_OUTPUT_CALLS 6 /* the next six the output's; the last two are more */
#define PORT_WAVE_CALLS ((int)(sizeof(port_wave_names) / sizeof(port_wave_names[0])))

const struct port_wave_calls *PORT_HOST_CALL port_host_wave_calls(const char *library)
{
	const struct port_wave_calls *result = NULL;
	const char *name = library && *library ? library : "winmm.dll";
	int i;
	if (strlen(name) >= sizeof(port_wave_loaded[0].name))
		return NULL;
	AcquireSRWLockExclusive(&port_wave_lock);
	for (i = 0; i < port_wave_count && !result; i++)
		if (strcmp(port_wave_loaded[i].name, name) == 0)
			result = &port_wave_loaded[i].calls;
	if (!result && port_wave_count < PORT_WAVE_LIBRARIES)
	{
		void *loaded = port_host_dlopen(name, 0);
		if (loaded)
		{
			struct port_wave_calls *calls = &port_wave_loaded[port_wave_count].calls;
			int found_in = 0, found_out = 0;
			memset(calls, 0, sizeof(*calls));
			for (i = 0; i < PORT_WAVE_CALLS; i++)
			{
				port_library_call call = GetProcAddress(loaded, port_wave_names[i].name);
				/* a function's address into its place: bytes, since C has no
				   conversion between the two kinds of pointer */
				memcpy((char *)calls + port_wave_names[i].offset, &call, sizeof(call));
				if (call && i < PORT_WAVE_INPUT_CALLS + PORT_WAVE_OUTPUT_CALLS)
					*(i < PORT_WAVE_INPUT_CALLS ? &found_in : &found_out) += 1;
			}
			calls->input = found_in == PORT_WAVE_INPUT_CALLS;
			calls->output = found_out == PORT_WAVE_OUTPUT_CALLS;
			strcpy(port_wave_loaded[port_wave_count].name, name);
			result = calls;
			port_wave_count++;
		}
	}
	ReleaseSRWLockExclusive(&port_wave_lock);
	return result;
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
