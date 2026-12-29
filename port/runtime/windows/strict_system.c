/* port/runtime/windows/strict_system.c simulates Windows behavior that
   Wine does not reproduce in the runtime tests. strict_system.h redirects
   selected system calls here. Start with the test settings and counters
   below the imported calls. For each redirected call, look for its name
   with the port_strict_ prefix. port_strict_GetProcAddress substitutes
   the message window and clock calls and CloseHandle.
   The tests control the following cases.

   - Reject plain paths of 260 characters or more (error 3), or 248 when
     creating a folder (error 206). Both counts exclude the final zero.
     The disk space query skips the length check for plain network share paths.
   - Reject extended paths ("\\?\" prefix) containing a forward slash or
     a "." or ".." component (error 123).
   - port_strict_hold is how many more calls fail because another program
     holds a file. Each failure takes one off.
     Opening, deleting or moving a file gives error 32. Removing
     a folder gives error 145. Skip the first port_strict_let attempts
     so the test can reach a later step.
   - port_strict_full is how many more moves fail with a full disk (error 112).
     Only moves without the replace-existing flag count.
   - A nonnegative port_strict_room limits writes except to standard error.
     A partial write uses the remaining bytes and reports failure with
     the previous system error, as Wine's C library does. A write that
     finds no room reports error 112.
   - port_strict_disk set: that is the name of every disk's file system.
   - port_strict_old set: the file system has no delete and no rename by
     POSIX's rule (error 87), as an older Windows or a memory stick has none.
   - Otherwise, simulate a POSIX rename with Wine's ordinary file calls.
     Reject invalid flags, a root handle or inconsistent sizes (error 87).
     A folder cannot replace a file or be replaced (error 5). Hold the
     names lock so opens and attribute queries see the rename as one step,
     even when the destination file is open. port_strict_renames counts
     successful renames.
   - port_strict_pending simulates a deleted file that is still open.
     Each call that checks for this condition decrements a positive count
     and fails with error 5 and status 0xc0000056.
   - port_strict_mapped is how many more requests to set a file's length
     fail because another program has the file mapped (error 1224).
   - port_strict_empty set: a search finds nothing at all, as at the top of
     an empty drive, where there is no "." either.
   - port_strict_unlisted, where it is not 0, is the system's error for every
     search. The C library calls it EINVAL, as Windows's own does.
   - port_strict_link set: every name is a link's, whose own entry has
     another time and no size, as Windows gives it. Under Wine a link of the
     Linux host looks like the file it names.
   - port_strict_synced set: every name has the mark of a link too, and the
     tag of a file that a service keeps the same on several PCs.
   - port_strict_two_bytes set: the program's code page writes the letter
     U+80FD with the two bytes 94 5C, as Japanese Shift JIS does,
     and all else as UTF-8. 5C is the backslash's
     number. The program lies in a folder with that letter's name.
   - Memory asked for at an address past the highest one the system says it
     gives the program (GetSystemInfo) is refused (error 487), as a 32-bit
     Windows refuses everything from 0x80000000 up. Wine maps it.
   - port_strict_stopped is how many more allocation requests in another
     process fail with error 487. This simulates an address already occupied
     when the new process is created.
   - ResumeThread checks that the child thread has a suspend count of one.
     Otherwise the parent exits with status 90. It exits with status 91
     if its shutdown level is outside 0x100 through 0x27f. The parent
     must stay alive until the child exits.
   - port_strict_early halves timeouts greater than one millisecond to
     simulate a Windows wait or sleep ending up to one timer tick early.
     An infinite condition variable wait stays infinite. SleepEx also
     halves the value that requests an infinite sleep.

   - port_strict_window lets the test open a console handle.
     A console write waits up to a minute for port_strict_selecting
     to clear, as if the player has selected text in the window.
     port_strict_lines counts completed writes.
     port_strict_closed counts calls to CloseHandle with the last console
     handle opened, even if the close fails.
     NtClose does not know a console handle of a Windows before 8.
   - A nonzero port_strict_language overrides the user's UI language.
   - Hide GetSystemTimePreciseAsFileTime to simulate Windows before 8.
     port_strict_lacked counts lookups of that call. A nonzero
     port_strict_time supplies the time returned by the fallback clock.

   port_strict_refused counts paths that strict_name rejects. The test
   checks that this count stays zero. The separate check for a share's
   final backslash does not count toward it. Built only for Windows,
   only by port/runtime/test.py. */

