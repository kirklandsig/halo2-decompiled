/* port/runtime/host_windows.c: the host calls of host_windows.h that are
   more than a rename, for a Windows build of the runtime: files and
   folders by their wide names ("names", below), folder listings on the C
   library;
   the clocks, sleeps and threads; mutexes and conditions on slim locks and
   condition variables; per-thread values; virtual memory on the process
   itself; libraries loaded at run time; C99's rounding to an integer.
   Every Windows call here is one whose name the game does not use
   (host_windows.h says why). Built only for Windows. */

#ifdef _WIN32

#include "host_windows.h"
#include "host_wave.h"
#include "monotonic.h"
#include "host_faults.h" /* port_host_fault_stack */

/* ---- the host's calls (kernel32.dll, ntdll.dll; standard calls) ---- */

#define PORT_IMPORT __declspec(dllimport)
#define PORT_INFINITE 0xFFFFFFFFu

PORT_IMPORT void __stdcall AcquireSRWLockExclusive(void **lock);
PORT_IMPORT void __stdcall ReleaseSRWLockExclusive(void **lock);
PORT_IMPORT void __stdcall AcquireSRWLockShared(void **lock);
PORT_IMPORT void __stdcall ReleaseSRWLockShared(void **lock);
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
/* a thread's times (its creation, its end, its time in kernel mode and in
   user mode, the last two in units of 100 ns), for the processor-time
   clocks */
PORT_IMPORT int __stdcall GetThreadTimes(void *thread, uint64_t *creation, uint64_t *end, uint64_t *kernel,
	uint64_t *user);
/* SYSTEM_INFO (36 bytes for x86): its processors' count is the word at 20 */
PORT_IMPORT void __stdcall GetSystemInfo(void *information);
PORT_IMPORT int __stdcall GetDiskFreeSpaceExW(const unsigned short *path, uint64_t *available, uint64_t *total,
	uint64_t *free_bytes);
PORT_IMPORT int __stdcall GetVolumeInformationByHandleW(void *file, unsigned short *name, unsigned long name_size,
	unsigned long *serial, unsigned long *longest_name, unsigned long *flags, unsigned short *system,
	unsigned long system_size);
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
PORT_IMPORT int __stdcall GetFileInformationByHandle(void *file, void *information);
PORT_IMPORT unsigned long __stdcall GetModuleFileNameW(void *module, unsigned short *name, unsigned long size);
PORT_IMPORT unsigned long __stdcall GetEnvironmentVariableW(const unsigned short *name, unsigned short *value, unsigned long size);
PORT_IMPORT unsigned long __stdcall GetLongPathNameW(const unsigned short *path, unsigned short *whole, unsigned long size);
PORT_IMPORT int __stdcall GetFileAttributesExW(const unsigned short *path, int level, struct port_file_data *data);
PORT_IMPORT int __stdcall GetFileTime(void *file, uint64_t *creation, uint64_t *access, uint64_t *write);
#define PORT_FILE_READ_ONLY 0x1ul  /* FILE_ATTRIBUTE_READONLY */
#define PORT_FILE_IS_FOLDER 0x10ul /* FILE_ATTRIBUTE_DIRECTORY */
#define PORT_FILE_IS_LINK 0x400ul  /* FILE_ATTRIBUTE_REPARSE_POINT */

/* files and folders by their wide names (below) */
PORT_IMPORT void *__stdcall CreateFileW(const unsigned short *path, unsigned long access, unsigned long share,
	void *security, unsigned long disposition, unsigned long flags, void *template_file);
PORT_IMPORT int __stdcall DeleteFileW(const unsigned short *path);
PORT_IMPORT int __stdcall CreateDirectoryW(const unsigned short *path, void *security);
PORT_IMPORT int __stdcall RemoveDirectoryW(const unsigned short *path);
PORT_IMPORT int __stdcall MoveFileExW(const unsigned short *from, const unsigned short *to, unsigned long flags);
PORT_IMPORT int __stdcall SetFileAttributesW(const unsigned short *path, unsigned long attributes);
PORT_IMPORT unsigned long __stdcall GetFullPathNameW(const unsigned short *path, unsigned long size,
	unsigned short *full, unsigned short **last);
PORT_IMPORT int __stdcall WideCharToMultiByte(unsigned int code_page, unsigned long flags, const unsigned short *wide,
	int wide_length, char *text, int size, const char *instead, int *used_instead);
/* a change made to an open file, by the kind of change (Windows Vista and
   later; a kind the system or the file system does not know fails) */
PORT_IMPORT int __stdcall SetFileInformationByHandle(void *file, int kind, const void *data, unsigned long size);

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
PORT_IMPORT unsigned long __stdcall GetCurrentProcessId(void);
PORT_IMPORT int __stdcall GetConsoleMode(void *console, unsigned long *mode);
PORT_IMPORT int __stdcall WriteConsoleW(void *console, const unsigned short *text, unsigned long length,
	unsigned long *written, void *reserved);
/* a wait on a thread's handle (WaitForSingleObject is one of the runtime's
   own names) */
PORT_IMPORT long __stdcall NtWaitForSingleObject(void *handle, unsigned char alertable, const int64_t *timeout);
PORT_IMPORT unsigned long __stdcall RtlGetLastWin32Error(void);
/* the system's own word for the last failure, which tells apart what the
   last error does not (port_name_error, below) */
PORT_IMPORT long __stdcall RtlGetLastNtStatus(void);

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

int __cdecl _open_osfhandle(intptr_t file, int flags);
FILE *__cdecl _fdopen(int handle, const char *mode);
int __cdecl _vsnprintf(char *buffer, size_t size, const char *format, va_list arguments);
/* the C library's fputs and fputc, under other names here (fputs and
   fputc are the header's) */
int __cdecl port_c_fputs(const char *text, FILE *stream) __asm__("_fputs");
int __cdecl port_c_fputc(int character, FILE *stream) __asm__("_fputc");
int64_t __cdecl _time64(int64_t *now);

/* struct _stat64 and struct _wfinddata64_t, as the C library lays them out */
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
int __cdecl _fstat64(int handle, struct port_stat64 *status);
intptr_t __cdecl _get_osfhandle(int handle);

struct port_finddata64
{
	unsigned int attrib;
	int64_t time_create;
	int64_t time_access;
	int64_t time_write;
	int64_t size;
	unsigned short name[260];
};
intptr_t __cdecl _wfindfirst64(const unsigned short *pattern, struct port_finddata64 *data);
int __cdecl _wfindnext64(intptr_t handle, struct port_finddata64 *data);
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

static int port_errors_busy;

int port_host_errors_hold(void)
{
	/* by the clock: a moment is 1 ms or, by the system's usual timer, 16 */
	int64_t until = -1;
	while (__atomic_exchange_n(&port_errors_busy, 1, __ATOMIC_ACQUIRE))
	{
		const struct timespec moment = {0, 1000000};
		int64_t at = port_monotonic_ms();
		if (until < 0)
			until = at + 2000;
		if (at >= until)
			return 0;
		nanosleep(&moment, NULL);
	}
	return 1;
}

void port_host_errors_free(void)
{
	__atomic_store_n(&port_errors_busy, 0, __ATOMIC_RELEASE);
}

static int port_error_write(const char *text, size_t length)
{
	const int held = port_host_errors_hold();
	const int written = _write(2, text, (unsigned int)length);
	if (held)
		port_host_errors_free();
	return written;
}

