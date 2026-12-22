/* port/runtime/files.c: files, directories, attributes, free space and
   file searches, on POSIX calls, with console paths mapped by paths.c.

   What the callers rely on:
   - CreateFileA returns INVALID_HANDLE_VALUE on failure, and the last error
     then tells file not found (2), path not found (3) and access denied (5)
     apart (files.cpp's function_136970 switch; function_1368f0 tests the
     first two after GetFileAttributesA). The game's dispositions are
     CREATE_NEW, CREATE_ALWAYS, OPEN_EXISTING and OPEN_ALWAYS
     (function_1a0b40's callers, file_copy_open, unknown_2accd0.cpp).
   - ReadFile reports the bytes it read and succeeds at the end of a file
     with fewer bytes: file_ref_read sets ERROR_HANDLE_EOF itself when the
     count is short, and adds the count to its position even on failure.
   - SetFilePointer returns the new position (the game compares it with
     the position it asked for) or INVALID_SET_FILE_POINTER; with a high
     word (unknown_1a08d0.cpp) the position is 64 bits. file_copy_open
     reads the last error right after it and goes on only when it is
     ERROR_SUCCESS, so a move that works clears the last error.
   - GetFileSize returns the size or INVALID_FILE_SIZE (file_copy_open).
   - GetFileAttributesA returns 0xFFFFFFFF for a missing name
     (function_1368f0); the attribute words the game tests are
     FILE_ATTRIBUTE_DIRECTORY (function_137000) and NORMAL.
   - GetFileAttributesExA fills the last write time and the size
     (file_ref_modified_time, file_ref_size).
   - file_ref_delete sets a file's attributes to NORMAL before deleting it.
   - A search (function_137000) lists "." and ".." too and skips them;
     FindNextFileA fails with ERROR_NO_MORE_FILES at the end (content_find_next
     compares 0x12); searches are closed with CloseHandle (function_136fc0).
   - Free space: unknown_216a50.cpp compares the available bytes with what a
     save needs, and rounds a save's size with the cluster size in blocks of
     0x4000. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/types.h>
#include <unistd.h>
#endif

#include "runtime.h"

#define PORT_PATH_SIZE 1024

/* ---- open files ---- */

struct port_file
{
	int descriptor; /* -1 until CreateFileA has the host's file */
	char drive; /* the console drive it is on, a small letter */
	char *delete_path; /* FILE_FLAG_DELETE_ON_CLOSE: removed at close */
};

static void port_file_close(void *object)
{
	struct port_file *file = (struct port_file *)object;
	if (file->descriptor >= 0)
	{
		/* a disk on a network may say only now that a write failed */
		if (close(file->descriptor) != 0)
			port_drive_fault(file->drive, errno, PORT_DRIVE_WRITE);
		if (file->delete_path)
			unlink(file->delete_path);
	}
	free(file->delete_path);
	free(file);
}

/* the file behind a handle, held until port_handle_drop: when another
   thread closes the handle meanwhile, the host's file stays open until the
   call is done with it (handles.c) */
static struct port_file *port_file_hold(HANDLE handle)
{
	return (struct port_file *)port_handle_hold(handle, PORT_HANDLE_FILE);
}

/* the last error for a failed host call on a path */
static void port_path_error(const char *host_path, int e)
{
	port_set_error(port_error_from_errno(e, port_parent_exists(host_path)));
}