#ifdef _WIN32

#include "../host_windows_calls.h"
#include "new_process.h"

PORT_IMPORT int __stdcall DeleteFileW(const unsigned short *path);
PORT_IMPORT int __stdcall MoveFileExW(const unsigned short *from, const unsigned short *to, unsigned long flags);
PORT_IMPORT int __stdcall CreateDirectoryW(const unsigned short *path, void *security);
PORT_IMPORT int __stdcall RemoveDirectoryW(const unsigned short *path);
PORT_IMPORT int __stdcall GetFileAttributesExW(const unsigned short *path, int level, void *data);
PORT_IMPORT int __stdcall GetDiskFreeSpaceExW(const unsigned short *path, uint64_t *available, uint64_t *total,
	uint64_t *free_bytes);
PORT_IMPORT int __stdcall GetVolumeInformationByHandleW(void *file, unsigned short *name, unsigned long name_size,
	unsigned long *serial, unsigned long *longest_name, unsigned long *flags, unsigned short *system,
	unsigned long system_size);
PORT_IMPORT int __stdcall SetFileInformationByHandle(void *file, int kind, const void *data, unsigned long size);
PORT_IMPORT int __stdcall GetFileInformationByHandleEx(void *file, int kind, void *data, unsigned long size);
PORT_IMPORT void *__stdcall VirtualAllocEx(void *process, void *address, size_t size, unsigned long type,
	unsigned long protection);
PORT_IMPORT unsigned long __stdcall ResumeThread(void *thread);
PORT_IMPORT void __stdcall GetStartupInfoW(struct port_start_up *start);
PORT_IMPORT int __stdcall AssignProcessToJobObject(void *job, void *process);
PORT_IMPORT int __stdcall SetProcessShutdownParameters(unsigned long level, unsigned long flags);
PORT_IMPORT __declspec(noreturn) void __stdcall ExitProcess(unsigned int status);
PORT_IMPORT void *__stdcall MapViewOfFileEx(void *section, unsigned long access, unsigned long offset_high,
	unsigned long offset_low, size_t size, void *address);
PORT_IMPORT int __stdcall SleepConditionVariableSRW(void **variable, void **lock, unsigned long milliseconds,
	unsigned long flags);
PORT_IMPORT void __stdcall AcquireSRWLockShared(void **lock);
PORT_IMPORT void __stdcall ReleaseSRWLockShared(void **lock);
/* an open file's whole name, in the longer form */
PORT_IMPORT unsigned long __stdcall GetFinalPathNameByHandleW(void *file, unsigned short *path, unsigned long size,
	unsigned long flags);
PORT_IMPORT unsigned short __stdcall GetUserDefaultUILanguage(void);
intptr_t __cdecl _wfindfirst64(const unsigned short *pattern, void *data);
unsigned long *__cdecl __doserrno(void);

/* The test's settings and the counts it reads (host_layer_test.c). The
   first comment of this file explains most of them.
   port_strict_shared_locks counts the shared locks that the tested code takes.
   port_strict_box_open is 1 while a message window is open. The test sets
   it to 0 to close the window. port_strict_boxes counts the windows opened,
   port_strict_boxes_most is the most that were open at once, and
   port_strict_box_text holds the first 399 UTF-16 code units of the last one's text, or all of it if shorter. */
