/* Lists the files and directories in a directory, with its subdirectories if wanted, and holds the helpers
   that put paths together and take them apart. */

#ifndef FILE_SEARCH_H
#define FILE_SEARCH_H

#include "base_definitions.h"

struct s_file_location;

/* Adds a file or directory name to the end of a path, with a backslash between if the path needs one. */
void __fastcall file_path_append_name(char *path, const char *name);

/* Adds an extension to the end of a path, with a dot between. */
void __fastcall file_path_append_extension(char *path, const char *extension);

/* Cuts the last name off a path. */
void __fastcall file_path_string_cut_last_part(char *path);

/* Splits a path in place. */
void __fastcall file_path_string_separate_parts(char *path, char **name, char **extension, char **directory, char **directory_name, bool is_file);

/* Prepends the disc root unless the path starts with a drive letter, a colon and a backslash. */
void __fastcall file_path_make_absolute(const char *path, char *dest);

/* A search finds files. The second flag makes it find directories instead, and the third both. */
enum e_file_search_flags
{
	_file_search_subdirectories_flag = 1 << 0,
	_file_search_directories_flag = 1 << 1,
	_file_search_files_and_directories_flag = 1 << 2
};

/* Fills an array with what a search with these flags finds in a directory. Returns the number of
   references, at most maximum_count. */
long __fastcall file_search_list_files(
	dword flags, s_file_location *directory, long maximum_count, s_file_location *files);

#endif
