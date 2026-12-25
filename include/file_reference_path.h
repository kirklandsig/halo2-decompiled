/* The path stored in a file reference. */

#ifndef FILE_REFERENCE_PATH_H
#define FILE_REFERENCE_PATH_H

struct s_file_reference;

/* Writes the path to path, which must hold 256 characters, and returns it. The path is taken apart into
   directory, name and extension and put together again. */
char *__fastcall file_reference_get_path(s_file_reference const *file, char *path);

#endif