int port_strict_hold, port_strict_old, port_strict_early, port_strict_link, port_strict_refused;
const char *port_strict_disk;
int port_strict_shared_locks;
uint64_t port_strict_time;
int port_strict_pending, port_strict_empty, port_strict_renames, port_strict_full, port_strict_let;
int port_strict_mapped, port_strict_unlisted, port_strict_synced, port_strict_two_bytes, port_strict_closed;
int port_strict_stopped, port_strict_window, port_strict_lines, port_strict_language, port_strict_lacked;
int port_strict_room = -1;
volatile int port_strict_selecting;
volatile int port_strict_box_open, port_strict_boxes, port_strict_boxes_most;
unsigned short port_strict_box_text[400];

/* held alone by a rename by POSIX's rule, shared by opens and attribute
   queries, so that the rename is one step to them */
static void *strict_names; /* SRWLOCK */

/* Sets the thread's last error and returns 0, which a refused call can
   return as its own result. Windows keeps the error in the thread's
   information block at 0x34 (the call for it has a name of the game's). */
static int strict_refuse(unsigned long error)
{
	__asm__ volatile("movl %0, %%fs:0x34" : : "r"(error));
	return 0;
}

/* 1 when Windows takes the form of a path; the last error set otherwise */
static int strict_name(const unsigned short *path, int limit)
{
	int length = 0, start, i;
	while (path[length])
		length++;
	if (!(length >= 4 && path[0] == '\\' && path[1] == '\\' && path[2] == '?' && path[3] == '\\'))
	{
		if (length < limit)
			return 1;
		port_strict_refused++;
		return strict_refuse(limit == 260 ? 3 : 206);
	}
	for (start = 4; start <= length; start = i + 1)
	{
		for (i = start; i < length && path[i] != '\\' && path[i] != '/'; i++)
			;
		if (path[i] == '/' || (i - start == 1 && path[start] == '.') ||
			(i - start == 2 && path[start] == '.' && path[start + 1] == '.'))
		{
			port_strict_refused++;
			return strict_refuse(123);
		}
	}
	return 1;
}

enum { STRICT_FILE_IS_LINK = 0x400 }; /* a file's attribute: the mark of a link */

/* ---- a code page with letters of two bytes ---- */

enum { STRICT_UTF8 = 65001, STRICT_LETTER = 0x80fd, STRICT_FIRST_BYTE = 0x94, STRICT_SECOND_BYTE = 0x5c };
static const char strict_letter_in_utf8[] = "\xe8\x83\xbd";

int __stdcall port_strict_IsDBCSLeadByte(unsigned char byte)
{
	return port_strict_two_bytes && byte == STRICT_FIRST_BYTE;
}

/* Puts the letter's three bytes of UTF-8 in the place of its two and leaves the rest to Windows, whose result it returns.
   It does so only for a text that ends with a zero (length -1). */
int __stdcall port_strict_MultiByteToWideChar(unsigned int code_page, unsigned long flags, const char *text, int length,
	unsigned short *wide, int wide_length)
{
	static __thread char utf8[8192];
	int at = 0;
	if (!port_strict_two_bytes || length != -1)
		return MultiByteToWideChar(code_page, flags, text, length, wide, wide_length);
	for (; *text && at < (int)sizeof(utf8) - 4; text++)
		if ((unsigned char)text[0] == STRICT_FIRST_BYTE && text[1] == STRICT_SECOND_BYTE)
		{
			memcpy(utf8 + at, strict_letter_in_utf8, sizeof(strict_letter_in_utf8) - 1);
			at += sizeof(strict_letter_in_utf8) - 1;
			text++;
		}
		else
			utf8[at++] = *text;
	utf8[at] = 0;
	return MultiByteToWideChar(STRICT_UTF8, flags, utf8, -1, wide, wide_length);
}

/* The other way round: Windows writes UTF-8, and the letter's two bytes take the place of its three. Returns the length
   after that. With SIZE 0, which asks for the length alone, the letter still counts as three. */
