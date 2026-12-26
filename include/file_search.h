/* Lists files and directories, optionally searching subdirectories too.
   The path helpers join names and extensions, split paths and resolve them against the disc root. */

#ifndef FILE_SEARCH_H
#define FILE_SEARCH_H

#include "base_definitions.h"

/* By default a search lists only files. The last flag takes precedence over directories alone. */
enum e_file_search_flags
{
	_file_search_subdirectories_flag = 1 << 0,
	_file_search_directories_flag = 1 << 1,
	_file_search_files_and_directories_flag = 1 << 2
};

struct s_file_location;

/* Path buffers hold 256 characters including the final zero. Leave room for a separator.
   Appends a nonempty name, inserting a backslash if needed. */
void __fastcall file_path_append_name(char *path, const char *name);

/* Appends a nonempty extension. Inserts a dot only if the path already contains text. */
void __fastcall file_path_append_extension(char *path, const char *extension);

/* Cuts at the last backslash, clearing the path if there is none. */
void __fastcall file_path_string_cut_last_part(char *path);

/* Splits path in place. All four outputs point into it. The backward scan skips path[0].
   For a file, replaces the last dot in the file name and the preceding backslash with zeros
   when present. For a directory, name and extension point to the terminating zero.
   directory_name points past the last backslash in the directory, or to an empty string. */
void __fastcall file_path_string_separate_parts(char *path, char **name, char **extension,
	char **directory, char **directory_name, bool is_file);

/* Prepends the disc root unless the path starts with a drive letter, a colon and a backslash. */
void __fastcall file_path_make_absolute(const char *path, char *dest);

/* Returns the number of references written to files, up to maximum_count. A recursive search
   visits each directory before its contents. All searches skip "." and "..".
   There is room for 16 open directories including the starting one. Recursion does not check this limit. */
long __fastcall file_search_list_files(
	dword flags, s_file_location *directory, long maximum_count, s_file_location *files);

#endif
