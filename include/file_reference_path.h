/* The absolute path used to open a file or directory. */

#ifndef FILE_REFERENCE_PATH_H
#define FILE_REFERENCE_PATH_H

struct s_file_location;

/* Resolves a relative path against the disc root, then rejoins the directory, name and extension.
   Returns the caller's path buffer, which must hold 256 characters including the final zero. */
char *__fastcall file_reference_get_path(s_file_location const *file, char *path);

#endif