int __stdcall port_strict_WideCharToMultiByte(unsigned int code_page, unsigned long flags, const unsigned short *wide,
	int wide_length, char *text, int size, const char *instead, int *used_instead)
{
	char *at = text;
	int length = WideCharToMultiByte(code_page, flags, wide, wide_length, text, size, instead, used_instead);
	if (!port_strict_two_bytes || !size || length <= 0)
		return length;
	while ((at = strstr(at, strict_letter_in_utf8)) != NULL)
	{
		*at++ = (char)STRICT_FIRST_BYTE;
		*at++ = STRICT_SECOND_BYTE;
		memmove(at, at + 1, strlen(at));
		length--;
	}
	return length;
}

unsigned long __stdcall port_strict_GetModuleFileNameW(void *module, unsigned short *name, unsigned long size)
{
	static const unsigned short program[] = {'C', ':', '\\', STRICT_LETTER, '\\', 'a', '.', 'e', 'x', 'e', 0};
	if (!port_strict_two_bytes || size < sizeof(program) / sizeof(program[0]))
		return GetModuleFileNameW(module, name, size);
	memcpy(name, program, sizeof(program));
	return sizeof(program) / sizeof(program[0]) - 1;
}

/* 1 when another program holds the file for this call */
static int strict_held(unsigned long error)
{
	if (port_strict_hold <= 0)
		return 0;
	if (port_strict_let > 0)
	{
		port_strict_let--;
		return 0;
	}
	port_strict_hold--;
	strict_refuse(error);
	return 1;
}

/* 1 when the name's file is deleted and still open for this call: access
   denied, with a status of its own, which Windows keeps in the thread's
   information block at 0xbf4 */
static int strict_pending(void)
{
	if (port_strict_pending <= 0)
		return 0;
	port_strict_pending--;
	__asm__ volatile("movl %0, %%fs:0xbf4" : : "r"(0xc0000056ul));
	strict_refuse(5);
	return 1;
}

static void *strict_window; /* the text window's handle that was opened last */

void *__stdcall port_strict_CreateFileW(const unsigned short *path, unsigned long access, unsigned long share,
	void *security, unsigned long disposition, unsigned long flags, void *template_file)
{
	void *file;
	if (port_strict_window && path[0] == 'C' && path[1] == 'O' && path[2] == 'N' && path[6] == '$' && !path[7])
	{
		/* the text window's name, CONOUT$: the NUL device stands in for it */
		static const unsigned short nowhere[] = {'N', 'U', 'L', 0};
		return strict_window = CreateFileW(nowhere, access, share, security, disposition, flags, template_file);
	}
	if (!strict_name(path, 260) || strict_held(32) || strict_pending())
		return PORT_INVALID_HANDLE;
	AcquireSRWLockShared(&strict_names);
	file = CreateFileW(path, access, share, security, disposition, flags, template_file);
	ReleaseSRWLockShared(&strict_names);
	return file;
}

int __stdcall port_strict_DeleteFileW(const unsigned short *path)
{
	return strict_name(path, 260) && !strict_held(32) && !strict_pending() && DeleteFileW(path);
}

#define PORT_MOVEFILE_REPLACE_EXISTING 0x1ul

int __stdcall port_strict_MoveFileExW(const unsigned short *from, const unsigned short *to, unsigned long flags)
{
	if (!strict_name(from, 260) || !strict_name(to, 260) || strict_held(32))
		return 0;
	if (port_strict_full > 0 && !(flags & PORT_MOVEFILE_REPLACE_EXISTING))
	{
		port_strict_full--;
		return strict_refuse(112);
	}
	return MoveFileExW(from, to, flags);
}

int __stdcall port_strict_CreateDirectoryW(const unsigned short *path, void *security)
{
	return strict_name(path, 248) && !strict_pending() && CreateDirectoryW(path, security);
}

int __stdcall port_strict_RemoveDirectoryW(const unsigned short *path)
{
	return strict_name(path, 260) && !strict_held(145) && !strict_pending() && RemoveDirectoryW(path);
}

