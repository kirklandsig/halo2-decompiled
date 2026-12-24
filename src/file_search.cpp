// @flags /O2 /Ob1 /Gr
/* Lists the files and directories in a directory, with its subdirectories if wanted, and holds the helpers
   that put paths together and take them apart. Paths have at most 255 characters. */

#include "base_definitions.h"
#include "globals.h"
#include <string.h>
#include <xtl.h>

#define MAXIMUM_PATH_SIZE 256

/* The search returns files by default. Flag 2 selects directories instead and flag 4 overrides it to
   return both. Flag 1 descends into matching directories. path names the current directory and root is
   the pattern that names must match. The starting directory uses handle slot 0 and there is no check
   before descending past slot 15. */
struct s_file_search
{
	dword flags;
	short depth;
	short unknown06;
	char path[256];
	char root[256];
	HANDLE handles[16];
	WIN32_FIND_DATA data;
};

/* A reference to a file (bit 0 of flags set) or a directory. files.h has the same bytes as
   s_file_path_record. */
struct file_reference_data
{
	dword signature;
	word flags;
	word unknown06;
	char path[256];
	byte unknown108[8];
};

struct s_file_time
{
	dword low;
	dword high;
};

void file_path_make_absolute(const char *path, char *dest);
void file_path_append_name(char *path, const char *name);
void file_path_string_cut_last_part(char *path);

/* These two do the same as file_path_append_name and file_path_string_cut_last_part. Written this way to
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
		strncpy(end, name, 256 - length);
		path[255] = 0;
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

static inline char *csstrncpy(char *destination, const char *source, long size)
{
	strncpy(destination, source, size);
	destination[size - 1] = 0;
	return destination;
}

// Sets up a search in a directory for names that match the pattern root.
// @retail 0x136f00
void file_search_begin(s_file_search *find, dword flags, file_reference_data *directory, const char *root)
{
	for (long i = 0; i < 16; i++)
	{
		find->handles[i] = INVALID_HANDLE_VALUE;
	}
	find->flags = flags;
	find->depth = 0;
	find->unknown06 = directory->unknown06;
	csstrncpy(find->path, directory->path, MAXIMUM_PATH_SIZE);
	csstrncpy(find->root, root, MAXIMUM_PATH_SIZE);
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

// Finds the next file or directory. False when there is none left. time is optional and gets the time of the
// last write. The pattern must also match the names of the subdirectories that the search goes into.
// @retail 0x137000
bool file_search_next(s_file_search *find, file_reference_data *file, s_file_time *time)
{
	short depth = find->depth;
	char buffer[256] = {0};
	bool result = false;
	char *path = find->path;
	WIN32_FIND_DATA *data = &find->data;

	while (depth >= 0)
	{
		HANDLE *handle = &find->handles[depth];
		if (*handle == INVALID_HANDLE_VALUE)
		{
			file_path_make_absolute(path, buffer);
			find_files_path_append(buffer, find->root);
			*handle = FindFirstFileA(buffer, data);
			if (*handle == INVALID_HANDLE_VALUE)
			{
				find_files_path_truncate(path);
				depth--;
				continue;
			}
		}
		else if (!FindNextFileA(*handle, data))
		{
			CloseHandle(*handle);
			*handle = INVALID_HANDLE_VALUE;
			find_files_path_truncate(path);
			depth--;
			continue;
		}

		if (data->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
		{
			if (!strcmp(data->cFileName, ".") || !strcmp(data->cFileName, ".."))
			{
				continue;
			}
			bool descended = false;
			if (find->flags & 1)
			{
				file_path_append_name(path, data->cFileName);
				descended = true;
				depth++;
			}
			if (find->flags & 6)
			{
				word unknown06 = find->unknown06;
				memset(file, 0, sizeof(*file));
				file->signature = 'filo';
				file->unknown06 = unknown06;
				file_path_append_name(file->path, path);
				if (!descended)
				{
					file_path_append_name(file->path, data->cFileName);
				}
				if (time)
				{
					time->low = data->ftLastWriteTime.dwLowDateTime;
					time->high = data->ftLastWriteTime.dwHighDateTime;
				}
				result = true;
				goto done;
			}
		}
		else if ((find->flags & 4) || !(find->flags & 2))
		{
			word unknown06 = find->unknown06;
			memset(file, 0, sizeof(*file));
			file->signature = 'filo';
			file->unknown06 = unknown06;
			file_path_append_name(file->path, path);
			// The flags are already clear. This test matches the original's code.
			if (file->flags & 1)
			{
				file_path_string_cut_last_part(file->path);
			}
			file_path_append_name(file->path, data->cFileName);
			file->flags |= 1;
			if (time)
			{
				time->low = data->ftLastWriteTime.dwLowDateTime;
				time->high = data->ftLastWriteTime.dwHighDateTime;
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
		strncpy(end, name, MAXIMUM_PATH_SIZE - length);
		path[MAXIMUM_PATH_SIZE - 1] = 0;
	}
}

// Adds an extension to the end of a path, with a dot between.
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
		strncpy(end, extension, MAXIMUM_PATH_SIZE - length);
		path[MAXIMUM_PATH_SIZE - 1] = 0;
	}
}

// Cuts the last name off a path.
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

// Splits a path in place. With flag set, a gets the file name and b the extension. Otherwise both stay
// empty. c gets the directory path and d points just past its last backslash. The scan skips character 0,
// so a directory without a backslash after that character leaves d empty.
// @retail 0x137400
void file_path_string_separate_parts(char *path, char **a, char **b, char **c, char **d, bool flag)
{
	short length = (short)strlen(path);
	char *end = path + length;
	*c = end;
	*d = end;
	*a = end;
	*b = end;
	for (short i = length; i > 0; i--)
	{
		char *p = &path[i];
		if (*p == '.')
		{
			if (flag && **a == 0 && **b == 0)
			{
				*p = 0;
				*b = p + 1;
			}
		}
		else if (*p == '\\')
		{
			if (flag && **a == 0)
			{
				*p = 0;
				*a = p + 1;
			}
			else if (**d == 0)
			{
				*d = p + 1;
			}
		}
	}
	if (flag && **a == 0)
	{
		*a = path;
	}
	else if (*a != path)
	{
		*c = path;
	}
}

char g_file_path_default_drive_root[] = "d:\\";

// Prepends the disc root unless the path starts with a drive letter, a colon and a backslash.
// @retail 0x1374c0
void file_path_make_absolute(const char *path, char *dest)
{
	dest[0] = 0;
	char c = path[0];
	if (!(((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) && path[1] == ':' && path[2] == '\\'))
	{
		strncpy(dest, g_file_path_default_drive_root, MAXIMUM_PATH_SIZE);
		dest[MAXIMUM_PATH_SIZE - 1] = 0;
	}
	const char *end = dest;
	dword length;
	for (length = 0; length < MAXIMUM_PATH_SIZE; length++)
	{
		if (!*end++)
		{
			break;
		}
	}
	strncpy(dest + length, path, MAXIMUM_PATH_SIZE - length);
	dest[MAXIMUM_PATH_SIZE - 1] = 0;
}

// Fills an array with what a search with these flags finds in a directory. Returns the number of references,
// at most maximum_count.
// @retail 0x136770
long file_search_list_files(dword flags, file_reference_data *directory, long maximum_count, file_reference_data *files)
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