void port_host_error_text(const char *text)
{
	port_error_write(text, strlen(text));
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
	const char byte = (char)character;
	if (stream != stderr)
		return port_c_fputc(character, stream);
	return port_error_write(&byte, 1) == 1 ? (unsigned char)byte : EOF;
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

/* ---- names ----

   What a Windows PC does with a file's name and Wine does not show (or
   shows only in part), and what the calls below do about it:

   - Letters. The runtime's paths are bytes, and the plain calls read them
     in the process's code page. A folder with a letter that page lacks (a
     user's name in another alphabet) cannot be named at all. The start-up's
     manifest makes the code page UTF-8 (windows/start.c), so the bytes can
     name every file; the calls here turn them into the system's own 16-bit
     names by that page.
   - Length. The system's plain form of a path ends at 260 characters (248
     for a folder that is made); Wine has no such limit. The form with
     "\\?\" in front takes 32,767. It is read as it is: whole from the
     drive, backslashes only, no "." or "..", so the path is put in order
     first.
   - Names. The plain form takes "con", "prn", "aux", "nul", "com1" to
     "com9" and "lpt1" to "lpt9", with any ending, for a device, and drops a
     dot or a space at a name's end. The longer form does neither.
   - Sharing. The C library's open lets no one delete the file or put
     another in its place while it is open; the game does not know such a
     rule, and Linux has none. The open here allows both, and the delete
     takes the name away at once (POSIX's rule) where the file system can.
   - Renames. The system's plain rename refuses to replace a file that is
     open, however it was opened. The rename here asks for POSIX's rule
     first (Windows 10 and later, on NTFS), and where that is not known
     moves the open file aside, puts the new one in its place and deletes
     the old one ("port_rename_aside").
   - Names on their way out. A file that was deleted and is still open
     somewhere (or whose delete is just being made on another thread) keeps
     its name, and every call on that name fails with access denied. The
     file is gone for its deleter, so an open, a status or a delete says
     that nothing has the name; a call that wants the name for a new file
     tries again.
   - Tables. The C library has room for 2,048 open files in all (8,192 in
     the newer one) and 512 streams. An open that finds no room must leave
     the disk as it was, as Linux's does, so a file is emptied only once it
     has its place in the table, and one just made is taken away again.
   - Other programs. A virus scanner, an indexer or a backup may hold a file
     for a moment after it was written, and a delete, a rename or an open
     then fails though nothing is wrong. Those are tried again, four times
     in 71 ms at most.
   - Status. The C library in the system folder reads a file's size from
     its folder's entry, which Windows brings up to date only when the file
     is closed: the size of a file being written came back old. The size,
     the kind and the time are asked of the file itself here.
   - Length again: the C library makes a file longer by writing zeros, all
     of them; the system's own call sets the length at once (the game sets a
     map copy's whole length before it copies). */

#define PORT_INVALID_HANDLE ((void *)(intptr_t)-1)

/* the last error of a name whose file is deleted and not gone yet
   (port_name_error): no error of the system's */
#define PORT_NAME_GOING 0x20000056ul
/* a file cannot take a folder's name (port_rename_once), as little */
#define PORT_NAME_IS_FOLDER 0x20000010ul
#define PORT_NAME_ASIDE 0x20000011ul /* a rename that needs the lock alone */

/* the system's error for a failed call, as an errno */
static int port_errno_from(unsigned long error)
{
	switch (error)
	{
	case PORT_NAME_GOING: /* deleted, and still open somewhere */
	case 2:   /* file not found */
	case 3:   /* path not found */
	case 15:  /* no such drive */
	case 53:  /* no such network path */
	case 67:  /* no such network name */
	case 123: /* a name the system does not take: nothing has it */
	case 161: /* a bad path */
		return ENOENT;
	case PORT_NAME_IS_FOLDER: return EISDIR;
	case 4: return EMFILE;
	case 5:  /* access denied */
	case 16: /* the current folder */
	case 32: /* a sharing violation */
	case 33: /* a locked part */
		return EACCES;
	case 6: return EBADF;
	case 8:
	case 14: return ENOMEM;
	case 17: return EXDEV;
	case 19: return EROFS;
	case 39:
	case 112:
	case 1295: /* the user's share of the disk */
		return ENOSPC;
	case 80:
	case 183: return EEXIST;
	case 87: return EINVAL;
	case 145: return ENOTEMPTY;
	case 206: return ENAMETOOLONG;
	case 267: return ENOTDIR;
	default: return EIO;
	}
}

static int port_fails_with(unsigned long error)
{
	errno = port_errno_from(error);
	return -1;
}

static int port_file_fails(void)
{
	return port_fails_with(RtlGetLastWin32Error());
}

int port_host_io_failed(int flush)
{
	/* the error the library got from the system, 0 where the failure is a
	   find of its own (a handle that is none, nothing written). It says bad
	   handle itself for a file opened for the other way, the system's 5.
	   On a flush the same 5 means the disk refused the write. */
	unsigned long error = *__doserrno();
	if (error && !(error == 5 && !flush && errno == EBADF))
		errno = port_errno_from(error);
	return -1;
}

/* the last call's failure, with the one case of access denied that means
   something else told apart: the name's file is deleted and not gone yet
   ("Names on their way out", above; the system's status for it is
   0xc0000056) */
static unsigned long port_name_error(void)
{
	unsigned long error = RtlGetLastWin32Error();
	return error == 5 && (unsigned long)RtlGetLastNtStatus() == 0xc0000056ul ? PORT_NAME_GOING : error;
}

/* what a failed call wanted with its name, for port_try_again */
enum port_name_use
{
	PORT_NAME_FOUND, /* a file that is there */
	PORT_NAME_MADE,  /* the name for something new */
	PORT_NAME_TAKEN  /* the name taken away, or given to another file */
};

/* whether a failed call is worth another try, after a wait: another
   program holds the file (32, 33); or the name is wanted for a new file
   and its old one is on its way out; or, for a call that takes a name
   away, another program may hold it (access denied, or a folder not
   empty: a file deleted while another program has it open keeps its name
   until it is closed, on a file system without POSIX's delete) */
static int port_try_again(unsigned long error, int *tries, enum port_name_use use)
{
	static const unsigned char waits[] = {1, 10, 20, 40}; /* ms */
	if (*tries >= (int)sizeof(waits) ||
		!(error == 32 || error == 33 || (use != PORT_NAME_FOUND && error == PORT_NAME_GOING) ||
		(use == PORT_NAME_TAKEN && (error == 5 || error == 145))))
		return 0;
	SleepEx(waits[(*tries)++], 0);
	return 1;
}

static int port_separator(unsigned short c)
{
	return c == '/' || c == '\\';
}

/* whether the plain form reads a path's part as something else than its
   own name (above); "." and ".." are not names */
static int port_name_is_special(const unsigned short *name, int length)
{
	static const char devices[][8] = {"CON", "PRN", "AUX", "NUL", "COM", "LPT", "CONIN$", "CONOUT$"};
	int stem = 0, i, k;
	if (length == 0 || (name[0] == '.' && (length == 1 || (length == 2 && name[1] == '.'))))
		return 0;
	if (name[length - 1] == '.' || name[length - 1] == ' ')
		return 1;
	while (stem < length && name[stem] != '.' && name[stem] != ':')
		stem++;
	while (stem > 0 && name[stem - 1] == ' ')
		stem--;
	for (i = 0; i < (int)(sizeof(devices) / sizeof(devices[0])); i++)
	{
		int numbered = i == 4 || i == 5; /* COM and LPT, with one digit */
		for (k = 0; devices[i][k] && k < stem; k++)
			if ((name[k] >= 'a' && name[k] <= 'z' ? name[k] - 0x20 : name[k]) != devices[i][k])
				break;
		if (devices[i][k])
			continue;
		if (numbered ? stem == k + 1 && ((name[k] >= '1' && name[k] <= '9') || name[k] == 0xb9 || name[k] == 0xb2 ||
			name[k] == 0xb3) : stem == k)
			return 1;
	}
	return 0;
}

/* a relative path with a folder in it, made whole: the current folder in
   front of it, in the same buffer */
static __attribute__((noinline)) int port_name_from_here(unsigned short *path, int *length, int size)
{
	static const unsigned short here[] = {'.', 0};
	unsigned short folder[PORT_HOST_WIDE_SIZE];
	unsigned long got = GetFullPathNameW(here, PORT_HOST_WIDE_SIZE, folder, NULL);
	int i, lead = (int)got;
	if (got == 0 || got >= PORT_HOST_WIDE_SIZE)
		return -1;
	if (!port_separator(folder[lead - 1]))
		folder[lead++] = '\\';
	if (*length + lead >= size)
		return -1;
	for (i = *length; i >= 0; i--)
		path[i + lead] = path[i];
	for (i = 0; i < lead; i++)
		path[i] = folder[i];
	*length += lead;
	return 0;
}

/* the characters a plain path may have: the system's 260 with the end,
   less the 12 a folder's path must leave, less a few */
#define PORT_PLAIN_PATH 240
/* the room in front for the longer form ("\\?\UNC\") */
#define PORT_NAME_LEAD 8

/* Build the extended form in the space before name. Resolve dot components
   here because the system takes an extended path literally. */
static void port_build_extended_path(const unsigned short *name, int length, int network, unsigned short *wide)
{
	int from = 2, to = 0, root, bottom, i;
	wide[to++] = '\\';
	wide[to++] = '\\';
	wide[to++] = '?';
	wide[to++] = '\\';
	if (network)
	{
		/* the server and its share are the root */
		wide[to++] = 'U';
		wide[to++] = 'N';
		wide[to++] = 'C';
		root = 2;
	}
	else
	{
		wide[to++] = name[0];
		wide[to++] = ':';
		root = 0;
	}
	bottom = to; /* ".." goes no further up than this */
	while (from < length)
	{
		int start;
		while (from < length && port_separator(name[from]))
			from++;
		start = from;
		while (from < length && !port_separator(name[from]))
			from++;
		if (from == start || (from - start == 1 && name[start] == '.'))
			continue;
		if (from - start == 2 && name[start] == '.' && name[start + 1] == '.')
		{
			while (to > bottom && wide[to - 1] != '\\')
				to--;
			if (to > bottom)
				to--;
			continue;
		}
		wide[to++] = '\\';
		for (i = start; i < from; i++)
			wide[to++] = name[i];
		if (root > 0 && --root == 0)
			bottom = to;
	}
	if (!network && to == bottom)
		wide[to++] = '\\'; /* the drive's own folder */
	wide[to] = 0;
}

int port_host_wide_name(const char *path, unsigned short *wide, int size)
{
	/* read behind the room, so the longer form is built from the buffer's
	   start: what is written never passes what is still to be read */
	unsigned short *name = wide + PORT_NAME_LEAD;
	int length, from, i, separators = 0, special, network;
	length = size > PORT_NAME_LEAD ? MultiByteToWideChar(0 /* the process's code page */, 0, path, -1, name,
		size - PORT_NAME_LEAD) : 0;
	if (length <= 0)
	{
		errno = ENAMETOOLONG;
		return -1;
	}
	length--;
	for (i = 0; i < length; i++)
		separators += port_separator(name[i]);
	if (separators && !port_separator(name[0]) && name[1] != ':' &&
		port_name_from_here(name, &length, size - PORT_NAME_LEAD) != 0)
	{
		errno = ENAMETOOLONG;
		return -1;
	}
	network = port_separator(name[0]) && port_separator(name[1]) && name[2] != '?' && name[2] != '.';
	special = length >= PORT_PLAIN_PATH;
	for (from = 0; from < length && !special; from = i + 1)
	{
		for (i = from; i < length && !port_separator(name[i]); i++)
			;
		special = port_name_is_special(name + from, i - from);
	}
	if (!special || !(network || (name[1] == ':' && port_separator(name[2]))))
	{
		/* the plain form: a name alone, a whole path with nothing special
		   in it, or the longer form given already, in which the system
		   knows no other separator */
		for (i = 0; i <= length; i++)
			wide[i] = name[i] == '/' ? '\\' : name[i];
		return 0;
	}
	port_build_extended_path(name, length, network, wide);
	return 0;
}

/* ---- files ---- */

/* the system's words for an open: reading, writing and deleting; shared
   with readers, writers and deletes; the dispositions */
#define PORT_ACCESS_READ 0x80000000ul
#define PORT_ACCESS_WRITE 0x40000000ul
#define PORT_ACCESS_DELETE 0x00010000ul
#define PORT_SHARE_ALL 7ul
#define PORT_MAKE_NEW 1ul
#define PORT_OPEN_EXISTING 3ul
#define PORT_OPEN_ALWAYS 4ul
#define PORT_FILE_NORMAL 0x80ul
#define PORT_OPEN_LINK_ITSELF 0x00200000ul /* a link's own entry, not its file */
#define PORT_OPEN_FOLDER_TOO 0x02000000ul
#define PORT_ACCESS_STATUS 0x80ul /* what a file is, and no more */

/* the kinds of SetFileInformationByHandle used, and the words of a delete:
   delete, at once by POSIX's rule, a read-only file too */
#define PORT_CHANGE_END_OF_FILE 6
#define PORT_CHANGE_DELETE_EX 21
#define PORT_CHANGE_NAME_EX 22
#define PORT_DELETE_WORDS 0x13ul

/* held shared by each call that looks a file's name up, and alone by the
   two that take more than one step on a name: a rename that has to move the
   old file aside first (no thread of the program finds the name empty
   between its steps), and a delete (the system lets two threads mark one
   file deleted and tells both that they did it; by POSIX's rule the second
   finds nothing) */
static void *port_names_lock; /* SRWLOCK */

static int port_delete(const unsigned short *wide);

/* the C library's words for a handle it is given */
#define PORT_O_APPEND 0x0008
#define PORT_O_TEXT 0x4000
#define PORT_O_BINARY 0x8000

/* an open of a name by the C library's flags, up to the C library's place
   for it (words: how that is to treat it): the place's number, or -1. A
   file that must be emptied is not yet (the caller does it), and
   *made says whether the file is new, so an open that fails later can
   leave the disk as it was (port_opened_undo) */
static int port_open_place(const unsigned short *wide, int flags, int words, int *made)
{
	/* a file is emptied through its handle, which needs the right to write */
	unsigned long access = (flags & O_RDWR) ? PORT_ACCESS_READ | PORT_ACCESS_WRITE :
		(flags & O_WRONLY) ? PORT_ACCESS_WRITE : PORT_ACCESS_READ | ((flags & O_TRUNC) ? PORT_ACCESS_WRITE : 0);
	unsigned long disposition = !(flags & O_CREAT) ? PORT_OPEN_EXISTING : (flags & O_EXCL) ? PORT_MAKE_NEW :
		PORT_OPEN_ALWAYS;
	int tries = 0, place;
	for (;;)
	{
		unsigned long error;
		void *file;
		AcquireSRWLockShared(&port_names_lock);
		file = CreateFileW(wide, access, PORT_SHARE_ALL, NULL, disposition, PORT_FILE_NORMAL, NULL);
		error = file == PORT_INVALID_HANDLE ? port_name_error() : RtlGetLastWin32Error();
		ReleaseSRWLockShared(&port_names_lock);
		if (file == PORT_INVALID_HANDLE)
		{
			if (port_try_again(error, &tries, (flags & O_CREAT) ? PORT_NAME_MADE : PORT_NAME_FOUND))
				continue;
			port_fails_with(error == PORT_NAME_GOING && (flags & O_CREAT) ? 5 : error);
			return -1;
		}
		/* PORT_OPEN_ALWAYS says 183 when the file was there */
		*made = disposition == PORT_MAKE_NEW || (disposition == PORT_OPEN_ALWAYS && error != 183);
		place = _open_osfhandle((intptr_t)file, words);
		if (place < 0)
		{
			NtClose(file);
			if (*made)
				port_delete(wide);
			errno = EMFILE;
		}
		return place;
	}
}

/* gives an open up: its place, its file and, when it was new, its name */
static void port_opened_undo(const unsigned short *wide, int place, int made)
{
	int e = errno;
	_close(place);
	if (made)
		port_delete(wide);
	errno = e;
}

int port_host_open(const char *path, int flags, int mode)
{
	unsigned short wide[PORT_HOST_WIDE_SIZE];
	int place, made = 0;
	(void)mode;
	if (port_host_wide_name(path, wide, PORT_HOST_WIDE_SIZE) != 0)
		return -1;
	place = port_open_place(wide, flags, PORT_O_BINARY, &made);
	if (place >= 0 && (flags & O_TRUNC) && !made && port_host_ftruncate(place, 0) != 0)
	{
		port_opened_undo(wide, place, made);
		return -1;
	}
	return place;
}

/* a stream on a file opened by the layer's own rules: it may be deleted or
   replaced while the stream is open, and is tried again when it is held.
   The modes are C's: r, w or a, then in any order + (reading and writing),
   b (bytes as they are; without it a line ends with CR LF in the file), x
   (a new file only), and e and t, which change nothing here */
FILE *port_host_fopen(const char *path, const char *mode)
{
	unsigned short wide[PORT_HOST_WIDE_SIZE];
	char plain[4];
	int both = strchr(mode, '+') != NULL, bytes = strchr(mode, 'b') != NULL, length = 0;
	int flags, place, made = 0;
	FILE *stream;
	if (*mode != 'r' && *mode != 'w' && *mode != 'a')
	{
		errno = EINVAL;
		return NULL;
	}
	flags = both ? O_RDWR : *mode == 'r' ? O_RDONLY : O_WRONLY;
	if (*mode != 'r')
		flags |= O_CREAT | (*mode == 'w' ? O_TRUNC : 0) | (strchr(mode, 'x') ? O_EXCL : 0);
	plain[length++] = *mode;
	if (both)
		plain[length++] = '+';
	if (bytes)
		plain[length++] = 'b';
	plain[length] = 0;
	if (port_host_wide_name(path, wide, PORT_HOST_WIDE_SIZE) != 0)
		return NULL;
	place = port_open_place(wide, flags, (bytes ? PORT_O_BINARY : PORT_O_TEXT) | (*mode == 'a' ? PORT_O_APPEND : 0),
		&made);
	if (place < 0)
		return NULL;
	stream = _fdopen(place, plain);
	if (!stream)
	{
		errno = EMFILE;
		port_opened_undo(wide, place, made);
	}
	else if ((flags & O_TRUNC) && !made && port_host_ftruncate(place, 0) != 0)
	{
		int e = errno;
		fclose(stream); /* its place too */
		errno = e;
		stream = NULL;
	}
	return stream;
}

int port_host_ftruncate(int handle, long long size)
{
	void *file = (void *)_get_osfhandle(handle);
	if (file == PORT_INVALID_HANDLE)
		return -1; /* errno: the C library's */
	return SetFileInformationByHandle(file, PORT_CHANGE_END_OF_FILE, &size, sizeof(size)) ? 0 : port_file_fails();
}

int port_host_disk_fills_room(int handle)
{
	unsigned short system[16];
	void *file = (void *)_get_osfhandle(handle);
	return file != PORT_INVALID_HANDLE && GetVolumeInformationByHandleW(file, NULL, 0, NULL, NULL, NULL, system, 16) &&
		system[0] == 'F' && system[1] == 'A' && system[2] == 'T';
}

/* one try at a delete: by POSIX's rule (the name is free at once, whoever
   has the file open), else by the older call, which every file system has
   and which refuses a read-only file, so that mark is taken off first; the
   attributes as they were are then in *unmarked, for a caller that gives
   up. 1 when the file is deleted, 0 (the last error set) when not, -1 for a
   folder */
static int port_delete_once(const unsigned short *wide, unsigned long *unmarked)
{
	unsigned long words = PORT_DELETE_WORDS;
	struct port_file_data data;
	void *file = CreateFileW(wide, PORT_ACCESS_DELETE, PORT_SHARE_ALL, NULL, PORT_OPEN_EXISTING, PORT_OPEN_LINK_ITSELF,
		NULL);
	if (file != PORT_INVALID_HANDLE)
	{
		int done = SetFileInformationByHandle(file, PORT_CHANGE_DELETE_EX, &words, sizeof(words));
		NtClose(file);
		if (done)
			return 1;
	}
	else if (RtlGetLastWin32Error() == 2 || RtlGetLastWin32Error() == 3)
		return 0; /* no such file, or no such folder */
	if (GetFileAttributesExW(wide, 0, &data))
	{
		if ((data.attributes & (PORT_FILE_IS_FOLDER | PORT_FILE_IS_LINK)) == PORT_FILE_IS_FOLDER)
			return -1;
		if ((data.attributes & (PORT_FILE_READ_ONLY | PORT_FILE_IS_FOLDER)) == PORT_FILE_READ_ONLY &&
			SetFileAttributesW(wide, data.attributes & ~PORT_FILE_READ_ONLY))
			*unmarked = data.attributes;
	}
	return DeleteFileW(wide) != 0;
}

/* a file deleted, tried again while another program holds it: 0, or -1
   with errno set. Not called with the names' lock held */
static int port_delete(const unsigned short *wide)
{
	unsigned long unmarked = 0;
	int tries = 0;
	for (;;)
	{
		unsigned long error;
		int done;
		AcquireSRWLockExclusive(&port_names_lock);
		done = port_delete_once(wide, &unmarked);
		error = port_name_error();
		ReleaseSRWLockExclusive(&port_names_lock);
		if (done > 0)
			return 0;
		if (done < 0)
		{
			errno = EISDIR;
			return -1;
		}
		/* a second delete of a name on its way out finds nothing */
		if (error != PORT_NAME_GOING && port_try_again(error, &tries, PORT_NAME_TAKEN))
			continue;
		if (unmarked)
			SetFileAttributesW(wide, unmarked); /* not deleted: its mark back */
		return port_fails_with(error);
	}
}

/* a file that nobody else may open while it is open, made new or not, and
   that the system deletes as its one handle closes: 32 is another
   program's, and 5 one on its way out */
#define PORT_FILE_HIDDEN 0x2ul
#define PORT_FILE_GOES_WITH_HANDLE 0x04000000ul /* FILE_FLAG_DELETE_ON_CLOSE */

int port_host_folder_take(const char *folder, intptr_t *lock)
{
	static const char name[] = "/port~saves.lock";
	unsigned short wide[PORT_HOST_WIDE_SIZE];
	char path[PORT_HOST_WIDE_SIZE];
	struct port_file_data data;
	size_t length = strlen(folder);
	unsigned long error;
	void *file;
	if (length + sizeof(name) > sizeof(path))
		return -1;
	memcpy(path, folder, length);
	memcpy(path + length, name, sizeof(name));
	if (port_host_wide_name(path, wide, PORT_HOST_WIDE_SIZE) != 0)
		return -1;
	file = CreateFileW(wide, PORT_ACCESS_WRITE | PORT_ACCESS_DELETE, 0, NULL, PORT_OPEN_ALWAYS,
		PORT_FILE_HIDDEN | PORT_FILE_GOES_WITH_HANDLE, NULL);
	if (file != PORT_INVALID_HANDLE)
	{
		*lock = (intptr_t)file;
		return 1;
	}
	error = port_name_error();
	/* 5 is also a folder this program may not write to: no lock file there */
	return error == 32 || error == PORT_NAME_GOING || (error == 5 && GetFileAttributesExW(wide, 0, &data)) ? 0 : -1;
}

void port_host_folder_let_go(intptr_t lock)
{
	NtClose((void *)lock);
}

int port_host_folder_identity(const char *folder, uint64_t identity[2])
{
	/* the folder's words: the drive's number (the eighth) and the folder's
	   own on it, in two halves (the last two) */
	unsigned short wide[PORT_HOST_WIDE_SIZE];
	unsigned long words[13];
	void *file;
	int good;
	if (port_host_wide_name(folder, wide, PORT_HOST_WIDE_SIZE) != 0)
		return -1;
	file = CreateFileW(wide, PORT_ACCESS_STATUS, PORT_SHARE_ALL, NULL, PORT_OPEN_EXISTING, PORT_OPEN_FOLDER_TOO, NULL);
	if (file == PORT_INVALID_HANDLE)
		return -1;
	good = GetFileInformationByHandle(file, words) && (words[11] || words[12]);
	NtClose(file);
	if (!good)
		return -1; /* (some network drives number no folder) */
	identity[0] = words[7];
	identity[1] = (uint64_t)words[11] << 32 | words[12];
	return 0;
}

unsigned long port_host_process_id(void)
{
	return GetCurrentProcessId();
}

/* a line for the player in the program's text window, when it has one and
   the standard error does not go there already (a start file sends that to
   a log). The window takes 16-bit characters, whatever page it reads bytes
   in */
struct port_console_line
{
	void *window;
	unsigned long length;
	volatile int done; /* written; whoever comes second frees the line */
	unsigned short text[2 * PORT_HOST_WIDE_SIZE]; /* a folder's name and the words about it */
};

static void __cdecl port_console_line_write(void *data)
{
	struct port_console_line *line = (struct port_console_line *)data;
	unsigned long written;
	WriteConsoleW(line->window, line->text, line->length, &written, NULL);
	NtClose(line->window);
	if (__atomic_exchange_n(&line->done, 1, __ATOMIC_ACQ_REL))
		free(line);
}

/* The line is written by a thread of its own, and waited for half a second:
   a click in the text window begins a selection there, and Windows holds
   every write to the window until the player ends it, for ever if they do
   not know. The caller is a thread of the game's, whose files wait for it
   (drives.c) */
void port_host_console_say(const char *line)
{
	static const unsigned short name[] = {'C', 'O', 'N', 'O', 'U', 'T', '$', 0};
	void *errors = (void *)_get_osfhandle(2);
	struct port_console_line *copy;
	unsigned long mode;
	int length, waited;
	if (errors != PORT_INVALID_HANDLE && GetConsoleMode(errors, &mode))
		return;
	copy = (struct port_console_line *)calloc(1, sizeof(*copy));
	if (!copy)
		return;
	length = MultiByteToWideChar(0 /* the process's code page */, 0, line, -1, copy->text, 2 * PORT_HOST_WIDE_SIZE);
	copy->length = (unsigned long)length - 1;
	copy->window = length <= 1 ? PORT_INVALID_HANDLE :
		CreateFileW(name, PORT_ACCESS_READ | PORT_ACCESS_WRITE, PORT_SHARE_ALL, NULL, PORT_OPEN_EXISTING, 0, NULL);
	if (copy->window == PORT_INVALID_HANDLE)
	{
		free(copy);
		return;
	}
	if (_beginthread(port_console_line_write, 0, copy) == (uintptr_t)-1)
	{
		NtClose(copy->window);
		free(copy);
		return;
	}
	for (waited = 0; waited < 500 && !__atomic_load_n(&copy->done, __ATOMIC_ACQUIRE); waited++)
		SleepEx(1, 0);
	if (__atomic_exchange_n(&copy->done, 1, __ATOMIC_ACQ_REL))
		free(copy);
}

/* ---- a message window ---- */

/* the game's window has the same (port/window/window_backend.h) */
#define PORT_MESSAGE_TITLE "Halo 2 (native port)"
/* a program that ends this soon after its line shows no window */
#define PORT_MESSAGE_MOMENT 500

struct port_message
{
	volatile int done; /* closed; whoever comes second frees the text */
	int moment;
	unsigned short text[2 * PORT_HOST_WIDE_SIZE];
};

static void __cdecl port_message_show(void *data)
{
	static pthread_mutex_t one = PTHREAD_MUTEX_INITIALIZER;
	struct port_message *message = (struct port_message *)data;
	unsigned short title[sizeof(PORT_MESSAGE_TITLE)];
	int (__stdcall *show)(void *owner, const unsigned short *text, const unsigned short *title, unsigned int kind);
	void *library;
	SleepEx((unsigned long)message->moment, 0);
	pthread_mutex_lock(&one);
	/* looked up as the window's calls are (port/window/window_system.c): a
	   program with no window needs none of that library */
	library = LoadLibraryA("user32.dll");
	*(void **)&show = library ? GetProcAddress(library, "MessageBoxW") : NULL;
	MultiByteToWideChar(0, 0, PORT_MESSAGE_TITLE, -1, title, (int)sizeof(PORT_MESSAGE_TITLE));
	/* one button, the sign for a warning (0x30), and before every other
	   window (0x50000), as a full-screen game would hide it */
	if (show)
		show(NULL, message->text, title, 0x50030);
	if (library)
		FreeLibrary(library);
	pthread_mutex_unlock(&one);
	if (__atomic_exchange_n(&message->done, 1, __ATOMIC_ACQ_REL))
		free(message);
}

void port_host_message(const char *text, int seconds)
{
	struct port_message *message = (struct port_message *)calloc(1, sizeof(*message));
	struct timespec began, now;
	if (!message)
		return;
	message->moment = seconds ? 0 : PORT_MESSAGE_MOMENT;
	if (MultiByteToWideChar(0 /* the process's code page */, 0, text, -1, message->text, 2 * PORT_HOST_WIDE_SIZE) <= 1 ||
		_beginthread(port_message_show, 0, message) == (uintptr_t)-1)
	{
		free(message);
		return;
	}
	began = port_monotonic_time();
	do
	{
		if (seconds)
			SleepEx(10, 0);
		now = port_monotonic_time();
	}
	while ((now.tv_sec - began.tv_sec) * 1000LL + (now.tv_nsec - began.tv_nsec) / 1000000 < seconds * 1000LL &&
		!__atomic_load_n(&message->done, __ATOMIC_ACQUIRE));
	if (__atomic_exchange_n(&message->done, 1, __ATOMIC_ACQ_REL))
		free(message);
}

int port_host_own_log(const char *name, int *writes, int *reads)
{
	unsigned short path[PORT_HOST_WIDE_SIZE];
	unsigned long length = GetModuleFileNameW(NULL, path, PORT_HOST_WIDE_SIZE), log[13], beside[13];
	void *errors = (void *)_get_osfhandle(2), *file;
	int same;
	if (!length || length + strlen(name) >= PORT_HOST_WIDE_SIZE || errors == PORT_INVALID_HANDLE)
		return 0;
	while (length && path[length - 1] != '\\')
		length--;
	do
		path[length++] = (unsigned char)*name;
	while (*name++);
	/* a start file's own handle lets others read and no more, which is all
	   that is asked for here */
	file = CreateFileW(path, PORT_ACCESS_READ, PORT_SHARE_ALL, NULL, PORT_OPEN_EXISTING, 0, NULL);
	if (file == PORT_INVALID_HANDLE)
		return 0;
	/* one file: the disk's number and the two words of the file's */
	same = GetFileInformationByHandle(errors, log) && GetFileInformationByHandle(file, beside) && log[7] == beside[7] &&
		log[11] == beside[11] && log[12] == beside[12];
	*reads = same ? _open_osfhandle((intptr_t)file, PORT_O_BINARY) : -1;
	if (*reads < 0)
	{
		NtClose(file);
		return 0;
	}
	/* never closed: the handle is the standard error's */
	*writes = _open_osfhandle((intptr_t)errors, PORT_O_BINARY);
	if (*writes < 0)
		_close(*reads);
	return *writes >= 0;
}

int port_host_unlink(const char *path)
{
	unsigned short wide[PORT_HOST_WIDE_SIZE];
	return port_host_wide_name(path, wide, PORT_HOST_WIDE_SIZE) != 0 ? -1 : port_delete(wide);
}

int port_host_mkdir(const char *path)
{
	unsigned short wide[PORT_HOST_WIDE_SIZE];
	int tries = 0;
	if (port_host_wide_name(path, wide, PORT_HOST_WIDE_SIZE) != 0)
		return -1;
	while (!CreateDirectoryW(wide, NULL))
	{
		unsigned long error = port_name_error();
		/* a name still on its way out is taken (EEXIST): a caller that can
		   use another one goes on to it (a new save's folder) */
		if (!port_try_again(error, &tries, PORT_NAME_MADE))
			return port_fails_with(error == PORT_NAME_GOING ? 183 : error);
	}
	return 0;
}

int port_host_rmdir(const char *path)
{
	unsigned short wide[PORT_HOST_WIDE_SIZE];
	int tries = 0;
	if (port_host_wide_name(path, wide, PORT_HOST_WIDE_SIZE) != 0)
		return -1;
	while (!RemoveDirectoryW(wide))
	{
		unsigned long error = port_name_error();
		if (error == PORT_NAME_GOING || !port_try_again(error, &tries, PORT_NAME_TAKEN))
			return port_fails_with(error);
	}
	return 0;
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
		written = (int)write(handle, data, size);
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
		got = (int)read(handle, data, size);
		e = errno;
		_lseeki64(handle, position, SEEK_SET);
		errno = e;
	}
	pthread_mutex_unlock(&port_offset_calls);
	return got;
}