int __stdcall port_strict_GetFileAttributesExW(const unsigned short *path, int level, void *data)
{
	unsigned long *words = data;
	int good;
	if (!strict_name(path, 260) || strict_pending())
		return 0;
	AcquireSRWLockShared(&strict_names);
	good = GetFileAttributesExW(path, level, data);
	ReleaseSRWLockShared(&strict_names);
	if (!good)
		return 0;
	if (port_strict_link)
	{
		/* Mark the entry as a link. Words 5 and 6 hold its last write
		   time, and words 7 and 8 hold its size. */
		words[0] |= STRICT_FILE_IS_LINK;
		words[5] = words[6] = 0x01000000;
		words[7] = words[8] = 0;
	}
	if (port_strict_synced)
		words[0] |= STRICT_FILE_IS_LINK;
	return 1;
}

int __stdcall port_strict_GetFileInformationByHandleEx(void *file, int kind, void *data, unsigned long size)
{
	enum { ASK_TAG = 9 };
	unsigned long *words = data;
	if (kind != ASK_TAG || size != 2 * sizeof(*words) || !(port_strict_link || port_strict_synced))
		return GetFileInformationByHandleEx(file, kind, data, size);
	words[0] = STRICT_FILE_IS_LINK;
	words[1] = port_strict_link ? 0xa000000cul : 0x9000001aul; /* a link, and a file of OneDrive's */
	return 1;
}

int __stdcall port_strict_GetVolumeInformationByHandleW(void *file, unsigned short *name, unsigned long name_size,
	unsigned long *serial, unsigned long *longest_name, unsigned long *flags, unsigned short *system,
	unsigned long system_size)
{
	unsigned long i;
	const int good = GetVolumeInformationByHandleW(file, name, name_size, serial, longest_name, flags, system, system_size);
	if (good && port_strict_disk)
		for (i = 0; i < system_size && (i == 0 || port_strict_disk[i - 1]); i++)
			system[i] = (unsigned char)port_strict_disk[i];
	return good;
}

void __stdcall port_strict_AcquireSRWLockShared(void **lock)
{
	AcquireSRWLockShared(lock);
	__atomic_add_fetch(&port_strict_shared_locks, 1, __ATOMIC_RELAXED);
}

int __stdcall port_strict_GetDiskFreeSpaceExW(const unsigned short *path, uint64_t *available, uint64_t *total,
	uint64_t *free_bytes)
{
	/* A plain share path needs the last backslash. Answer it here. */
	if (path[0] == '\\' && path[1] == '\\' && path[2] != '?')
	{
		int length = 2;
		while (path[length])
			length++;
		if (path[length - 1] != '\\')
			return strict_refuse(123);
		*available = *total = *free_bytes = 1024;
		return 1;
	}
	return strict_name(path, 260) && GetDiskFreeSpaceExW(path, available, total, free_bytes);
}

/* File information classes and flags accepted by the simulated system. */
enum
{
	PORT_CHANGE_END_OF_FILE = 6,
	PORT_CHANGE_DELETE_EX = 21,
	PORT_CHANGE_NAME_EX = 22,
	PORT_RENAME_REPLACE = 0x01,
	PORT_RENAME_POSIX = 0x02,
	PORT_RENAME_IGNORE_READONLY = 0x40,
	PORT_DELETE_FILE = 0x01,
	PORT_DELETE_POSIX = 0x02,
	PORT_DELETE_IGNORE_READONLY = 0x10,
	PORT_ACCESS_DELETE = 0x10000,
	PORT_OPEN_LINK_ITSELF = 0x200000,
	PORT_ATTRIBUTE_DIRECTORY = 0x10
};

/* FILE_RENAME_INFO as the documents lay it out for a 32-bit program */
struct strict_rename
{
	unsigned long flags;
	void *root;
	unsigned long bytes; /* the name's, without its end */
	unsigned short name[1];
};

