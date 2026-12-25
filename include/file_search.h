/* Lists the files and directories in a directory, with its subdirectories if wanted, and holds the helpers
   that put paths together and take them apart. */

#ifndef FILE_SEARCH_H
#define FILE_SEARCH_H

#include "base_definitions.h"

struct file_reference_data;

/* Adds a file or directory name to the end of a path, with a backslash between if the path needs one. */
void __fastcall file_path_append_name(char *path, const char *name);

/* Adds an extension to the end of a path, with a dot between. */
void __fastcall file_path_append_extension(char *path, const char *extension);

/* Cuts the last name off a path. */
void __fastcall file_path_string_cut_last_part(char *path);

/* Splits a path in place. */
void __fastcall file_path_string_separate_parts(char *path, char **a, char **b, char **c, char **d, bool flag);

/* Prepends the disc root unless the path starts with a drive letter, a colon and a backslash. */
void __fastcall file_path_make_absolute(const char *path, char *dest);

/* Fills an array with what a search with these flags finds in a directory. Returns the number of
   references, at most maximum_count. */
long __fastcall file_search_list_files(
	dword flags, file_reference_data *directory, long maximum_count, file_reference_data *files);

#endif