/* 1970-01-01 in the system's file times: units of 100 ns since 1601 */
#define PORT_UNIX_EPOCH_UNITS 116444736000000000LL

/* Before 1970 the seconds are negative and the nanoseconds still
   count up from zero. */
static void port_time_from_units(struct timespec *time, uint64_t units)
{
	time->tv_sec = (int64_t)(units / 10000000u) - PORT_UNIX_EPOCH_UNITS / 10000000;
	time->tv_nsec = (long)(units % 10000000u) * 100;
}

/* a status from the C library's, with the last write time from the system
   itself (units; 0: not known, and the C library's whole seconds stand).
   The C library rounds the time down to a second; the game compares file
   times exactly (its font table's with the one in its preferences), and the
   Linux build gives them in units of 100 ns too, so one file has one time
   to the game whichever build looks at it. */
static void port_status_from(struct stat *status, const struct port_stat64 *host, uint64_t units)
{
	status->st_mode = host->st_mode;
	status->st_size = host->st_size;
	status->st_mtim.tv_sec = host->st_mtime;
	status->st_mtim.tv_nsec = 0;
	if (units)
		port_time_from_units(&status->st_mtim, units);
}

/* the status of the file a link names: the link's own entry says nothing
   of it, so the file is opened, for its status alone (a folder too), and
   asked. 0 when that fails, the last error set */