PORT_EXPORT(CreateFileA, "_CreateFileA@28");
HANDLE WINAPI port_CreateFileA(const char *path, DWORD access, DWORD share_mode, void *security,
	DWORD creation_disposition, DWORD flags, HANDLE template_file)
{
	char host_path[PORT_PATH_SIZE];
	int open_flags;
	int descriptor;
	DWORD error;
	struct stat status;
	struct port_file *file;
	HANDLE handle;
	(void)share_mode; /* see the README: sharing is not enforced */
	(void)security;
	(void)template_file;
	if (port_host_path(path, host_path, sizeof(host_path)) != 0)
	{
		port_drive_fault(port_path_drive(path), errno, PORT_DRIVE_READ); /* a folder that cannot be listed */
		return INVALID_HANDLE_VALUE;
	}
	if ((access & GENERIC_READ) && (access & GENERIC_WRITE))
		open_flags = O_RDWR;
	else if (access & GENERIC_WRITE)
		open_flags = O_WRONLY;
	else
		open_flags = O_RDONLY;
	switch (creation_disposition)
	{
	case CREATE_NEW: open_flags |= O_CREAT | O_EXCL; break;
	case CREATE_ALWAYS: open_flags |= O_CREAT | O_TRUNC; break;
	case OPEN_EXISTING: break;
	case OPEN_ALWAYS: open_flags |= O_CREAT; break;
	case TRUNCATE_EXISTING: open_flags |= O_TRUNC; break;
	default:
		port_set_error(PORT_ERROR_INVALID_PARAMETER);
		return INVALID_HANDLE_VALUE;
	}
	/* the handle and the memory first, the host's file last: a call that
	   finds no room for them must not have made a file, or emptied one */
	file = (struct port_file *)calloc(1, sizeof(*file));
	if (file)
	{
		file->descriptor = -1;
		file->drive = port_path_drive(path);
	}
	if (!file || ((flags & FILE_FLAG_DELETE_ON_CLOSE) && !(file->delete_path = strdup(host_path))))
	{
		free(file);
		port_set_error(PORT_ERROR_NOT_ENOUGH_MEMORY);
		return INVALID_HANDLE_VALUE;
	}
	handle = port_handle_new(PORT_HANDLE_FILE, file, port_file_close);
	if (!handle)
	{
		port_file_close(file);
		return INVALID_HANDLE_VALUE;
	}
	descriptor = open(host_path, open_flags | O_CLOEXEC, 0666);
	/* a directory is not a file the game can open */
	if (descriptor >= 0 && fstat(descriptor, &status) == 0 && S_ISDIR(status.st_mode))
	{
		close(descriptor);
		descriptor = -1;
		errno = EISDIR;
	}
	if (descriptor < 0)
	{
		if (errno != EISDIR)
			port_drive_fault(file->drive, errno, open_flags & (O_WRONLY | O_RDWR) ? PORT_DRIVE_WRITE : PORT_DRIVE_READ);
		error = errno == EEXIST ? PORT_ERROR_ALREADY_EXISTS : port_error_from_errno(errno, port_parent_exists(host_path));
		port_handle_close(handle);
		port_set_error(error);
		return INVALID_HANDLE_VALUE;
	}
	file->descriptor = descriptor;
	port_set_error(ERROR_SUCCESS);
	return handle;
}

PORT_EXPORT(ReadFile, "_ReadFile@20");
BOOL WINAPI port_ReadFile(HANDLE handle, void *buffer, DWORD size, DWORD *bytes_read, void *overlapped)
{
	struct port_file *file = port_file_hold(handle);
	DWORD total = 0;
	BOOL result = TRUE;
	(void)overlapped; /* the game passes NULL */
	if (bytes_read)
		*bytes_read = 0;
	if (!file)
		return FALSE;
	while (total < size)
	{
		ssize_t n = read(file->descriptor, (char *)buffer + total, size - total);
		if (n < 0)
		{
			if (errno == EINTR)
				continue;
			port_drive_fault(file->drive, errno, PORT_DRIVE_READ);
			port_set_error(port_error_from_errno(errno, 1));
			result = FALSE;
			break;
		}
		if (n == 0)
			break; /* the end of the file: a short count, and success */
		total += (DWORD)n;
	}
	port_handle_drop(handle);
	if (bytes_read)
		*bytes_read = total;
	return result;
}