/* Simulates a POSIX rename with ordinary Windows calls. Returns 1 if
   the source moves to the destination, or 0 with the last error set.
   Under the names lock, move the old destination aside, move the source
   into place and delete the old file. If the second move fails, try to
   restore the old destination. Moving aside replaces any file at the
   destination's ".strict" name. */
static int strict_rename(void *file, const struct strict_rename *rename_info, unsigned long size)
{
	static const unsigned char after[] = ".strict";
	enum { path_capacity = 1200 };
	static unsigned short from[path_capacity], aside[path_capacity];
	const unsigned long allowed = PORT_RENAME_REPLACE | PORT_RENAME_POSIX | PORT_RENAME_IGNORE_READONLY;
	const unsigned long delete_flags = PORT_DELETE_FILE | PORT_DELETE_POSIX | PORT_DELETE_IGNORE_READONLY;
	unsigned long length = 0, from_length, i;
	unsigned long attributes[9];
	int moved_aside, good = 0;
	while (length < PORT_HOST_WIDE_SIZE && rename_info->name[length])
		length++;
	if ((rename_info->flags & ~allowed) || !(rename_info->flags & PORT_RENAME_POSIX) || rename_info->root ||
		rename_info->bytes != length * sizeof(rename_info->name[0]) || size < sizeof(*rename_info) ||
		size < offsetof(struct strict_rename, name) + rename_info->bytes)
		return strict_refuse(87);
	if (!strict_name(rename_info->name, 260))
		return 0;
	if (GetFileAttributesExW(rename_info->name, 0, attributes) && (attributes[0] & PORT_ATTRIBUTE_DIRECTORY))
		return strict_refuse(5); /* a folder is not replaced */
	AcquireSRWLockExclusive(&strict_names);
	for (i = 0; i < length; i++)
		aside[i] = rename_info->name[i];
	for (i = 0; i < sizeof(after); i++)
		aside[length + i] = after[i];
	from_length = GetFinalPathNameByHandleW(file, from, path_capacity, 0);
	if (from_length > 0 && from_length < path_capacity &&
		!(GetFileAttributesExW(from, 0, attributes) && (attributes[0] & PORT_ATTRIBUTE_DIRECTORY) &&
		GetFileAttributesExW(rename_info->name, 0, attributes)))
	{
		moved_aside = MoveFileExW(rename_info->name, aside, PORT_MOVEFILE_REPLACE_EXISTING);
		good = MoveFileExW(from, rename_info->name, 0);
		if (moved_aside && good)
		{
			void *old = CreateFileW(aside, PORT_ACCESS_DELETE, PORT_SHARE_ALL, NULL, PORT_OPEN_EXISTING,
				PORT_OPEN_LINK_ITSELF, NULL);
			SetFileInformationByHandle(old, PORT_CHANGE_DELETE_EX, &delete_flags, sizeof(delete_flags));
			NtClose(old);
		}
		else if (moved_aside)
			MoveFileExW(aside, rename_info->name, 0);
	}
	ReleaseSRWLockExclusive(&strict_names);
	if (!good)
		return strict_refuse(5);
	port_strict_renames++;
	return 1;
}

int __stdcall port_strict_SetFileInformationByHandle(void *file, int kind, const void *data, unsigned long size)
{
	if ((kind == PORT_CHANGE_DELETE_EX || kind == PORT_CHANGE_NAME_EX) && port_strict_old)
		return strict_refuse(87);
	if (kind == PORT_CHANGE_NAME_EX)
		return strict_rename(file, data, size);
	if (kind == PORT_CHANGE_END_OF_FILE && port_strict_mapped > 0)
	{
		port_strict_mapped--;
		return strict_refuse(1224);
	}
	return SetFileInformationByHandle(file, kind, data, size);
}

/* 1 when the system may give the program memory at an address (0: at any);
   the last error set otherwise */
