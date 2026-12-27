/* port/runtime/file_search.c: find files and folders that match a name pattern.
   The game's file_search.cpp and the runtime's save_search.c use this search. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#endif

#include "host_paths.h"
#include "runtime.h"

#define PORT_PATH_SIZE 1024

struct port_find
{
	DIR *directory;
	char folder[PORT_PATH_SIZE];
	char pattern[256];
};

/* Close the directory and free the search, whether or not it received a handle. */
void port_find_free(void *object)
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

/* Tests the whole name against a pattern, ignoring ASCII case. * matches zero or more
   bytes and ? matches one byte. All other characters, including brackets, are literal. */
static int port_find_matches(const char *pattern, const char *name)
{
	/* On a mismatch, let the last star consume one more byte and retry
	   the pattern after it. resume marks the end of the star's match. */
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
			data->dwFileAttributes = port_attributes_of(S_ISDIR(status.st_mode));
			port_file_time_store(&data->ftLastWriteTime,
				port_file_time_from_unix(status.st_mtim.tv_sec, status.st_mtim.tv_nsec));
		}
		else if (errno == ENOENT)
		{
			/* deleted since the folder was read, or a link whose file is
			   gone: the game's attribute calls find no such file */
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

/* where the name in a console path begins: past the drive, and past the last
   separator of either kind, as port_host_path takes both */
static const char *port_find_name(const char *console_pattern)
{
	const char *name = console_pattern[0] && console_pattern[1] == ':' ? console_pattern + 2 : console_pattern;
	const char *letter;
	for (letter = name; *letter; letter++)
		if (*letter == '\\' || *letter == '/')
			name = letter + 1;
	return name;
}

/* Opens a folder search for the console pattern and puts the first match in data.
   On failure, sets the last error and returns NULL. The caller owns the search
   until it calls port_find_free or hands the search to a handle. */
void *port_find_open(const char *console_pattern, WIN32_FIND_DATA *data)
{
	char console_folder[PORT_PATH_SIZE];
	const char *name;
	struct port_find *find;
	size_t folder_length;
	if (!console_pattern)
	{
		port_set_error(PORT_ERROR_INVALID_PARAMETER);
		return NULL;
	}
	name = port_find_name(console_pattern);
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
		port_set_error(errno == ENOENT || errno == ENOTDIR ?
			ERROR_PATH_NOT_FOUND : port_error_from_errno(errno, 1));
		free(find);
		return NULL;
	}
	if (!port_find_next(find, data))
	{
		port_find_free(find);
		port_set_error(ERROR_FILE_NOT_FOUND);
		return NULL;
	}
	return find;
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
	handle = port_handle_new(PORT_HANDLE_FIND, find, port_find_free);
	if (!handle)
	{
		port_find_free(find);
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