static int port_link_status(const unsigned short *wide, struct port_file_data *data)
{
	/* the file's words: its attributes, three times, the drive's number,
	   the size's two halves (high, low), and three more */
	unsigned long words[13];
	void *file = CreateFileW(wide, PORT_ACCESS_STATUS, PORT_SHARE_ALL, NULL, PORT_OPEN_EXISTING, PORT_OPEN_FOLDER_TOO,
		NULL);
	int good;
	if (file == PORT_INVALID_HANDLE)
		return 0;
	good = GetFileInformationByHandle(file, words);
	NtClose(file);
	if (!good)
		return 0;
	data->attributes = words[0];
	data->write[0] = words[5];
	data->write[1] = words[6];
	data->size_high = words[8];
	data->size_low = words[9];
	return 1;
}

/* a name's status, asked of the file itself (above, "Status"), or of the
   link's own entry. A separator at a folder's end is taken off first: the
   system refuses one after a file's name, which Linux's stat does as well */
static int port_name_status(const char *path, struct stat *status, int of_the_link)
{
	char trimmed[1024];
	unsigned short wide[PORT_HOST_WIDE_SIZE];
	size_t length = strlen(path);
	struct port_file_data data;
	unsigned long error = 0;
	if (length >= sizeof(trimmed))
	{
		errno = ENAMETOOLONG;
		return -1;
	}
	memcpy(trimmed, path, length + 1);
	while (length > 1 && (trimmed[length - 1] == '/' || trimmed[length - 1] == '\\') &&
		!(length == 3 && trimmed[1] == ':'))
		trimmed[--length] = 0;
	if (port_host_wide_name(trimmed, wide, PORT_HOST_WIDE_SIZE) != 0)
		return -1;
	AcquireSRWLockShared(&port_names_lock);
	if (!GetFileAttributesExW(wide, 0 /* the standard block */, &data) ||
		((data.attributes & PORT_FILE_IS_LINK) && !of_the_link && !port_link_status(wide, &data)))
		error = port_name_error();
	ReleaseSRWLockShared(&port_names_lock);
	if (error)
		return port_fails_with(error);
	status->st_mode = (data.attributes & PORT_FILE_IS_FOLDER) ? S_IFDIR | 0777 :
		S_IFREG | ((data.attributes & PORT_FILE_READ_ONLY) ? 0444 : 0666);
	status->st_size = (data.attributes & PORT_FILE_IS_FOLDER) ? 0 :
		(int64_t)(((uint64_t)data.size_high << 32) | data.size_low);
	if (of_the_link && (data.attributes & PORT_FILE_IS_LINK))
		status->st_mode = S_IFLNK | 0777;
	port_time_from_units(&status->st_mtim, ((uint64_t)data.write[1] << 32) | data.write[0]);
	return 0;
}