static int strict_address(const void *address, size_t size)
{
	return !address || (uint64_t)(uintptr_t)address + size <= (uint64_t)port_host_highest_address() + 1 ||
		strict_refuse(487);
}

void *__stdcall port_strict_VirtualAllocEx(void *process, void *address, size_t size, unsigned long type,
	unsigned long protection)
{
	if (process != (void *)(intptr_t)-1 /* this process */ && port_strict_stopped > 0)
	{
		port_strict_stopped--;
		strict_refuse(487);
		return NULL;
	}
	return strict_address(address, size) ? VirtualAllocEx(process, address, size, type, protection) : NULL;
}

#define START_HAS_KEY 0x200 /* STARTF_USEHOTKEY */

/* Simulates a launch by shortcut key. Windows puts the key in the standard input slot. */
void __stdcall port_strict_GetStartupInfoW(struct port_start_up *start)
{
	GetStartupInfoW(start);
	if (getenv("PORT_TEST_KEY"))
	{
		start->flags |= START_HAS_KEY;
		start->input = (void *)0x647; /* Ctrl+Alt+G */
	}
}

/* Rejects invalid standard handle settings before creating a child process.
   The shortcut key and standard handles share a slot. A child given standard handles must inherit them. */
int __stdcall port_strict_CreateProcessW(const unsigned short *program, unsigned short *line, void *process_rules,
	void *thread_rules, int inherit, unsigned long flags, void *environment, const unsigned short *folder,
	struct port_start_up *start, struct port_process *process)
{
	if ((start->flags & START_USES_HANDLES) && ((start->flags & START_HAS_KEY) || !inherit))
		return strict_refuse(87);
	return CreateProcessW(program, line, process_rules, thread_rules, inherit, flags, environment, folder, start, process);
}

/* Refuses job assignment when PORT_TEST_ONE_JOB is set.
   This simulates Windows before 8 when the parent process already belongs
   to a job. The call returns 0 and sets error 5. Otherwise it passes the
   request to Windows. */
int __stdcall port_strict_AssignProcessToJobObject(void *job, void *process)
{
	return getenv("PORT_TEST_ONE_JOB") ? strict_refuse(5) : AssignProcessToJobObject(job, process);
}

/* This process's shutdown level, as last set. Each process starts at 0x280.
   At a sign-out the process that waits is to be ended after the one it waits
   for, so its level must be in the range below. port_strict_ResumeThread
   checks that. */
static unsigned long strict_level = 0x280;

int __stdcall port_strict_SetProcessShutdownParameters(unsigned long level, unsigned long flags)
{
	strict_level = level;
	return SetProcessShutdownParameters(level, flags);
}

unsigned long __stdcall port_strict_ResumeThread(void *thread)
{
	unsigned long before = ResumeThread(thread); /* the stops it had */
	if (before != 1)
		ExitProcess(90);
	if (strict_level < 0x100 || strict_level >= 0x280)
		ExitProcess(91);
	return before;
}

void *__stdcall port_strict_MapViewOfFileEx(void *section, unsigned long access, unsigned long offset_high,
	unsigned long offset_low, size_t size, void *address)
{
	return strict_address(address, size) ? MapViewOfFileEx(section, access, offset_high, offset_low, size, address) : NULL;
}

int __stdcall port_strict_SleepConditionVariableSRW(void **variable, void **lock, unsigned long milliseconds,
	unsigned long flags)
{
	if (port_strict_early && milliseconds != 0xfffffffful && milliseconds > 1)
		milliseconds /= 2;
	return SleepConditionVariableSRW(variable, lock, milliseconds, flags);
}

unsigned long __stdcall port_strict_SleepEx(unsigned long milliseconds, int alertable)
{
	return SleepEx(port_strict_early && milliseconds > 1 ? milliseconds / 2 : milliseconds, alertable);
}