PORT_EXPORT(WriteFile, "_WriteFile@20");
BOOL WINAPI port_WriteFile(HANDLE handle, const void *buffer, DWORD size, DWORD *bytes_written, void *overlapped)
{
	struct port_file *file = port_file_hold(handle);
	DWORD total = 0;
	BOOL result = TRUE;
	(void)overlapped;
	if (bytes_written)
		*bytes_written = 0;
	if (!file)
		return FALSE;
	while (total < size)
	{
		ssize_t n = write(file->descriptor, (const char *)buffer + total, size - total);
		if (n < 0)
		{
			if (errno == EINTR)
				continue;
			port_drive_fault(file->drive, errno, PORT_DRIVE_WRITE);
			port_set_error(port_error_from_errno(errno, 1));
			result = FALSE;
			break;
		}
		total += (DWORD)n;
	}
	port_handle_drop(handle);
	if (bytes_written)
		*bytes_written = total;
	return result;
}

PORT_EXPORT(SetFilePointer, "_SetFilePointer@16");
DWORD WINAPI port_SetFilePointer(HANDLE handle, LONG distance, LONG *distance_high, DWORD method)
{
	struct port_file *file;
	int64_t offset;
	off_t position;
	int whence;
	if (distance_high)
		offset = (int64_t)(((uint64_t)(uint32_t)*distance_high << 32) | (uint32_t)distance);
	else
		offset = distance;
	switch (method)
	{
	case FILE_BEGIN: whence = SEEK_SET; break;
	case FILE_END: whence = SEEK_END; break;
	case 1: whence = SEEK_CUR; break; /* from the current position (the game does not use it) */
	default:
		port_set_error(PORT_ERROR_INVALID_PARAMETER);
		return INVALID_SET_FILE_POINTER;
	}
	file = port_file_hold(handle);
	if (!file)
		return INVALID_SET_FILE_POINTER;
	position = lseek(file->descriptor, (off_t)offset, whence);
	if (position < 0)
		port_set_error(port_error_from_errno(errno, 1));
	port_handle_drop(handle);
	if (position < 0)
		return INVALID_SET_FILE_POINTER;
	if (distance_high)
		*distance_high = (LONG)((uint64_t)position >> 32);
	else if ((uint64_t)position > 0xFFFFFFFEu)
	{
		/* past what a 32-bit position can report */
		port_set_error(PORT_ERROR_INVALID_PARAMETER);
		return INVALID_SET_FILE_POINTER;
	}
	/* file_copy_open tests GetLastError() == ERROR_SUCCESS after this */
	port_set_error(ERROR_SUCCESS);
	return (DWORD)(uint64_t)position;
}

PORT_EXPORT(SetEndOfFile, "_SetEndOfFile@4");
BOOL WINAPI port_SetEndOfFile(HANDLE handle)
{
	struct port_file *file = port_file_hold(handle);
	off_t position;
	BOOL result = TRUE;
	if (!file)
		return FALSE;
	position = lseek(file->descriptor, 0, SEEK_CUR);
	if (position < 0 || ftruncate(file->descriptor, position) != 0)
	{
		port_drive_fault(file->drive, errno, PORT_DRIVE_WRITE);
		port_set_error(port_error_from_errno(errno, 1));
		result = FALSE;
	}
	port_handle_drop(handle);
	return result;
}

PORT_EXPORT(GetFileSize, "_GetFileSize@8");
DWORD WINAPI port_GetFileSize(HANDLE handle, DWORD *size_high)
{
	struct port_file *file = port_file_hold(handle);
	struct stat status;
	int failed;
	if (!file)
		return INVALID_FILE_SIZE;
	failed = fstat(file->descriptor, &status) != 0;
	if (failed)
		port_set_error(port_error_from_errno(errno, 1));
	port_handle_drop(handle);
	if (failed)
		return INVALID_FILE_SIZE;
	if (size_high)
		*size_high = (DWORD)((uint64_t)status.st_size >> 32);
	port_set_error(ERROR_SUCCESS);
	return (DWORD)(uint64_t)status.st_size;
}

/* the game flushes a saved file after writing it (unknown_1a08d0.cpp) */
PORT_EXPORT(FlushFileBuffers, "_FlushFileBuffers@4");
void WINAPI port_FlushFileBuffers(HANDLE handle)
{
	struct port_file *file = port_file_hold(handle);
	if (file)
	{
		/* a full disk may say so only here; the game asks for no result */
		if (fsync(file->descriptor) != 0)
			port_drive_fault(file->drive, errno, PORT_DRIVE_WRITE);
		port_handle_drop(handle);
	}
}