int port_host_stat(const char *path, struct stat *status)
{
	return port_name_status(path, status, 0);
}

/* what tells a link to a folder from the folder: a tree is removed without
   what its links lead to (save_folders.c) */
int port_host_lstat(const char *path, struct stat *status)
{
	return port_name_status(path, status, 1);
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

/* a rename by the system's words (FILE_RENAME_INFO): how, a folder's
   handle (none: the name is whole), the new name's length in bytes and the
   name. Its three flags: a file there is replaced, by POSIX's rule (open or
   not; who has it open keeps it), a read-only one too */
struct port_new_name
{
	unsigned long flags;
	void *root;
	unsigned long bytes;
	unsigned short name[PORT_HOST_WIDE_SIZE];
};
#define PORT_RENAME_FLAGS 0x43ul
#define PORT_MOVEFILE_REPLACE_EXISTING 0x1

/* a rename over an open file where the system has no POSIX rename (an
   older Windows, a memory stick's file system, Wine): the file there is
   moved aside in its own folder, which an open file allows, the new one
   takes its place, and the old one is deleted. When the second step fails
   the old file is put back. The names' lock is held alone meanwhile, so no
   thread of the program sees the name with no file; another program may,
   and a program that is stopped between the two steps leaves the old file
   under its other name ("port~", 8 hex digits, ".old"). The digits are the
   thread's id and a count, so each rename has a name of its own: the last
   one's old file keeps its name for as long as someone has it open. The
   count comes round after 256 renames, so a name whose file is still open
   by then is passed over for the next. 0, or the system's error */
static __attribute__((noinline)) unsigned long port_rename_aside(const unsigned short *from, const unsigned short *to)
{
	static const char digits[] = "0123456789abcdef", before[] = "port~", after[] = ".old";
	static unsigned long count;
	unsigned short aside[PORT_HOST_WIDE_SIZE + 24];
	struct port_file_data data;
	unsigned long number, error = 0;
	int i, folder = 0, length, place, tries = 0, passed = 0;
	for (i = 0; to[i]; i++)
	{
		aside[i] = to[i];
		if (port_separator(to[i]) || (i == 1 && to[i] == ':'))
			folder = i + 1;
	}
	length = folder;
	for (i = 0; before[i]; i++)
		aside[length++] = (unsigned char)before[i];
	place = length;
	length += 8;
	for (i = 0; after[i]; i++)
		aside[length++] = (unsigned char)after[i];
	aside[length] = 0;
	for (;;)
	{
		number = port_host_thread_id() << 8 | (__atomic_add_fetch(&count, 1, __ATOMIC_RELAXED) & 0xff);
		for (i = 0; i < 8; i++)
			aside[place + i] = (unsigned char)digits[(number >> (28 - 4 * i)) & 15];
		AcquireSRWLockExclusive(&port_names_lock);
		if (MoveFileExW(to, aside, PORT_MOVEFILE_REPLACE_EXISTING))
			break;
		error = RtlGetLastWin32Error();
		ReleaseSRWLockExclusive(&port_names_lock);
		/* the name is taken, or (2, no file there) it is the move itself
		   that fails */
		if (++passed == 256 || (!GetFileAttributesExW(aside, 0, &data) && RtlGetLastWin32Error() == 2))
			return error;
	}
	error = 0;
	if (!MoveFileExW(from, to, 0))
	{
		error = RtlGetLastWin32Error();
		/* tried again while another program holds it: without this the
		   file would be lost from its name */
		while (!MoveFileExW(aside, to, 0) && port_try_again(RtlGetLastWin32Error(), &tries, PORT_NAME_TAKEN))
			;
	}
	ReleaseSRWLockExclusive(&port_names_lock);
	if (!error)
		port_delete(aside);
	return error;
}

/* one try at a rename: by POSIX's rule through the file's own handle; else
   by the system's plain call, which every file system has; else, when a
   file at the new name is open, by way of a name aside. To another drive
   it fails, as on Linux (EXDEV). 0, or the system's error */
static unsigned long port_rename_once(const unsigned short *from, const struct port_new_name *to)
{
	struct port_file_data data, source;
	unsigned long error;
	int done, there;
	void *file = CreateFileW(from, PORT_ACCESS_DELETE, PORT_SHARE_ALL, NULL, PORT_OPEN_EXISTING,
		PORT_OPEN_LINK_ITSELF | PORT_OPEN_FOLDER_TOO, NULL);
	if (file == PORT_INVALID_HANDLE)
	{
		error = port_name_error();
		return error == PORT_NAME_GOING ? 2 : error; /* no file to rename */
	}
	done = SetFileInformationByHandle(file, PORT_CHANGE_NAME_EX, to,
		(unsigned long)offsetof(struct port_new_name, name) + to->bytes + sizeof(to->name[0]));
	NtClose(file);
	if (done)
		return 0;
	/* a folder does not take a file's name (ENOTDIR): it would go in by the
	   way aside, and the file be deleted */
	there = GetFileAttributesExW(to->name, 0, &data);
	if (there && !(data.attributes & PORT_FILE_IS_FOLDER) && GetFileAttributesExW(from, 0, &source) &&
		(source.attributes & PORT_FILE_IS_FOLDER))
		return 267;
	if (MoveFileExW(from, to->name, PORT_MOVEFILE_REPLACE_EXISTING))
		return 0;
	error = port_name_error();
	if (error != 5 || !there)
		return error;
	return (data.attributes & PORT_FILE_IS_FOLDER) ? PORT_NAME_IS_FOLDER : PORT_NAME_ASIDE;
}

/* the second name in a function of its own: a frame with both would pass
   4 KB */
static __attribute__((noinline)) int port_rename_from(const unsigned short *from, const char *to)
{
	struct port_new_name name;
	unsigned long error;
	int tries = 0;
	if (port_host_wide_name(to, name.name, PORT_HOST_WIDE_SIZE) != 0)
		return -1;
	name.flags = PORT_RENAME_FLAGS;
	name.root = NULL;
	for (name.bytes = 0; name.name[name.bytes / 2]; name.bytes += 2)
		;
	for (;;)
	{
		AcquireSRWLockShared(&port_names_lock);
		error = port_rename_once(from, &name);
		ReleaseSRWLockShared(&port_names_lock);
		if (error == PORT_NAME_ASIDE)
			error = port_rename_aside(from, name.name);
		if (!error)
			return 0;
		if (!port_try_again(error, &tries, PORT_NAME_TAKEN))
			return port_fails_with(error == PORT_NAME_GOING ? 5 : error);
	}
}

int port_host_rename(const char *from, const char *to)
{
	unsigned short wide[PORT_HOST_WIDE_SIZE];
	struct stat status;
	if (strcmp(from, to) == 0)
		return port_host_stat(from, &status); /* to its own name: nothing to do */
	if (port_host_wide_name(from, wide, PORT_HOST_WIDE_SIZE) != 0)
		return -1;
	return port_rename_from(wide, to);
}

int port_host_statvfs(const char *path, struct statvfs *status)
{
	unsigned short wide[PORT_HOST_WIDE_SIZE + 1];
	uint64_t available, total, free_bytes;
	if (port_host_wide_name(path, wide, PORT_HOST_WIDE_SIZE) != 0)
		return -1;
	/* Windows asks for the last backslash on a network share. */
	if (wide[0] == '\\' && wide[1] == '\\')
	{
		int length = 2;
		while (wide[length])
			length++;
		if (wide[length - 1] != '\\')
		{
			wide[length] = '\\';
			wide[length + 1] = 0;
		}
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
	intptr_t search; /* -1: an empty drive, which has only the two names every folder has */
	int first; /* the first name is in data still; for an empty drive, the names left */
	struct port_finddata64 data;
	struct dirent entry;
};

/* the first name of a search, by the folder's pattern */
static __attribute__((noinline)) intptr_t port_search_first(const char *pattern, struct port_finddata64 *data)
{
	unsigned short wide[PORT_HOST_WIDE_SIZE];
	return port_host_wide_name(pattern, wide, PORT_HOST_WIDE_SIZE) != 0 ? -1 : _wfindfirst64(wide, data);
}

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
	directory->search = port_search_first(pattern, &directory->data);
	directory->first = 1;
	if (directory->search == -1)
	{
		/* a drive's own folder has no "." and "..", so an empty one (a new
		   memory stick) has nothing to find, and looks like a folder that is
		   not there */
		int e = errno;
		struct stat status;
		if (e != ENOENT || port_host_stat(path, &status) != 0 || !S_ISDIR(status.st_mode))
		{
			free(directory);
			errno = e;
			return NULL;
		}
		directory->first = 2;
	}
	return directory;
}

/* a name with a letter the code page lacks (only without the UTF-8 page)
   comes back with "?" for it, which no file has: such a file is listed and
   cannot be opened */
struct dirent *port_host_readdir(DIR *directory)
{
	if (directory->search == -1)
	{
		if (!directory->first)
			return NULL;
		strcpy(directory->entry.d_name, directory->first-- == 2 ? "." : "..");
		return &directory->entry;
	}
	if (!directory->first)
	{
		int e = errno;
		if (_wfindnext64(directory->search, &directory->data) != 0)
		{
			if (errno == ENOENT)
				errno = e; /* the list's end is no failure: POSIX leaves errno alone there */
			return NULL;
		}
	}
	directory->first = 0;
	if (!WideCharToMultiByte(0 /* the process's code page */, 0, directory->data.name, -1, directory->entry.d_name,
		sizeof(directory->entry.d_name), NULL, NULL))
		directory->entry.d_name[0] = 0;
	return &directory->entry;
}

int port_host_closedir(DIR *directory)
{
	if (directory->search != -1)
		_findclose(directory->search);
	free(directory);
	return 0;
}

/* ---- time ---- */

static int port_thread_clock_time(void *thread, struct timespec *now);
static int port_thread_clock_of(clockid_t clock, struct timespec *now);

/* the wall clock's call, looked up by name once: the exact one, or on a
   Windows before 8, which has none, the usual one (its name is one the
   game uses, so it is looked up too). A program that imports a call the
   system lacks is refused before its first line */
typedef void (__stdcall *port_wall_clock_call)(uint64_t *time);

static port_wall_clock_call port_wall_clock(void)
{
	static port_wall_clock_call found;
	port_wall_clock_call call = __atomic_load_n(&found, __ATOMIC_ACQUIRE);
	if (!call)
	{
		void *library = LoadLibraryA("kernel32.dll");
		if (library)
		{
			call = (port_wall_clock_call)GetProcAddress(library, "GetSystemTimePreciseAsFileTime");
			if (!call)
				call = (port_wall_clock_call)GetProcAddress(library, "GetSystemTimeAsFileTime");
		}
		__atomic_store_n(&found, call, __ATOMIC_RELEASE);
	}
	return call;
}

int port_host_clock_gettime(clockid_t clock, struct timespec *now)
{
	if (clock == CLOCK_THREAD_CPUTIME_ID)
		return port_thread_clock_time(GetCurrentThread(), now);
	if ((clock & 3) == 2)
		return port_thread_clock_of(clock, now);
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
		port_wall_clock()(&units);
		port_time_from_units(now, units);
	}
	return 0;
}

