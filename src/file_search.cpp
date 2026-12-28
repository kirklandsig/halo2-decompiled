// @flags /O2 /Ob1 /Gr
/* Lists files and directories and provides helpers to join and split paths.
   Start with file_search_list_files. It calls file_search_next to walk the directory and,
   if requested, its subdirectories. */

#include "base_definitions.h"
#include <string.h>
#include <xtl.h>
#include "file_search.h"
#include "files.h"

enum { k_file_search_handle_count = 16 };

/* The state of a search between two calls of file_search_next. A search returns files unless its flags
   (e_file_search_flags) say otherwise. path names the current directory. depth is its level below the starting
   directory and selects its handle. It is -1 when the search has run out.
   The starting directory uses the first handle, and nothing keeps a search from going deeper than there are
   handles. */
struct s_file_search
{
	dword flags;                    /* e_file_search_flags */
	short depth;
	short location;
	char path[k_file_path_capacity];
	char pattern[k_file_path_capacity];
	HANDLE handles[k_file_search_handle_count];
	WIN32_FIND_DATA entry;
};

/* The time of a last write, in the two halves of a FILETIME. */
struct s_file_time
{
	dword low;
	dword high;
};

/* find_files_path_append adds a name to the path. find_files_path_truncate removes the last part.
   They do the same work as file_path_append_name and file_path_string_cut_last_part. Written this way to
   match the original's code, where some of the calls in file_search_next are inlined and others are not. */
inline void find_files_path_append(char *path, const char *name)
{
	if (*name)
	{
		size_t length = strlen(path);
		char *end = path + length;
		if (end != path && end[-1] != '\\')
		{
			*end++ = '\\';
			*end = 0;
			length++;
		}
		strncpy(end, name, k_file_path_capacity - length);
		path[k_file_path_capacity - 1] = 0;
	}
}

inline void find_files_path_truncate(char *path)
{
	short index = (short)strlen(path);
	while (index > 0 && path[index] != '\\')
	{
		index--;
	}
	path[index] = 0;
}

// Copies a string, cut short if necessary, and always ends it with a zero.
static inline char *string_copy_bounded(char *destination, const char *source, long size)
{
	strncpy(destination, source, size);
	destination[size - 1] = 0;
	return destination;
}

// Sets up a search in a directory for names that match the pattern.
// @retail 0x136f00
void file_search_begin(s_file_search *find, dword flags, s_file_location *directory, const char *pattern)
{
	for (long i = 0; i < k_file_search_handle_count; i++)
	{
		find->handles[i] = INVALID_HANDLE_VALUE;
	}
	find->flags = flags;
	find->depth = 0;
	find->location = directory->location;
	string_copy_bounded(find->path, directory->path, k_file_path_capacity);
	string_copy_bounded(find->pattern, pattern, k_file_path_capacity);
}

// Closes the handles that a file search still holds open.
// @retail 0x136fc0
void file_search_end(s_file_search *find)
{
	short depth = find->depth;
	while (depth >= 0)
	{
		if (find->handles[depth] != INVALID_HANDLE_VALUE)
		{
			CloseHandle(find->handles[depth]);
			find->handles[depth] = INVALID_HANDLE_VALUE;
		}
		depth--;
	}
}