/* ---- names ---- */

PORT_EXPORT(DeleteFileA, "_DeleteFileA@4");
BOOL WINAPI port_DeleteFileA(const char *path)
{
	char host_path[PORT_PATH_SIZE];
	struct stat status;
	if (port_host_path(path, host_path, sizeof(host_path)) != 0)
		return FALSE;
	if (lstat(host_path, &status) == 0 && S_ISDIR(status.st_mode))
	{
		port_set_error(ERROR_ACCESS_DENIED);
		return FALSE;
	}
	if (unlink(host_path) != 0)
	{
		port_path_error(host_path, errno);
		return FALSE;
	}
	return TRUE;
}

static DWORD port_attributes_of(const struct stat *status)
{
	return S_ISDIR(status->st_mode) ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
}

PORT_EXPORT(GetFileAttributesA, "_GetFileAttributesA@4");
DWORD WINAPI port_GetFileAttributesA(const char *path)
{
	char host_path[PORT_PATH_SIZE];
	struct stat status;
	if (port_host_path(path, host_path, sizeof(host_path)) != 0)
		return 0xFFFFFFFF;
	if (stat(host_path, &status) != 0)
	{
		port_path_error(host_path, errno);
		return 0xFFFFFFFF;
	}
	return port_attributes_of(&status);
}

/* the game only sets NORMAL, before a delete (file_ref_delete); the host's
   permissions stay as they are, and the call succeeds for any name that
   exists */
PORT_EXPORT(SetFileAttributesA, "_SetFileAttributesA@8");
BOOL WINAPI port_SetFileAttributesA(const char *path, DWORD attributes)
{
	char host_path[PORT_PATH_SIZE];
	struct stat status;
	(void)attributes;
	if (port_host_path(path, host_path, sizeof(host_path)) != 0)
		return FALSE;
	if (stat(host_path, &status) != 0)
	{
		port_path_error(host_path, errno);
		return FALSE;
	}
	return TRUE;
}

PORT_EXPORT(GetFileAttributesExA, "_GetFileAttributesExA@12");
BOOL WINAPI port_GetFileAttributesExA(const char *path, enum port_file_info_level level, void *information)
{
	char host_path[PORT_PATH_SIZE];
	struct stat status;
	WIN32_FILE_ATTRIBUTE_DATA *data = (WIN32_FILE_ATTRIBUTE_DATA *)information;
	if (level != GetFileExInfoStandard || !data)
	{
		port_set_error(PORT_ERROR_INVALID_PARAMETER);
		return FALSE;
	}
	if (port_host_path(path, host_path, sizeof(host_path)) != 0)
		return FALSE;
	if (stat(host_path, &status) != 0)
	{
		port_path_error(host_path, errno);
		return FALSE;
	}
	memset(data, 0, sizeof(*data));
	data->dwFileAttributes = port_attributes_of(&status);
	port_file_time_store(&data->ftLastWriteTime, port_file_time_from_unix(status.st_mtim.tv_sec, status.st_mtim.tv_nsec));
	data->nFileSizeLow = S_ISDIR(status.st_mode) ? 0 : (DWORD)(uint64_t)status.st_size;
	return TRUE;
}

/* ---- directories and drives ---- */

PORT_EXPORT(CreateDirectoryA, "_CreateDirectoryA@8");
BOOL WINAPI port_CreateDirectoryA(const char *path, void *security)
{
	char host_path[PORT_PATH_SIZE];
	(void)security;
	if (port_host_path(path, host_path, sizeof(host_path)) != 0)
		return FALSE;
	if (mkdir(host_path, 0777) != 0)
	{
		if (errno == EEXIST)
			port_set_error(PORT_ERROR_ALREADY_EXISTS);
		else
		{
			port_drive_fault(port_path_drive(path), errno, PORT_DRIVE_WRITE);
			port_path_error(host_path, errno);
		}
		return FALSE;
	}
	return TRUE;
}