int __stdcall port_strict_WriteConsoleW(void *window, const unsigned short *text, unsigned long length,
	unsigned long *written, void *reserved)
{
	int waited;
	(void)window;
	(void)text;
	(void)reserved;
	/* (the test clears it in a moment; a caller that waits here itself is
	   let go after a minute, so that its check can fail) */
	for (waited = 0; port_strict_selecting && waited < 60000; waited += 5)
		SleepEx(5, 0);
	__atomic_fetch_add(&port_strict_lines, 1, __ATOMIC_SEQ_CST);
	*written = length;
	return 1;
}

unsigned short __stdcall port_strict_GetUserDefaultUILanguage(void)
{
	return port_strict_language ? (unsigned short)port_strict_language : GetUserDefaultUILanguage();
}

/* a message window: up to 399 UTF-16 code units of its text are kept,
   and it stays until the test, the player here, closes it (port_strict_box_open made 0) */
static int __stdcall strict_box(void *owner, const unsigned short *text, const unsigned short *title, unsigned int kind)
{
	static volatile int open_boxes;
	const int open_count = __atomic_add_fetch(&open_boxes, 1, __ATOMIC_SEQ_CST);
	int i;
	(void)owner;
	(void)title;
	(void)kind;
	if (open_count > port_strict_boxes_most)
		port_strict_boxes_most = open_count;
	for (i = 0; i < 399 && text[i]; i++)
		port_strict_box_text[i] = text[i];
	port_strict_box_text[i] = 0;
	port_strict_box_open = 1;
	__atomic_add_fetch(&port_strict_boxes, 1, __ATOMIC_SEQ_CST);
	while (port_strict_box_open)
		SleepEx(1, 0);
	__atomic_sub_fetch(&open_boxes, 1, __ATOMIC_SEQ_CST);
	return 1;
}

static int __stdcall strict_close(void *handle)
{
	if (handle == strict_window)
		__atomic_fetch_add(&port_strict_closed, 1, __ATOMIC_SEQ_CST);
	return NtClose(handle) >= 0;
}

typedef void (__stdcall *strict_clock_call)(uint64_t *);
static strict_clock_call strict_clock;
static void __stdcall strict_time(uint64_t *units)
{
	if (port_strict_time)
		*units = port_strict_time;
	else
		strict_clock(units);
}

port_library_call __stdcall port_strict_GetProcAddress(void *library, const char *name)
{
	if (strcmp(name, "MessageBoxW") == 0)
		return (port_library_call)strict_box;
	if (strcmp(name, "CloseHandle") == 0)
		return (port_library_call)strict_close;
	if (strcmp(name, "GetSystemTimeAsFileTime") == 0)
	{
		strict_clock = (strict_clock_call)GetProcAddress(library, name);
		return (port_library_call)strict_time;
	}
	if (strcmp(name, "GetSystemTimePreciseAsFileTime") != 0)
		return GetProcAddress(library, name);
	port_strict_lacked++;
	strict_refuse(127);
	return NULL;
}

intptr_t __cdecl port_strict_wfindfirst64(const unsigned short *pattern, void *data)
{
	if (port_strict_unlisted)
	{
		*_errno() = EINVAL;
		strict_refuse((unsigned long)port_strict_unlisted);
		return -1;
	}
	if (!port_strict_empty && strict_name(pattern, 260))
		return _wfindfirst64(pattern, data);
	*_errno() = ENOENT;
	return -1;
}

int __cdecl port_strict_write(int handle, const void *data, unsigned int size)
{
	const unsigned int part = (unsigned int)port_strict_room;
	unsigned long error = 112;
	if (port_strict_room < 0 || handle == 2)
		return _write(handle, data, size);
	port_strict_room = part < size ? 0 : (int)(part - size);
	if (part >= size)
		return _write(handle, data, size);
	if (part)
	{
		__asm__ volatile("movl %%fs:0x34, %0" : "=r"(error));
		_write(handle, data, part);
	}
	*__doserrno() = error;
	*_errno() = error == 112 ? ENOSPC : EINVAL;
	return -1;
}

#endif