// Returns true when it writes the next matching file or directory reference to file.
// Returns false when none remain. The optional time output gets the time of the last write.
// The pattern must also match the names of the subdirectories that the search goes into.
// @retail 0x137000
bool file_search_next(s_file_search *find, s_file_location *file, s_file_time *time)
{
	short depth = find->depth;
	char search_path[k_file_path_capacity] = {0};
	bool result = false;
	char *path = find->path;
	WIN32_FIND_DATA *entry = &find->entry;

	while (depth >= 0)
	{
		// Resume this directory or open it on the first visit. Back up when it runs out.
		HANDLE *handle = &find->handles[depth];
		if (*handle == INVALID_HANDLE_VALUE)
		{
			file_path_make_absolute(path, search_path);
			find_files_path_append(search_path, find->pattern);
			*handle = FindFirstFileA(search_path, entry);
			if (*handle == INVALID_HANDLE_VALUE)
			{
				find_files_path_truncate(path);
				depth--;
				continue;
			}
		}
		else if (!FindNextFileA(*handle, entry))
		{
			CloseHandle(*handle);
			*handle = INVALID_HANDLE_VALUE;
			find_files_path_truncate(path);
			depth--;
			continue;
		}

		// In a recursive search, descend before returning the directory so the next call starts inside it.
		if (entry->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
		{
			if (!strcmp(entry->cFileName, ".") || !strcmp(entry->cFileName, ".."))
			{
				continue;
			}

			// A directory: go into it, give it to the caller, or both.
			bool descended = false;
			if (find->flags & _file_search_subdirectories_flag)
			{
				file_path_append_name(path, entry->cFileName);
				descended = true;
				depth++;
			}
			if (find->flags & (_file_search_directories_flag | _file_search_files_and_directories_flag))
			{
				word location = find->location;
				memset(file, 0, sizeof(*file));
				file->signature = FILE_REFERENCE_SIGNATURE;
				file->location = location;
				file_path_append_name(file->path, path);
				if (!descended)
				{
					file_path_append_name(file->path, entry->cFileName);
				}
				if (time)
				{
					time->low = entry->ftLastWriteTime.dwLowDateTime;
					time->high = entry->ftLastWriteTime.dwHighDateTime;
				}
				result = true;
				goto done;
			}
		}
		else if ((find->flags & _file_search_files_and_directories_flag) ||
			!(find->flags & _file_search_directories_flag))
		{
			// Build a file reference from the parent path and the matched name.
			word location = find->location;
			memset(file, 0, sizeof(*file));
			file->signature = FILE_REFERENCE_SIGNATURE;
			file->location = location;
			file_path_append_name(file->path, path);
			// This test matches the original's code. The memset above cleared the file bit, so the parent path stays
			// intact.
			if (file->flags & _file_reference_flag_is_file)
			{
				file_path_string_cut_last_part(file->path);
			}
			file_path_append_name(file->path, entry->cFileName);
			file->flags |= _file_reference_flag_is_file;
			if (time)
			{
				time->low = entry->ftLastWriteTime.dwLowDateTime;
				time->high = entry->ftLastWriteTime.dwHighDateTime;
			}
			result = true;
			goto done;
		}
	}

done:
	find->depth = depth;
	return result;
}

// Adds a file or directory name to the end of a path, with a backslash between if the path needs one.
// path must be a buffer of 256 characters with room left for the backslash.
// @retail 0x137320
void file_path_append_name(char *path, const char *name)
{
	if (*name)
	{
		size_t length = strlen(path);
		char *end = path + length;
		if (end != path && end[-1] != '\\')
		{
			*end++ = '\\';
			*end = 0;
			length++;
		}
		strncpy(end, name, k_file_path_capacity - length);
		path[k_file_path_capacity - 1] = 0;
	}
}

// Appends a nonempty extension to a path. Inserts a dot only if the path already contains text.
// path must be a buffer of 256 characters with room left for the dot.
// @retail 0x137370
void file_path_append_extension(char *path, const char *extension)
{
	if (*extension)
	{
		size_t length = strlen(path);
		char *end = path + length;
		if (end != path)
		{
			*end++ = '.';
			*end = 0;
			length++;
		}
		strncpy(end, extension, k_file_path_capacity - length);
		path[k_file_path_capacity - 1] = 0;
	}
}

// Cuts a path at its last backslash, which takes off the last name. If the path ends in a backslash, only that goes.
// A path without one becomes empty.
// @retail 0x1373c0
void file_path_string_cut_last_part(char *path)
{
	short index = (short)strlen(path);
	while (index > 0 && path[index] != '\\')
	{
		index--;
	}
	path[index] = 0;
}

// Splits path in place into a file name, extension, directory and directory name.
// All four results point into path. The backward scan skips path[0].
// An empty name or extension leaves the scan looking for another separator.
// For example, a.b. gives the name a and the extension b.
// For d:\maps\level.map, directory is d:\maps and directory_name is maps.
// For a directory, name and extension both point to the terminating zero.
// @retail 0x137400
void file_path_string_separate_parts(char *path, char **name, char **extension, char **directory,
	char **directory_name, bool is_file)
{
	short length = (short)strlen(path);
	char *end = path + length;
	*directory = end;
	*directory_name = end;
	*name = end;
	*extension = end;
	for (short i = length; i > 0; i--)
	{
		char *p = &path[i];
		if (*p == '.')
		{
			if (is_file && **name == 0 && **extension == 0)
			{
				*p = 0;
				*extension = p + 1;
			}
		}
		else if (*p == '\\')
		{
			if (is_file && **name == 0)
			{
				*p = 0;
				*name = p + 1;
			}
			else if (**directory_name == 0)
			{
				*directory_name = p + 1;
			}
		}
	}
	if (is_file && **name == 0)
	{
		*name = path;
	}
	else if (*name != path)
	{
		*directory = path;
	}
}

char g_file_path_default_drive_root[] = "d:\\";

// Prepends the disc root unless the path starts with a drive letter, a colon and a backslash.
// dest must be a separate buffer of 256 characters.
// @retail 0x1374c0
void file_path_make_absolute(const char *path, char *dest)
{
	dest[0] = 0;
	char c = path[0];
	if (!(((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) && path[1] == ':' && path[2] == '\\'))
	{
		strncpy(dest, g_file_path_default_drive_root, k_file_path_capacity);
		dest[k_file_path_capacity - 1] = 0;
	}
	const char *end = dest;
	dword length;
	for (length = 0; length < k_file_path_capacity; length++)
	{
		if (!*end++)
		{
			break;
		}
	}
	strncpy(dest + length, path, k_file_path_capacity - length);
	dest[k_file_path_capacity - 1] = 0;
}

// Fills an array with what a search with these flags finds in a directory. Returns the number of references,
// at most maximum_count.
// @retail 0x136770
long file_search_list_files(dword flags, s_file_location *directory, long maximum_count, s_file_location *files)
{
	s_file_search find;
	long count = 0;

	file_search_begin(&find, flags, directory, "*.*");
	for (; count < maximum_count; count++)
	{
		if (!file_search_next(&find, &files[count], NULL))
		{
			break;
		}
	}
	file_search_end(&find);
	return count;
}
