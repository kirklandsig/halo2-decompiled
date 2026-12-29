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

/* Appends a nonempty name to a path, with a backslash between if needed. Path buffers hold
   256 characters including the final zero, and the separator needs room too. */
void __fastcall file_path_append_name(char *path, const char *name);

/* Appends a nonempty extension. Inserts a dot only if the path already contains text. */
void __fastcall file_path_append_extension(char *path, const char *extension);

/* Cuts a path at its last backslash, clearing the path if there is none. If the path ends in a backslash,
   only that goes. */
void __fastcall file_path_string_cut_last_part(char *path);

/* Splits path in place. All four outputs point into it. For the file d:\maps\level.map,
   name is level, extension is map, directory is d:\maps and directory_name is maps.
   directory points to the start of path or to the terminating zero if the file has no directory.
   The backward scan skips path[0].
   For a file, replaces the last dot in the file name and the preceding backslash with zeros
   when present. An empty name or extension does not count as found, so the scan splits again at the next
   separator: a.b. gives the name a and the extension b. For a directory, name and extension point to the
   terminating zero. The scan sets directory_name to the text after a directory backslash.
   If that text is empty, it keeps looking backward. With no such backslash, directory_name
   points to the terminating zero. */
void __fastcall file_path_string_separate_parts(char *path, char **name, char **extension,
	char **directory, char **directory_name, bool is_file);

/* Copies path to dest with the disc root in front, or as it is if it starts with a drive letter, a colon and
   a backslash. dest is a separate buffer of 256 characters, since it is cleared before path is read. */
void __fastcall file_path_make_absolute(const char *path, char *dest);

/* Returns the number of references written to files, up to maximum_count. A recursive search
   visits each directory before its contents. All searches skip "." and "..".
   There is room for 16 open directories including the starting one. Recursion does not check this limit. */
long __fastcall file_search_list_files(
	dword flags, s_file_location *directory, long maximum_count, s_file_location *files);

#endif