PORT_EXPORT(RemoveDirectoryA, "_RemoveDirectoryA@4");
BOOL WINAPI port_RemoveDirectoryA(const char *path)
{
	char host_path[PORT_PATH_SIZE];
	if (port_host_path(path, host_path, sizeof(host_path)) != 0)
		return FALSE;
	if (rmdir(host_path) != 0)
	{
		port_path_error(host_path, errno);
		return FALSE;
	}
	return TRUE;
}

PORT_EXPORT(GetDiskFreeSpaceExA, "_GetDiskFreeSpaceExA@16");
BOOL WINAPI port_GetDiskFreeSpaceExA(const char *root, ULARGE_INTEGER *available, ULARGE_INTEGER *total, ULARGE_INTEGER *free_bytes)
{
	char host_path[PORT_PATH_SIZE];
	struct statvfs status;
	if (port_host_path(root, host_path, sizeof(host_path)) != 0)
		return FALSE;
	if (statvfs(host_path, &status) != 0)
	{
		port_path_error(host_path, errno);
		return FALSE;
	}
	if (available)
		available->QuadPart = (ULONGLONG)status.f_bavail * status.f_frsize;
	if (total)
		total->QuadPart = (ULONGLONG)status.f_blocks * status.f_frsize;
	if (free_bytes)
		free_bytes->QuadPart = (ULONGLONG)status.f_bfree * status.f_frsize;
	return TRUE;
}

/* the port's choice: 0x4000 bytes, the block unit unknown_216a50.cpp counts
   a save's size in, so the game's rounding is exact on the host */
PORT_EXPORT(XGetDiskClusterSize, "_XGetDiskClusterSize@4");
DWORD WINAPI port_XGetDiskClusterSize(const char *root)
{
	(void)root;
	return 0x4000;
}

/* drives are host folders, made when first used (paths.c): nothing to
   mount. The game calls it once, before its first file (unknown_01cf50.cpp),
   so the folders are looked at here (drives.c) */
PORT_EXPORT(XMountSecondaryUtilityDrive, "_XMountSecondaryUtilityDrive@0");
void WINAPI port_XMountSecondaryUtilityDrive(void)
{
	port_drives_start();
}

/* ---- searches ---- */

struct port_find
{
	DIR *directory;
	char folder[PORT_PATH_SIZE];
	char pattern[256];
};

static void port_find_close(void *object)
{
	struct port_find *find = (struct port_find *)object;
	if (find->directory)
		closedir(find->directory);
	free(find);
}

static int port_find_lower(char c)
{
	return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : (unsigned char)c;
}

/* a name against a pattern, without regard to case: * is any letters, ? is
   one, and every other letter is itself, on both hosts (POSIX's fnmatch
   takes brackets for a set of letters) */
static int port_find_matches(const char *pattern, const char *name)
{
	/* the last star's place, to go back to when the rest fails */
	const char *star = NULL, *resume = NULL;
	while (*name)
	{
		if (*pattern == '*')
		{
			star = pattern++;
			resume = name;
		}
		else if (*pattern == '?' || (*pattern && port_find_lower(*pattern) == port_find_lower(*name)))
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
			return 0;
	}
	while (*pattern == '*')
		pattern++;
	return *pattern == 0;
}

/* the next name that matches, without regard to case ("*.*" is every
   name, with a dot or not); 0 at the end */
static int port_find_next(struct port_find *find, WIN32_FIND_DATA *data)
{
	struct dirent *entry;
	while ((entry = readdir(find->directory)) != NULL)
	{
		char path[PORT_PATH_SIZE + 256];
		struct stat status;
		if (strcmp(find->pattern, "*.*") != 0 && !port_find_matches(find->pattern, entry->d_name))
			continue;
		if (strlen(entry->d_name) >= sizeof(data->cFileName))
			continue;
		snprintf(path, sizeof(path), "%s/%s", find->folder, entry->d_name);
		memset(data, 0, sizeof(*data));
		if (stat(path, &status) == 0)
		{
			data->dwFileAttributes = port_attributes_of(&status);
			port_file_time_store(&data->ftLastWriteTime, port_file_time_from_unix(status.st_mtim.tv_sec, status.st_mtim.tv_nsec));
		}
		else if (errno == ENOENT)
		{
			/* deleted since the folder was read, or a link whose file is
			   gone: every other call says there is no such file */
			continue;
		}
		else
		{
			data->dwFileAttributes = FILE_ATTRIBUTE_NORMAL;
		}
		strcpy(data->cFileName, entry->d_name);
		return 1;
	}
	return 0;
}