int port_host_nanosleep(const struct timespec *wait, struct timespec *left)
{
	/* to its end on the steady clock: Windows counts a sleep in its timer's
	   ticks too, and may end it up to one early (port_condition_wait) */
	struct timespec until;
	port_host_clock_gettime(CLOCK_MONOTONIC, &until);
	until.tv_sec += wait->tv_sec;
	until.tv_nsec += wait->tv_nsec;
	if (until.tv_nsec >= 1000000000L)
	{
		until.tv_sec++;
		until.tv_nsec -= 1000000000L;
	}
	port_host_clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &until, NULL);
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

/* Round the remaining fraction up. Division already rounds a negative
   fraction toward zero when the deadline crosses a second. */
static int64_t port_time_left_ms(const struct timespec *until, const struct timespec *now)
{
	long part = until->tv_nsec - now->tv_nsec;
	return (until->tv_sec - now->tv_sec) * 1000 + (part > 0 ? part + 999999 : part) / 1000000;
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
		milliseconds = port_time_left_ms(until, &now);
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

/* milliseconds to a deadline on a clock (0 when it passed); PORT_INFINITE
   without one */
static unsigned long port_wait_milliseconds(int clock, const struct timespec *deadline)
{
	struct timespec now;
	int64_t left;
	if (!deadline)
		return PORT_INFINITE;
	port_host_clock_gettime(clock, &now);
	left = port_time_left_ms(deadline, &now);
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

static int port_mutex_take(pthread_mutex_t *mutex, int clock, const struct timespec *deadline)
{
	unsigned long self = port_host_thread_id();
	int result = 0;
	AcquireSRWLockExclusive(&mutex->lock);
	while (mutex->owner && mutex->owner != self)
	{
		unsigned long wait = port_wait_milliseconds(clock, deadline);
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
	return port_mutex_take(mutex, CLOCK_REALTIME, NULL);
}

int pthread_mutex_timedlock(pthread_mutex_t *mutex, const struct timespec *deadline)
{
	return port_mutex_take(mutex, CLOCK_REALTIME, deadline);
}

int pthread_mutex_clocklock(pthread_mutex_t *mutex, int clock, const struct timespec *deadline)
{
	return port_mutex_take(mutex, clock, deadline);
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
static int port_condition_wait(pthread_cond_t *condition, pthread_mutex_t *mutex, int clock,
	const struct timespec *deadline)
{
	unsigned long self = port_host_thread_id();
	int count, result = 0;
	AcquireSRWLockExclusive(&mutex->lock);
	count = mutex->count;
	mutex->owner = 0;
	mutex->count = 0;
	WakeConditionVariable(&mutex->released);
	/* Windows counts a wait in its timer's ticks and may end it up to one
	   early. The deadline has then not come, and the wait is told to its
	   caller as a wake without a signal, which every caller must allow for
	   (POSIX's rule), not as the time being up */
	if (!SleepConditionVariableSRW(&condition->variable, &mutex->lock, port_wait_milliseconds(clock, deadline), 0) &&
		deadline && port_wait_milliseconds(clock, deadline) == 0)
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
	return port_condition_wait(condition, mutex, CLOCK_REALTIME, NULL);
}

int pthread_cond_timedwait(pthread_cond_t *condition, pthread_mutex_t *mutex, const struct timespec *deadline)
{
	return port_condition_wait(condition, mutex, CLOCK_REALTIME, deadline);
}

int pthread_cond_clockwait(pthread_cond_t *condition, pthread_mutex_t *mutex, int clock, const struct timespec *deadline)
{
	return port_condition_wait(condition, mutex, clock, deadline);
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
   the caller; a thread made detached has its closed at once), and
   pthread_join waits on it after the routine's result is in:
   the thread has then left this file's code and the C library's, as
   glibc's join waits for the thread's end. Without that wait, a library
   (a DLL) built with the host layer could not be unloaded safely after
   joining its threads: a thread joined a moment before could still be in
   port_thread_entry_joinable, which lives in the library. A thread detached while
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
	struct port_thread_record *next; /* in the list of the records there are */
};

static void *port_threads_lock;    /* SRWLOCK */
static void *port_threads_changed; /* CONDITION_VARIABLE */
/* every record that is not freed, so that a clock made from a thread that
   has ended is known for what it is (port_host_clock_gettime) */
static struct port_thread_record *port_threads_first;

/* takes a record out of the list and frees it, under the lock */
static void port_thread_forget(struct port_thread_record *record)
{
	struct port_thread_record **at = &port_threads_first;
	while (*at && *at != record)
		at = &(*at)->next;
	if (*at)
		*at = record->next;
	free(record);
}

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
		port_thread_forget(record);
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

#define PORT_THREAD_STACK_KEPT 0x10000 /* STACK_SIZE_PARAM_IS_A_RESERVATION */

/* a thread: _beginthreadex's routine */
static unsigned int __stdcall port_thread_entry_joinable(void *start)
{
	port_thread_run((struct port_thread_record *)start);
	return 0;
}

/* _beginthreadex for both: a detached thread's handle is closed here (the
   thread runs on without it; CloseHandle is one of the runtime's own
   names, so NtClose), that of one that may be joined is the record's until
   pthread_join or pthread_detach closes it */
int pthread_create(pthread_t *thread, const pthread_attr_t *attributes, void *(*routine)(void *), void *argument)
{
	struct port_thread_record *record = (struct port_thread_record *)calloc(1, sizeof(*record));
	int detached = attributes && attributes->detached;
	/* 1 MB for a thread that names no size: 0 would be the program's own
	   main stack's (the link's /STACK, 8 MB), of the 4 GB of addresses a
	   thread. The flag below makes the size the room kept; without it the
	   size is what is committed at once, in a room of 8 MB still */
	unsigned int stack_size = attributes && attributes->stack_size ? (unsigned int)attributes->stack_size : 1u << 20;
	uintptr_t handle;
	if (!record)
		return ENOMEM;
	record->routine = routine;
	record->argument = argument;
	record->detached = detached;
	AcquireSRWLockExclusive(&port_threads_lock);
	record->next = port_threads_first;
	port_threads_first = record;
	ReleaseSRWLockExclusive(&port_threads_lock);
	/* set before the thread can end: a detached thread frees its record */
	*thread = detached ? 0 : (pthread_t)(uintptr_t)record;
	if (detached)
	{
		/* (_beginthread, which closes it itself, takes no flag) */
		handle = _beginthreadex(NULL, stack_size, port_thread_entry_joinable, record, PORT_THREAD_STACK_KEPT, NULL);
		if (handle)
			NtClose((void *)handle);
	}
	else
	{
		/* the record holds the handle before anyone may join (the caller
		   has not had the thread's name yet) */
		handle = _beginthreadex(NULL, stack_size, port_thread_entry_joinable, record, PORT_THREAD_STACK_KEPT, NULL);
		record->handle = (void *)handle;
	}
	if (!handle)
	{
		AcquireSRWLockExclusive(&port_threads_lock);
		port_thread_forget(record);
		ReleaseSRWLockExclusive(&port_threads_lock);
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
	port_thread_forget(record);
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
		port_thread_forget(record);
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
   record's handle is read when the clock is, until the record is freed.
   A clock kept past that fails (EINVAL), as Linux's does for a thread that
   is gone */
int pthread_getcpuclockid(pthread_t thread, clockid_t *clock)
{
	uintptr_t record = (uintptr_t)thread;
	if (!record || (record & 3))
		return ESRCH;
	*clock = (clockid_t)(record | 2);
	return 0;
}

static int port_thread_clock_of(clockid_t clock, struct timespec *now)
{
	const struct port_thread_record *wanted =
		(const struct port_thread_record *)((uintptr_t)(unsigned int)clock & ~(uintptr_t)3);
	const struct port_thread_record *record;
	int result;
	/* the lock is held for the question too: a record's thread closes its
	   handle only once it has the lock */
	AcquireSRWLockExclusive(&port_threads_lock);
	for (record = port_threads_first; record && record != wanted; record = record->next)
		;
	result = port_thread_clock_time(record ? record->handle : NULL, now);
	ReleaseSRWLockExclusive(&port_threads_lock);
	return result;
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

/* the low ten bits of a language's number are the language, the rest its
   country */
PORT_IMPORT unsigned short __stdcall GetUserDefaultUILanguage(void);

const char *port_host_language(void)
{
	static const struct { unsigned short number; char letters[3]; } languages[] = {
		{0x09, "en"}, {0x11, "ja"}, {0x07, "de"}, {0x0c, "fr"}, {0x0a, "es"}, {0x10, "it"}, {0x12, "ko"},
		{0x04, "zh"}, {0x16, "pt"},
	};
	unsigned short number = GetUserDefaultUILanguage() & 0x3ff;
	size_t i;
	for (i = 0; i < sizeof(languages) / sizeof(languages[0]); i++)
		if (languages[i].number == number)
			return languages[i].letters;
	return NULL;
}

char *port_host_from_utf8(const char *text)
{
	const int count = MultiByteToWideChar(65001 /* UTF-8 */, 8 /* what is none fails */, text, -1, NULL, 0);
	unsigned short *wide = count > 0 ? (unsigned short *)malloc((size_t)count * 2) : NULL;
	/* the way back shows a letter the code page has only something like */
	unsigned short *back = count > 0 ? (unsigned short *)malloc((size_t)count * 2) : NULL;
	char *letters = NULL;
	int size;
	if (wide && back && MultiByteToWideChar(65001, 8, text, -1, wide, count) == count &&
		(size = WideCharToMultiByte(0 /* the process's code page */, 0, wide, -1, NULL, 0, NULL, NULL)) > 0 &&
		(letters = (char *)malloc((size_t)size)) != NULL &&
		(WideCharToMultiByte(0, 0, wide, -1, letters, size, NULL, NULL) != size ||
			MultiByteToWideChar(0, 0, letters, -1, back, count) != count || memcmp(wide, back, (size_t)count * 2) != 0))
	{
		free(letters);
		letters = NULL;
	}
	free(wide);
	free(back);
	return letters;
}

/* a folder's name from the system in the program's own letters */
static int port_host_folder_given(const unsigned short *name, char *folder, size_t size)
{
	int length = WideCharToMultiByte(0 /* the process's code page */, 0, name, -1, folder, (int)size, NULL, NULL) - 1;
	while (length > 0 && (folder[length - 1] == '\\' || folder[length - 1] == '/'))
		folder[--length] = 0;
	return length > 0 ? 0 : -1;
}

/* asked for by name, in a library only this needs */
int port_host_user_folder(char *folder, size_t size)
{
	unsigned short name[PORT_HOST_WIDE_SIZE];
	long (__stdcall *ask)(void *owner, int which, void *user, unsigned long flags, unsigned short *name);
	int result;
	void *library = LoadLibraryA("shell32.dll");
	*(void **)&ask = library ? GetProcAddress(library, "SHGetFolderPathW") : NULL;
	name[0] = 0;
	/* 0x1c: the user's application data that stays on this PC */
	result = ask && ask(NULL, 0x1c, NULL, 0, name) == 0 ? port_host_folder_given(name, folder, size) : -1;
	if (library)
		FreeLibrary(library);
	return result;
}

int port_host_program_folder(char *folder, size_t size)
{
	unsigned short name[PORT_HOST_WIDE_SIZE];
	unsigned long length = GetModuleFileNameW(NULL, name, PORT_HOST_WIDE_SIZE);
	if (length >= PORT_HOST_WIDE_SIZE)
		return -1; /* cut off */
	while (length > 0 && name[length - 1] != '\\')
		length--;
	name[length] = 0;
	return port_host_folder_given(name, folder, size);
}

static unsigned short port_small_letter(unsigned short letter)
{
	return letter == '/' ? '\\' : letter >= 'A' && letter <= 'Z' ? (unsigned short)(letter + 32) : letter;
}

int port_host_program_inside(const unsigned short *variable)
{
	unsigned short given[PORT_HOST_WIDE_SIZE], outer[PORT_HOST_WIDE_SIZE], program[PORT_HOST_WIDE_SIZE];
	unsigned long length = GetEnvironmentVariableW(variable, given, PORT_HOST_WIDE_SIZE), i;
	if (!length || length >= PORT_HOST_WIDE_SIZE)
		return 0;
	/* both names whole: the system may give either with a short form of a
	   long folder's name in it */
	length = GetLongPathNameW(given, outer, PORT_HOST_WIDE_SIZE);
	if (!length || length >= PORT_HOST_WIDE_SIZE)
		return 0;
	i = GetModuleFileNameW(NULL, given, PORT_HOST_WIDE_SIZE);
	if (!i || i >= PORT_HOST_WIDE_SIZE)
		return 0;
	i = GetLongPathNameW(given, program, PORT_HOST_WIDE_SIZE);
	if (!i || i >= PORT_HOST_WIDE_SIZE)
		return 0;
	while (length && port_small_letter(outer[length - 1]) == '\\')
		length--;
	for (i = 0; i < length; i++)
		if (port_small_letter(outer[i]) != port_small_letter(program[i]))
			return 0;
	return length && port_small_letter(program[length]) == '\\';
}

/* SYSTEM_INFO's word at 12: the highest address a program may use */
uintptr_t port_host_highest_address(void)
{
	unsigned long information[9] = {0};
	GetSystemInfo(information);
	return information[3];
}

/* ---- memory seen at more than one address ---- */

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

unsigned long port_host_last_error(void)
{
	return RtlGetLastWin32Error();
}

/* ---- gamepads that Windows has and its gamepad library does not ---- */

/* The system's list of input devices, as its documentation has it: the
   list's entries, what one entry is (a device of the general kind, with its
   maker, its model and its use) and its name. The name of a device that
   the gamepad library presents has "IG_" in it; that is the documented way
   to tell the two apart. */
struct port_input_device
{
	void *device;
	unsigned long kind; /* 2: neither a mouse nor a keyboard */
};

struct port_input_device_told
{
	unsigned long size, kind;
	unsigned long maker, model, version;
	unsigned short page, use; /* page 1: use 4 a joystick, use 5 a gamepad */
	unsigned long rest[2];
};

#define PORT_INPUT_DEVICES 64
#define PORT_INPUT_NAME 0x20000007u
#define PORT_INPUT_TOLD 0x2000000bu

static int port_input_known_to_library(const char *name)
{
	for (; *name; name++)
		if ((name[0] | 0x20) == 'i' && (name[1] | 0x20) == 'g' && name[2] == '_')
			return 1;
	return 0;
}

int port_host_other_gamepads(void *library, struct port_host_pad *pads, int most)
{
	unsigned int (__stdcall *list)(struct port_input_device *, unsigned int *, unsigned int) = NULL;
	unsigned int (__stdcall *tell)(void *, unsigned int, void *, unsigned int *) = NULL;
	struct port_input_device devices[PORT_INPUT_DEVICES];
	unsigned int count = PORT_INPUT_DEVICES, i;
	int found = 0;
	if (library)
	{
		*(void **)&list = port_host_dlsym(library, "GetRawInputDeviceList");
		*(void **)&tell = port_host_dlsym(library, "GetRawInputDeviceInfoA");
	}
	if (!list || !tell)
	{
		/* (loaded once: the search asks every second) */
		static void *system;
		if (!system)
			system = port_host_dlopen("user32.dll", RTLD_NOW);
		if (!system)
			return 0;
		*(void **)&list = port_host_dlsym(system, "GetRawInputDeviceList");
		*(void **)&tell = port_host_dlsym(system, "GetRawInputDeviceInfoA");
		if (!list || !tell)
			return 0;
	}
	/* (more devices than the room: it says so and gives none) */
	count = list(devices, &count, sizeof(devices[0]));
	if (count == (unsigned int)-1)
		return 0;
	for (i = 0; i < count && i < PORT_INPUT_DEVICES; i++)
	{
		struct port_input_device_told told;
		char name[PORT_HOST_PAD_NAME];
		unsigned int size = sizeof(told);
		if (devices[i].kind != 2)
			continue;
		memset(&told, 0, sizeof(told));
		told.size = sizeof(told);
		if ((int)tell(devices[i].device, PORT_INPUT_TOLD, &told, &size) <= 0 || told.page != 1 || (told.use != 4 && told.use != 5))
			continue;
		memset(name, 0, sizeof(name));
		size = sizeof(name) - 1;
		if ((int)tell(devices[i].device, PORT_INPUT_NAME, name, &size) > 0 && port_input_known_to_library(name))
			continue;
		if (found < most)
		{
			pads[found].model = (told.maker & 0xffff) << 16 | (told.model & 0xffff);
			memcpy(pads[found].name, name, sizeof(name));
		}
		found++;
	}
	return found;
}

int port_host_report_pad(unsigned long model)
{
	switch (model)
	{
	case 0x054c05c4ul: /* PlayStation 4, first and second make */
	case 0x054c09ccul:
	case 0x054c0ba0ul: /* the wireless adapter for these */
	case 0x054c0ce6ul: /* PlayStation 5, the plain one and the Edge */
	case 0x054c0df2ul:
		return PORT_HOST_PAD_PLAYSTATION;
	case 0x057e2009ul:
		return PORT_HOST_PAD_SWITCH;
	case PORT_HOST_JOY_CON_LEFT:
	case PORT_HOST_JOY_CON_RIGHT:
	case PORT_HOST_JOY_CON_GRIP:
		return PORT_HOST_PAD_JOY_CON;
	default:
		return 0;
	}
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
	{"waveOutGetPosition", offsetof(struct port_wave_calls, out_position)},
};
#define PORT_WAVE_INPUT_CALLS 7  /* the first seven are the input's set */
#define PORT_WAVE_OUTPUT_CALLS 6 /* the next six the output's; the rest are optional */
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

/* here, where the compiler cannot see a 2 for x (host_windows.h) */
float port_host_powf(float x, float y)
{
	return (float)pow(x, y);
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