/* a search of a folder for a pattern, with its first name; NULL (last
   error set) when the folder is missing or nothing matches. Shared with the
   saved-game search (console.c). */
void *port_find_open(const char *console_pattern, WIN32_FIND_DATA *data)
{
	char console_folder[PORT_PATH_SIZE];
	const char *name = console_pattern;
	const char *letter;
	struct port_find *find;
	size_t folder_length;
	if (!console_pattern)
	{
		port_set_error(PORT_ERROR_INVALID_PARAMETER);
		return NULL;
	}
	/* past the drive, and past the last separator of either kind, as
	   port_host_path takes both */
	if (console_pattern[0] && console_pattern[1] == ':')
		name = console_pattern + 2;
	for (letter = name; *letter; letter++)
		if (*letter == '\\' || *letter == '/')
			name = letter + 1;
	folder_length = (size_t)(name - console_pattern);
	if (folder_length >= sizeof(console_folder))
	{
		port_set_error(ERROR_INVALID_NAME);
		return NULL;
	}
	memcpy(console_folder, console_pattern, folder_length);
	console_folder[folder_length] = 0;
	find = (struct port_find *)calloc(1, sizeof(*find));
	if (!find)
	{
		port_set_error(PORT_ERROR_NOT_ENOUGH_MEMORY);
		return NULL;
	}
	/* a pattern alone is on d:, as a name alone is */
	if (port_host_path(console_folder[0] ? console_folder : "d:", find->folder, sizeof(find->folder)) != 0 ||
		strlen(name) >= sizeof(find->pattern))
	{
		free(find);
		port_set_error(ERROR_INVALID_NAME);
		return NULL;
	}
	strcpy(find->pattern, *name ? name : "*");
	find->directory = opendir(find->folder);
	if (!find->directory)
	{
		port_set_error(errno == ENOENT || errno == ENOTDIR ? ERROR_PATH_NOT_FOUND : port_error_from_errno(errno, 1));
		free(find);
		return NULL;
	}
	if (!port_find_next(find, data))
	{
		port_find_close(find);
		port_set_error(ERROR_FILE_NOT_FOUND);
		return NULL;
	}
	return find;
}

void port_find_free(void *object)
{
	port_find_close(object);
}

BOOL port_find_continue(void *object, WIN32_FIND_DATA *data)
{
	if (!port_find_next((struct port_find *)object, data))
	{
		port_set_error(ERROR_NO_MORE_FILES);
		return FALSE;
	}
	return TRUE;
}

const char *port_find_folder(void *object)
{
	return ((struct port_find *)object)->folder;
}

PORT_EXPORT(FindFirstFileA, "_FindFirstFileA@8");
HANDLE WINAPI port_FindFirstFileA(const char *pattern, WIN32_FIND_DATA *data)
{
	HANDLE handle;
	void *find = port_find_open(pattern, data);
	if (!find)
		return INVALID_HANDLE_VALUE;
	handle = port_handle_new(PORT_HANDLE_FIND, find, port_find_close);
	if (!handle)
	{
		port_find_close(find);
		return INVALID_HANDLE_VALUE;
	}
	return handle;
}

PORT_EXPORT(FindNextFileA, "_FindNextFileA@8");
BOOL WINAPI port_FindNextFileA(HANDLE handle, WIN32_FIND_DATA *data)
{
	void *find = port_handle_hold(handle, PORT_HANDLE_FIND);
	BOOL result;
	if (!find)
		return FALSE;
	result = port_find_continue(find, data);
	port_handle_drop(handle);
	return result;
}
